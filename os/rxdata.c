/* rxdata.c - RX data path pass, open-source.
 *   rx_data_pass()   stock 0x6440  drain RX ring 0 (0xC00A92F8): for each
 *     reclaimed frame - length checks, station lookup (WDS / 4-address fast
 *     path through the cached station 0x18B30), next host RX descriptor,
 *     duplicate counters, per-rate RX histograms (legacy / HT / VHT), software
 *     decryption, power-save state from the PM bit, rate / RSSI / noise into
 *     the host descriptor, DMA to the host; a protected frame whose cipher is
 *     the hardware path holds its descriptor back until the next frame of the
 *     burst is reclaimed.  Returns the frames seen.  Transcribed label for label.
 */
#include "os.h"

/* feature rxpn1: before decrypting, the raw CCMP header of a received frame
 * (8 bytes at h + 32, ExtIV set) goes to the reserved words of the host
 * descriptor (offset 32; only its first 32 bytes are written otherwise).  The
 * host puts it back in the frame so that mac80211 checks the packet number
 * (replay protection) after its A-MPDU reordering.  Returns the descriptor
 * flag bit announcing it, 0 when not sent.  Shared with rx_frame(). */
u32 rx_pn_out(u32 h)
{
	if (!(*(volatile u8 *)(h + 35) & 0x20))
		return 0;
	dma_xfer(3, *(volatile u32 *)0xC0002004 + 32, h + 32, 8, 2);
	return 2;
}

/* OS_MESH_RX: protected frames bypass rx_decrypt and reach the host as a
 * full raw copy, like cleartext ones (stock meshuni patches 0x668A, 0x6942,
 * 0x6944): mesh peers have no firmware key context, the host decrypts. */
/* ... except unicast data from a peer whose pairwise key is in the
 * firmware (mesh_hw_crypto): that one is decrypted here, 4-address header
 * included (hwc_tkip_rx) - the stock AP path, IV stripped for the host */
#define PROT(h) ((H((h) + 2) & 0x4000) && ((H((h) + 2) >> 2) & 3) == 2 && \
		 hw_cipher(h, r7))


/* feature ra3: a mesh peer floods back the group frames we send (802.11s
 * forwarding) and mac80211 drops them because their mesh source is us.
 * 802.11s group data is ToDS = 0, FromDS = 1, addr1 = group, addr2 = the
 * transmitting peer, addr3 = the mesh source (in clear).  When addr3 is the
 * MAC of one of our BSS (empty slots are all zero), the frame is dropped here,
 * before any host descriptor, decryption or DMA.  Unicast and group frames
 * from other sources are untouched. */
static u32 rx_own_echo(u32 h)
{
	u32 fc = H(h + 2), s, i, z;
	u8 mac[8];

	if (((fc >> 2) & 3) != 2 || (fc & 0x300) != 0x200 || !(B(h + 6) & 1))
		return 0;
	for (s = 0; s < 32; s++) {
		bss_mac_get(s, mac);
		for (i = 0, z = 0; i < 6 && mac[i] == B(h + 18 + i); i++)
			z |= mac[i];
		if (i == 6 && z)
			return 1;
	}
	return 0;
}

/* station of a received frame (ToDS / WDS fast path), as stock 0x6490 / 0x69CC */
static u32 rx_sta(u32 h, u32 r7, u32 burst)
{
	u32 fc = H(h + 2), k;

	if (fc & 0x100) {
		if (H(0x18B04) == 1 && !(fc & 0x200)) {
			if (H(0x18B06))
				return STA_TABLE + 276 * W(0x18B30) + 16;
			r7 = sta_find_ctx((const volatile u8 *)(h + 12));
			if (r7) {
				k = B(r7 + 13);
				if (STA_TABLE + 276 * k + 16 == r7) {
					W(0x18B30) = k;
					H(0x18B06) = 1;
				}
			}
			return r7;
		}
		return sta_find_ctx((const volatile u8 *)(h + 12));
	}
	/* the burst path (0x6A2A) always looks up address 2 */
	return sta_find_ctx((const volatile u8 *)(h + ((burst || (B(h + 6) & 1)) ? 12 : 6)));
}

static u32 hw_cipher(u32 h, u32 r7)
{
	if (!r7)
		return 0;
	return B(r7 + ((B(h + 6) & 1) ? 51 : 50)) == 2;
}

