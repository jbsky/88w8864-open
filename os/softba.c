/* softba.c - A-MPDU sessions that the firmware runs itself.  When a frame is lost several times, the
 * chip sends a Block-Ack Request, and the client gives the frame up: a distant client loses frames
 * for good, and TCP slows down.  Here the session goes through the software queue of the stock
 * (txenq.c, txsched.c, barq.c) that no session uses: the firmware reads the Block-Ack and sends again
 * what is missing, and the chip does not know the session, so it has no BAR to send.
 *   softba_open/close    the host opens / closes a session in hardware queue r4; bit 31 of the flags of
 *                        its command asks for this mode
 *   softba_check         the host is about to open one
 *   softba_tick          ends a closed session once the chip has given all its frames back
 * Two sessions at a time, in hardware queues 0 and 2, one group at a time in the chip.  When both are
 * taken, one that has been silent for 5 s, or the client that we hear best, goes back to the chip.
 * A fast client stays with the chip, or goes back to it: with one group at a time the firmware does
 * 50 Mbit/s at best.
 * The host sees nothing: it has its session in hardware queue r4, and tx_prepare() changes the queue.
 * Without any Block-Ack the session goes back to the chip by itself (softba_late).
 *
 * How it works is set by the bits of DEFAULT:
 *   bit 0 on; bit 1 a frame sent again is not encrypted again;
 *   bit 4 the first two sessions of the clients go to queues 0 and 2;
 *   bit 5 no padding after a group (softba_tail);
 *   bit 7 one group at a time in the chip (softba_turn)
 */
#include "os.h"

#define ENT(q)		(BA_STREAMS + 1336 * (q))
#define CTRL(q)		W(BA_CTRL + 20 * (q) + 12)
#define SLOTS		80
#define KEEP		256
#define LATE_MAX	200
#define UNUSED		5000000		/* in microseconds */
#define WEAKER		(6 * 8)		/* 6 dB */
#define HEARD		62
#define SECOND		1000000
#define FAST		75000		/* kbit/s: more than one stream of 20 MHz */
#define DEFAULT		179		/* bits 0, 1, 4, 5 and 7, see above */

enum { OFF, ON, CLOSING };
enum { N_OPEN, N_BA, N_MATCH, N_LATE, N_AGAIN, N_OLD, N_FULL, N_ABORT };

/* a session in hardware queue 2 * (its index), which comes from queue "from" of the host */
struct ses {
	u32 state, from, late, tbl[4], old[5], keep[KEEP], head, held;
	u32 probe, sent, paused, asleep, alone;
	u32 waiting, t0;		/* for a Block-Ack, since */
	u32 wants, turn;		/* it is kept waiting by the other one; the next group is its own */
	u32 left;			/* when the client went to sleep */
	u32 used;			/* when the host sent the last frame */
	u32 asked, slow;		/* by the host; when it was last seen not to be fast */
	u32 since, frames, rate;	/* frames since then; frames of the second before */
	u32 size, sched, begun, back, status;	/* the group: when, and what the chip said */
	u16 group[64];
};

static struct ses ses[2];
static u32 peer, cfg, wait, stale;
static u32 dropped;			/* one bit for each queue of the host */
static u32 refused[4], nrefused, when[4];	/* clients that never answered: a minute with the chip */
static u16 count[8];
static u16 heard[HEARD];		/* how weak each client is: mean of -dBm, times 8 */

static const u16 regs[4] = { 0xA0, 0xA4, 0x260, 0x680 };

#define HQ(s)		(2 * (u32)((s) - ses))
#define EACH(s)		(s = ses; s < ses + 2; s++)

/* the open session of hardware queue q */
static struct ses *on(u32 q)
{
	return (q == 0 || q == 2) && ses[q >> 1].state == ON ? &ses[q >> 1] : 0;
}

static void closing(struct ses *s);
static void finish(struct ses *s);

static u32 reg(u32 i, u32 q)
{
	return regs[i] + (i < 2 ? 8 : 4) * q;
}


