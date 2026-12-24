/* events.c - events, counted lists and message counts, open-source.
 *   mq_count()          stock 0xB2E0  count the non-empty buffers of the MAC free list into 0x19008
 *   ba_tbl_clear()      stock 0x14924 zero reorder table entries 0x120..0x12F
 *   ev_register_all()   stock 0x6DD0  register the 18 static event handlers of 0x18C70
 *   list_push(l, n)     stock 0x7B9E  push n at the head of a counted list, IRQs off
 *   bss_evt_set(x)         stock 0x2C40   event byte + host interrupt 0x4000
 *   mq_count_locked()  stock 0xB576   mq_count under IRQs off
 *   dl_init(l)            stock 0x7B5C  empty counted list
 */
#include "os.h"

#define MQC     0x19008u

void mq_count(void)
{
	u32 n = 0, b;

	mq_reset();
	REG32(MQC + 8) = 0;
	REG8(MQC + 2) = 0;
	while (mq_pop(&b) == 1) {
		if (!*(volatile u16 *)(b + 10))
			continue;
		n = (n + 1) & 0xFF;
		if (n == 1)
			REG8(MQC + 2) = REG8(b + 13);
		REG32(MQC + 8) += 1;
	}
	REG8(MQC + 1) = n;
}

void ba_tbl_clear(void)
{
	u32 i;

	irq_save();
	mac_radio_en(0);
	for (i = 0x120; i < 0x130; i++)
		ba_tbl_wr(i, 0, 0);
	mac_radio_en(1);
	irq_restore();
}

void ev_register_all(void)
{
	u32 k = 0, i;
	volatile u32 *t = (volatile u32 *)(EVENT_STATE + 0x24);

	REG32(EVENT_STATE + 4) = 0;
	for (i = 0; i < 18; i++)
		if (t[2 * i]) {
			rtos_ev_register(k, i, k, t[2 * i], t[2 * i + 1]);
			k++;
		}
}

struct dl { volatile u32 head, tail, count; };
struct dn { volatile u32 next, prev; };

void list_push(void *list, void *node)
{
	struct dl *l = list;
	struct dn *n = node;

	if (!n)
		return;
	irq_save();
	n->next = l->head;
	n->prev = 0;
	if (l->head)
		((struct dn *)l->head)->prev = (u32)n;
	else
		l->tail = (u32)n;
	l->head = (u32)n;
	l->count++;
	irq_restore();
}

void bss_evt_set(u32 x)
{
	REG8(EVENT_STATE) = x;
	hif_c2c_set(0x4000);
}

void mq_count_locked(void)
{
	irq_save();
	mq_count();
	irq_restore();
}

u32 dl_init(volatile u32 *l)
{
	l[0] = 0;
	l[1] = 0;
	l[2] = 0;
	return (u32)l;
}