u32 rx_data_pass(void)
{
	u32 ring = RX_RINGS, r7 = 0, cnt = 0, off = 0, d, h, r4 = 0, len, r8, tid;	/* off: never reset (stock sp+16) */
	s32 nr;

top:
	if (!ring_reclaim((void *)ring))
		return cnt;
	r8 = 0;
	d = W(W(ring + 20) + 8 * W(ring + 24) + 4);
	h = d + 96;
	len = H(h);
	if (len <= 96) {
		r8 = 1;
		goto L6710;
	}
	len -= 96;
	if (len > 4096) {
		W(RX_DROPS + 12) += 1;
		r8 = 1;
		goto L6710;
	}
	H(h) = len;
	r7 = rx_sta(h, r7, 0);
L6504:
	if (rx_own_echo(h)) {
		r8 = 1;
		goto L6710;
	}
	r4 = rx_desc_peek();
	if (!r4) {
		r8 = 1;
		goto L6710;
	}
	/* feature rxflag1: byte 26 of the host descriptor tells whether the
	 * firmware decrypted the frame; the descriptor is reused, so always set */
	B(r4 + 26) = 0;
	{
		u32 fc = H(h + 2), e = MAC_CTX;

		if (((fc >> 2) & 3) == 2 && H(e + 346)) {
			u32 a, b, skip;

			if (fc & 0x200) {
				skip = B(h + 6) & 2;
				b = H(h + 22);
			} else {
				skip = B(h + 18) & 2;
				b = H(h + 16);
			}
			a = H(e + 344);
			if (!skip && a == b) {
				W(e + 348) += 1;
				B(r4 + 25) = 0xA0;
			}
		}
	}
	switch (((W(d + 84) & 0xFFFFFF) >> 3) & 7) {
	case 0:
		W(MAC_CTX + 4 * ((W(d + 24) >> 24) & 0xF) + 1784) += 1;
		break;
	case 2: {
		u32 w = W(d + 20);

		if ((w & 0x3F) < 16) {
			u32 a = MAC_CTX + 136 * ((w >> 7) & 1) + 68 * ((W(d + 24) >> 7) & 1) + 4 * (w & 0xF);

			W(a + 1812) += 1;
		}
		break;
	}
	case 4: {
		u32 w24, mcs, w20;

		W(0x18758) += 1;
		w24 = W(d + 24);
		mcs = ((w24 & 0x3FFFF) >> 4) & 0xF;
		if (mcs < 10) {
			w20 = W(d + 20);
			W(MAC_CTX + 240 * ((w20 >> 10) & 3) + 80 * (w20 & 3) + 40 * (w24 & 1) + 4 * mcs + 2084) += 1;
		}
		break;
	}
	}
	if (((H(h + 2) >> 4) & 0xF) == 8) {
		H(r4 + 12) = H(d + 88);
		tid = H(d + 88) & 7;
	} else {
		tid = 0;
	}
	cnt++;
	if (PROT(h)) {
		u32 r;

		if (!hw_cipher(h, r7))
			off = 32;
		u32 n0 = H(h);
		u32 pnf = rx_pn_out(h);
		r = rx_decrypt((volatile u8 *)h, W(r4 + 4) + off, (volatile u8 *)r7, tid);
		/* success that stripped IV / MIC: every decrypting path shortens
		 * the frame, the "nothing to do" returns leave it as is */
		if (!r && H(h) < n0)
			B(r4 + 26) = 1;
		if (!r && H(h) < n0)
			B(r4 + 26) |= pnf;
		if (r) {
			if (r == 2) {
				dma_xfer(3, W(r4 + 4), h, 32, 2);
				H(r4) = 32;
				B(r4 + 29) = 0x82;
				H(r4 + 12) = 0;
				rx_desc_post((volatile u8 *)r4);
			}
			W(MAC_COUNTERS + 104) += 1;
			r8 = 1;
		}
	}
L6710:
	ring_fill((void *)ring);
	if (r8 == 1) {
		MAC(0x390) = W(RX_RINGS + 28);
		goto top;
	}
	softba_pm(h);
	if (!B(RADIO_STATE + 66) && !(H(h + 2) & 0x200)) {
		if (!r7)
			r7 = sta_find_ctx((const volatile u8 *)(h + 12));
		if (r7 && B(r7 + 141)) {
			H(r4 + 12) = H(d + 88);
			ps_rx_update((volatile u8 *)h, ((H(h + 2) >> 4) & 0xF) < 8 ? 0 : H(r4 + 12) & 7,
				     (volatile u8 *)r7);
		} else {
			ps_rx_update((volatile u8 *)h, 0, (volatile u8 *)r7);
		}
	}
	if (r7)
		softba_heard(r7, d);
	if (W(PREAMBLE_AUTO))
		B(PREAMBLE_SHORT) = (W(SOFTAP_MODE) || (W(d + 84) & 1)) ? 1 : 0;
	W(0x18758 + 4) = B(d + 11);
	W(0x18758 + 8) = B(d + 7);
	{
		u32 mode;

		mode = ((W(d + 84) & 0xFFFFFF) >> 3) & 7;
		H(r4 + 2) = (H(r4 + 2) & ~7u) | mode;
		mode = ((W(d + 84) & 0xFFFFFF) >> 3) & 7;
		if (mode == 0 || mode == 1) {
			B(r4 + 3) = (W(d + 24) >> 24) & 0xF;
		} else if (mode == 2) {
			if ((W(d + 20) & 0x3F) < 24) {
				u32 x = bf(H(r4 + 2), (W(d + 20) >> 7) & 1, 5, 2);

				H(r4 + 2) = x;
				H(r4 + 2) = bf(x & 0xFFFF, (W(d + 24) >> 7) & 1, 7, 1);
				B(r4 + 3) = W(d + 20) & 0x3F;
			}
		} else if (mode == 4) {
			if (((W(d + 24) >> 4) & 0xF) < 10) {
				u32 x = bf(H(r4 + 2), (W(d + 20) >> 10) & 3, 3, 2);

				H(r4 + 2) = x;
				x = bf(x & 0xFFFF, W(d + 20) & 3, 5, 2);
				H(r4 + 2) = x;
				H(r4 + 2) = bf(x & 0xFFFF, W(d + 24) & 1, 7, 1);
				B(r4 + 3) = (W(d + 24) >> 4) & 0xF;
			}
		}
	}
	{
		u32 m, k;
		s32 o;
		s16 s[4];

		B(r4 + 29) = 1;
		B(r4 + 30) = W(CUR_CHANNEL);
		H(r4 + 14) = W(d + 24) & 0x3FFFF;
		B(r4 + 24) = B(d + 7);
		m = W(d + 84) & 0xFFFFFF;
		o = (signed char)B(RSSI_OFFSETS + 18);
		if (m & 16)
			o = (signed char)B(RSSI_OFFSETS + 19);
		else if (m & 8)
			o = (signed char)B(RSSI_OFFSETS + 17);
		B(r4 + 28) = B(d + 11) + o;
		m = W(d + 44);
		s[0] = (m >> 12) & 0xFFF;
		s[1] = m & 0xFFF;
		m = W(d + 48);
		s[2] = (m >> 12) & 0xFFF;
		s[3] = m & 0xFFF;
		for (k = 0; k < 4; k++) {
			u32 mm = W(d + 84) & 0xFFFFFF, t = RSSI_OFFSETS + 4 * k;
			s32 of = (signed char)B(t + 2), x = s[k];

			if (mm & 16)
				of = (signed char)B(t + 3);
			else if (mm & 8)
				of = (signed char)B(t + 1);
			x = x >= 2048 ? -((4096 - x) >> 4) : x >> 4;
			s[k] = x;
			s[k] = (u16)s[k] + of;
		}
		B(r4 + 16) = s[0];
		B(r4 + 17) = s[1];
		B(r4 + 18) = s[2];
		B(r4 + 19) = s[3];
		B(r4 + 20) = B(d + 6);
		B(r4 + 21) = B(d + 5);
		B(r4 + 22) = B(d + 4);
		B(r4 + 23) = W(d + 20) >> 24;
		H(r4) = H(h);
	}
	if (PROT(h)) {
		if (hw_cipher(h, r7))
			H(r4) = H(r4) + 32;
		goto burst;
	}
	dma_xfer(3, W(r4 + 4), h, H(h) + 32, 2);
	rx_desc_post((volatile u8 *)r4);
	MAC(0x390) = W(RX_RINGS + 28);
	goto top;
burst:
	{
		u32 a390 = W(RX_RINGS + 28), ph = h;

		nr = 0;
		if (ring_reclaim((void *)ring)) {
			nr = 1;
			d = W(W(ring + 20) + 8 * W(ring + 24) + 4);
			h = d + 96;
			len = H(h);
			if (len <= 96) {
				nr = -2;
			} else if ((len -= 96) > 4096) {
				nr = -3;
				W(RX_DROPS + 12) += 1;
			} else {
				H(h) = len;
				r7 = rx_sta(h, r7, 1);
			}
		}
		ret_zero();
		if (!((H(h + 2) & 0x4000) && hw_cipher(h, r7)))
			dma_xfer(3, W(r4 + 4), ph, 32, 2);
		rx_desc_post((volatile u8 *)r4);
		MAC(0x390) = a390;
		if (nr == 1) {
			goto L6504;
		}
		if (nr) {
			r8 = 1;
			goto L6710;
		}
		return cnt;
	}
}