/* the hardware queue of a frame that the host sent to q */
u32 softba_queue(u32 q)
{
	struct ses *s;

	for EACH(s)
		if (s->state == ON && q == s->from)
			return HQ(s);
	return q;
}

/* a frame went to the chip, after n other times; result: do not encrypt it once more */
u32 softba_again(u32 n)
{
	count[N_AGAIN] += n != 0;
	return cfg & 2;
}

/* Frame p is sent for the first time: txq_sched() counts its half a second from now on.  The stock
 * counts from its arrival in the queue: with 80 frames ahead and a slow client that is half a
 * second already, and the frame was dropped as soon as its first group was lost. */
void softba_begin(u32 q, u32 p)
{
	if (on(q))
		W(p + 100) = REG32(CLOCK_US);
}

void softba_old(u32 q)
{
	count[N_OLD]++;
	(void)q;
}

static void chip_slot(struct ses *s, u32 write)
{
	u32 k = REG8(0xC0004DC8u + s->from), i;

	for (i = 0; i < 2; i++) {
		if (write) {
			ba_tbl_wr(0x118 + 2 * k + i, s->tbl[2 * i], s->tbl[2 * i + 1]);
		} else {
			ba_tbl_rd(0x118 + 2 * k + i, &s->tbl[2 * i], &s->tbl[2 * i + 1]);
			ba_tbl_wr(0x118 + 2 * k + i, 0, 0);
		}
	}
}

static u32 tail(const u8 *a)
{
	return (u32)a[2] << 24 | (u32)a[3] << 16 | (u32)a[4] << 8 | a[5];
}

/* The chip has the session again, from the next frame on. */
static void give_back(struct ses *s)
{
	irq_save();
	chip_slot(s, 1);
	REG8(0x18BEAu + s->from) = 1;	/* the window starts at the next frame */
	closing(s);
	irq_restore();
	finish(s);
}

/* Both places are taken: the client that has had no frame for the longest time, and none that waits,
 * gives its own to the new one.  The host keeps an unused session for long. */
static void make_room(void)
{
	u32 now = REG32(CLOCK_US), most = UNUSED;
	struct ses *s, *out = 0;

	for EACH(s) {
		if (s->state != ON)
			return;
		if (!s->held && !B(ENT(HQ(s)) + 0x520) && now - s->used > most) {
			most = now - s->used;
			out = s;
		}
	}
	if (out)
		give_back(out);
}

static u32 fast(u32 sta)
{
	u32 s = STA_RATES + 596 * B(sta + 13), n = W(s + 44);

	return n < 58 && rt_kbps((u32 *)(s + 104 + 8 * n)) > FAST;
}

/* L as below: is this session for us?  The host says it by bit 31 of the flags, or an order did. */
static u32 ours(u32 sta, const u8 *L)
{
	u32 i, who = tail(L + 24);

	if (L[11] & 0x80) {
		if (fast(sta))
			return 0;
		if (!cfg)
			cfg = DEFAULT;
	} else if (!(cfg & 1) || peer != (cfg & 16 ? tail(L) : who)) {
		return 0;
	}
	for (i = 0; i < nrefused && i < 4; i++)
		if (refused[i] == who && REG32(CLOCK_US) - when[i] < 60 * SECOND)
			return 0;
	return 1;
}

/* how many frames the host sent in a second */
static u32 rate(struct ses *s)
{
	u32 now = REG32(CLOCK_US);

	if (now - s->since > SECOND) {
		s->rate = now - s->since > 2 * SECOND ? 0 : s->frames;
		s->frames = 0;
		s->since = now;
	}
	return s->rate;
}

/* a data frame of a client, d: what the chip says of it */
void softba_heard(u32 sta, u32 d)
{
	u32 i = B(sta + 13), v = B(d + 11);

	if (i < HEARD && v)
		heard[i] = heard[i] ? heard[i] - (heard[i] >> 3) + v : v << 3;
}

/* The host is about to open a session, L as below.  Both places are in use: the client that we hear
 * best gives its own to one that we hear worse, as it does as well with the chip.  Now and not in
 * softba_open(): the chip must give its frames back first. */
void softba_check(u32 sta, const u8 *L)
{
	u32 now = REG32(CLOCK_US), id = B(sta + 13), i, least, best = 0, v;
	struct ses *s, *out = 0;

	if (!ours(sta, L) || !(cfg & 16) || id >= HEARD || heard[id] <= WEAKER)
		return;
	least = heard[id] - WEAKER;
	irq_save();
	for EACH(s) {
		i = B(W(BA_STATIONS + 4 * HQ(s)) + 13);
		v = i < HEARD ? heard[i] : 0;
		if (s->state != ON || now - s->used > UNUSED) {
			out = 0;	/* there is a place, or make_room() finds one */
			break;
		}
		if (!v || v > least)
			continue;
		/* about as strong as the first one: the one that has less to send */
		if (!out || v + WEAKER <= best || (v < best + WEAKER && rate(s) < rate(out))) {
			best = v;
			out = s;
		}
	}
	if (out)
		give_back(out);
	irq_restore();
}

/* L: as in hc_bastream(): our address, +20 window, +24 address of the client, +31 TID */
void softba_open(u32 r4, u32 sta, u32 bytes, u32 dens, const u8 *L)
{
	u32 q, t, i, n, win = L[20];
	struct ses *s;

	if (!ours(sta, L))
		return;
	q = (cfg >> 8) & 15;
	n = (cfg >> 16) & 0xFF;
	if (cfg & 16) {
		make_room();
		q = ses[0].state != OFF || CTRL(0) ? 2 : 0;
	} else if (ses[0].state != OFF || ses[1].state != OFF)
		return;
	s = &ses[q >> 1];
	if (s->state != OFF || CTRL(q))
		return;
	t = ENT(q);
	s->from = r4;
	s->used = s->since = s->slow = REG32(CLOCK_US);
	s->asked = L[11] >> 7;
	s->frames = s->rate = 0;
	s->late = s->head = s->held = s->probe = s->asleep = s->alone = s->sent = s->waiting = s->wants = s->turn = 0;
	chip_slot(s, 0);
	os_memclr((void *)t, 1336);
	for (i = 0; i < 6; i++) {
		B(t + 0x518 + i) = L[24 + i];
		B(t + 0x52D + i) = L[i];
	}
	if (!win || win > 64)
		win = 64;
	if (n && n < win)
		win = n;
	B(t + 0x51F) = L[31];
	B(t + 0x523) = q;
	B(t + 0x526) = 1;
	B(t + 0x52A) = 1;
	B(t + 0x52C) = win - 1;
	W(BA_STATIONS + 4 * q) = sta;
	for (i = 0; i < 4; i++) {
		s->old[i] = MAC(reg(i, q));
		MAC(reg(i, q)) = MAC(reg(i, r4));
	}
	s->old[4] = MAC(0xEC0 + 4 * q);
	ba_qmap(q, bytes, dens);
	B(0x18AFF) = 1;			/* rx_frame() looks at the Block-Acks */
	B(t + 0x525) = 1;
	s->state = ON;
	count[N_OPEN]++;
}

static void refill(struct ses *s)
{
	while (s->held && B(ENT(HQ(s)) + 0x520) < SLOTS) {
		u32 p = s->keep[s->head];

		s->head = (s->head + 1) % KEEP;
		s->held--;
		if (txq_enqueue((volatile u8 *)p, HQ(s)) != 1)
			buf_free(p);
	}
}

void softba_refill(u32 q)
{
	struct ses *s;

	irq_save();
	s = on(q);
	if (s)
		refill(s);
	irq_restore();
}

/* in place of txq_enqueue(): the frames have their sequence number, one that is lost is a hole */
u32 softba_enqueue(volatile u8 *fr, u32 q)
{
	struct ses *s = on(q);
	u32 r = 1;

	if (!s)
		return txq_enqueue(fr, q);
	irq_save();
	rate(s);
	s->frames++;
	s->used = REG32(CLOCK_US);
	refill(s);
	if (!s->held && B(ENT(q) + 0x520) < SLOTS) {
		r = txq_enqueue(fr, q);
	} else if (s->held < KEEP) {
		W(fr + 84) = 2;
		s->keep[(s->head + s->held++) % KEEP] = (u32)fr;
	} else {
		count[N_FULL]++;
		r = 0;
	}
	irq_restore();
	return r;
}

/* the frames that the chip has are left alone: tx_done() gives them back, then they go */
static void finish(struct ses *s)
{
	u32 q = HQ(s), t = ENT(q), e, next, i;

	irq_save();
	for (; s->held; s->held--, s->head = (s->head + 1) % KEEP) {
		W(s->keep[s->head] + 84) = 0;
		buf_free(s->keep[s->head]);
	}
	for (e = W(t + 0x500); e; e = next) {
		next = W(e + 4);
		if (!(W(W(e) + 84) & 1))
			txq_remove(W(e), q, 1);
	}
	if (!B(t + 0x520)) {
		os_memclr((void *)t, 1336);	/* ba_free() must not find the client here */
		CTRL(q) = 0;
		W(BA_STATIONS + 4 * q) = 0;
		mac_e00_clr(q);
		for (i = 0; i < 4; i++)
			MAC(reg(i, q)) = s->old[i];
		MAC(0xEC0 + 4 * q) = s->old[4];
		s->state = OFF;
		softba_next(q);
	}
	irq_restore();
}

void softba_tick(void)
{
	struct ses *s;

	for EACH(s) {
		if (s->state == CLOSING)
			finish(s);
		if (s->state != ON || !s->asked)
			continue;
		if (!fast(W(BA_STATIONS + 4 * HQ(s))))
			s->slow = REG32(CLOCK_US);
		else if (REG32(CLOCK_US) - s->slow > 5 * SECOND)
			give_back(s);
	}
}

/* the scheduler leaves this queue alone */
u32 softba_closing(u32 q)
{
	if ((q != 0 && q != 2) || ses[q >> 1].state != CLOSING)
		return 0;
	finish(&ses[q >> 1]);
	return 1;
}

static void closing(struct ses *s)
{
	dropped |= 1u << s->from;
	s->state = CLOSING;
}

void softba_close(u32 r4)
{
	struct ses *s;

	for EACH(s)
		if (s->state == ON && r4 == s->from) {
			closing(s);
			finish(s);
		}
}

/* Power management bit of a received data frame h.  The host delivers to a client that sleeps, but
 * it does not know the frames that are here already: they would be sent for nothing, and after
 * LATE_MAX times the session would be given up. */
void softba_pm(u32 h)
{
	u32 fc = H(h + 2), now = fc >> 12 & 1, e;
	struct ses *s;

	if ((fc >> 2 & 3) != 2)
		return;
	for EACH(s) {
		if (s->state != ON || now == s->asleep ||
		    os_memcmp((const volatile u8 *)(h + 12), (const volatile u8 *)(ENT(HQ(s)) + 0x518), 6))
			continue;
		s->asleep = now;
		if (now) {
			s->left = REG32(CLOCK_US);
			/* the other one may wait for its group: softba_turn() */
			if (cfg & 128)
				rom_q_91e(3, 0x80u << (HQ(s) ^ 2), 0, 0);
			continue;
		}
		/* txq_sched() drops a frame after half a second: not for the time spent away, which
		 * starts later for a frame that came meanwhile */
		irq_save();
		for (e = W(ENT(HQ(s)) + 0x500); e; e = W(e + 4)) {
			u32 t = REG32(CLOCK_US), in = t - W(W(e) + 100), away = t - s->left;

			W(W(e) + 100) += in < away ? in : away;
		}
		irq_restore();
		rom_q_91e(3, 0x80u << HQ(s), 0, 0);
	}
}

/* the frame waits: the client sleeps and has been sent it once */
u32 softba_asleep(u32 q, u32 again)
{
	struct ses *s = on(q);

	return s && s->asleep && again;
}

/* The choice of the rate reads what a group gave, as sta_air_accum() does with the counters that
 * the chip keeps for its own queues.  Without it the rate never went down. */
static void figures(struct ses *x, u32 got)
{
	u32 e = W(BA_STATIONS + 4 * HQ(x)), s, sent = x->sent;

	if (!e || !sent)
		return;
	s = STA_RATES + 596 * B(e + 13);
	irq_save();
	W(s + 4) += sent;
	W(s + 8) += sent;
	W(s + 12) += got;
	W(s + 28) += sent;
	W(s + 100) = 0;
	irq_restore();
	x->sent = 0;
}

/* No Block-Ack came: one frame alone goes next.  The Block-Ack that answers it tells of the 64
 * last ones, as after a BAR, and unlike a BAR it does not make the client give up a frame. */
u32 softba_probe(u32 q)
{
	struct ses *s = on(q);

	return s && s->probe;
}

/* The chip starts an A-MPDU with the frames that it finds, even two, and gives the others back
 * unsent: the hardware queue waits until the DMA engine has encrypted the whole group and has
 * moved the write index of the queue.  Bit 3 of cfg: not that. */
void softba_hold(u32 q)
{
	struct ses *s = on(q);

	if (!s)
		return;
	/* No TXOP limit: hc_bastream() gives one to the queue of slot 0 (MAC+0x270), softba_open()
	 * copied it, and edca_adapt() writes the one of queue 2.  With it the chip announces a long
	 * duration, ends it with a CF-End, and no client answers. */
	MAC(0x260 + 4 * q) = 0;
	if (!(cfg & 8)) {
		u32 t0 = REG32(CLOCK_US);

		MAC(0x254) |= 1u << q;
		/* not mac_254_set_wait(): it may last half a second, and interrupts are off */
		while ((cfg & 64) && !(MAC(0x258) >> q & 1) && REG32(CLOCK_US) - t0 < 200)
			;
		s->paused = 1;
	}
}

void softba_go(u32 q)
{
	struct ses *s = &ses[(q >> 1) & 1];
	u32 t0 = REG32(CLOCK_US);

	if ((q != 0 && q != 2) || !s->paused)
		return;
	while (((W(W(TXQ_WRITE + 4 * q)) ^ W(0x2DE58 + 4 * q)) & 0x1FF) && REG32(CLOCK_US) - t0 < 1000)
		;
	irq_save();
	s->sched = t0;
	s->begun = REG32(CLOCK_US);
	s->status = 0;
	mac_254_clr(q);
	s->paused = 0;
	irq_restore();
}

/* how often the chip may try to send a group */
u32 softba_tries(u32 q)
{
	u32 n = (cfg >> 24) & 15;

	return n && on(q) ? n : 1;
}

/* Bit 7 of cfg: the chip has one group at a time.  With one in each queue it gives many back that
 * it never sent.  1: this is not the turn of queue q. */
u32 softba_turn(u32 q)
{
	struct ses *s = on(q), *o = on(q ^ 2);
	u32 t = ENT(q ^ 2);

	/* a client that sleeps is not waited for: its group may stay until it is back */
	if (!s || !o || o->asleep || !(cfg & 128))
		return 0;
	if (B(t + 0x524)) {
		s->wants = 1;
		return 1;
	}
	if (!s->turn && o->wants && W(t + 0x500)) {
		o->wants = 0;
		o->turn = 1;
		s->wants = 1;
		rom_q_91e(3, 0x80u << (q ^ 2), 0, 0);
		return 1;
	}
	s->wants = s->turn = 0;
	return 0;
}

/* queue q has no group in the chip: the other one may have waited for that */
void softba_next(u32 q)
{
	struct ses *o = on(q ^ 2);

	if (o && o->wants && !B(ENT(q) + 0x524))
		rom_q_91e(3, 0x80u << (q ^ 2), 0, 0);
}

/* tx_done(): the chip gives back a frame of hardware queue q, with this status */
void softba_back(u32 q, u32 status)
{
	struct ses *s = on(q);

	if (!s)
		return;
	s->status |= status;
	s->back = REG32(CLOCK_US);
}


/* The high half of MAC+0xEC0+4*q: the stock writes v there for each group of a software queue, and
 * the air then stays busy for 2 KB after the last frame, at any rate.  Bit 5 of cfg: what the queue
 * of the session in the chip has, which nothing writes. */
u32 softba_tail(u32 q, u32 v)
{
	struct ses *s = on(q);

	return s && (cfg & 32) ? MAC(0xEC0 + 4 * s->from) & 0xFFFF0000u : v;
}

/* txq_sched() gives frame n of a group, of sequence number seq, to the chip */
void softba_sent(u32 q, u32 n, u32 seq)
{
	struct ses *s = on(q);

	if (s && n < 64) {
		s->group[n] = seq;
		s->sent = s->size = n + 1;
	}
}

/* A Block-Ack may be read late, when the next group is on its way: the answer to a group has at
 * least one of its frames.  Otherwise everything would be one group behind, and sent twice. */
u32 softba_mine(u32 q, u32 start, const volatile u8 *bits)
{
	struct ses *s = on(q);
	u32 i, d, got = 0, all = 0;

	if (!s)
		return 1;
	for (i = 0; i < s->sent; i++) {
		d = (s->group[i] - start) & 0xFFF;
		if (d < 64 && (bits[d >> 3] >> (d & 7) & 1))
			got++;
	}
	if (!got) {
		stale++;
		return 0;
	}
	for (i = 0; i < 8; i++)
		all += popcount(bits[i]);
	if (s->probe && s->sent == 1 && all == 1 && start == s->group[0])
		s->alone = 1;		/* it tells of this frame only: no use to ask */
	figures(s, got);
	return 1;
}

/* a Block-Ack came (match: for this session) */
void softba_ba(u32 match, u32 q)
{
	struct ses *s;

	if (!match) {
		count[N_BA]++;
		return;
	}
	s = on(q);
	if (s) {
		count[N_MATCH]++;
		s->late = 0;
		s->probe = 0;
	}
}

/* Thread 2 waits for the Block-Acks of all the sessions together (softba_poll), so that a client that
 * does not answer does not delay the other one.  1: queue q is one of them. */
u32 softba_wait(u32 q)
{
	struct ses *s = on(q);

	if (!s)
		return 0;
	s->t0 = REG32(CLOCK_US);
	s->waiting = ba_rtx_look(q, s->t0, wait ? wait : 2000);
	return 1;
}

/* 1: a Block-Ack is still awaited.  The thread spins, and an interrupt does not take the processor
 * from it: the receive thread, which reads the Block-Ack, waits too.  An event for the transmit thread
 * makes the system choose again, by priority: receive, transmit, then this one. */
u32 softba_poll(void)
{
	struct ses *s;
	u32 more = 0;

	for EACH(s) {
		if (s->waiting && s->state == ON)
			s->waiting = ba_rtx_look(HQ(s), s->t0, wait ? wait : 2000);
		else
			s->waiting = 0;
		more |= s->waiting;
	}
	if (more)
		rom_q_91e(3, 16, 0, 0);
	return more;
}

/* the first frame of a session that the chip has: tx_prepare() would wait for the one before it,
 * which was dropped if the software queue was closed */
u32 softba_first(u32 q)
{
	u32 r = dropped >> q & 1;

	dropped &= ~(1u << q);
	return r;
}

/* how long the Block-Ack was awaited: less than 64 us, 128, 256... */
void softba_came(u32 q, u32 t0)
{
	struct ses *s = on(q);

	if (!s)
		return;
	(void)t0;
}

/* no Block-Ack came in time */
void softba_late(u32 q)
{
	struct ses *s = on(q);
	u32 t = ENT(q) + 0x518;

	if (!s || s->asleep)
		return;
	count[N_LATE]++;
	figures(s, 0);
	s->probe = !s->probe && !s->alone;
	if (++s->late < LATE_MAX)
		return;
	count[N_ABORT]++;
	when[nrefused & 3] = REG32(CLOCK_US);
	refused[nrefused++ & 3] = tail((const u8 *)t);	/* the others go on */
	give_back(s);
}
