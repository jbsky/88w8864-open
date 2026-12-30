#ifndef OS_API_H
#define OS_API_H
/* The functions used from another file than their own.  Written by tools/protos.py from the definitions: do not edit, except the assembly part. */

/* os/airtime.c */
void tick_tbl_init(u32 a, u32 b, u32 c, u32 d0);
u32 sta_ampdu_lim(volatile u8 *sta);

/* os/ba.c */
u32 ba_free(const u8 *peer, u32 tid, const u8 *own);
void ba_win(u32 i, u32 n);
void ba_start(u32 i);
u32 ba_idle(u32 i);
void ba_stop(u32 i);
u32 ba_setup(u32 macid, const u8 *peer, u32 tid, u32 win, u32 i, const u8 *L);
void ba_clear(u32 k);
u32 ba_init(u32 st);
u32 ba_tbl_wr(u32 idx, u32 a, u32 b);
void ba_qmap(u32 i, u32 v, u32 tid);
void ba_qen(u32 i);
u32 ba_seq_get(u32 e, u32 t);
u32 ba_seq_inc(u32 e, u32 t);
u32 ba_tbl_rd(u32 i, volatile u32 *pa, volatile u32 *pb);

/* os/ba_bar.c */
u32 popcount(u32 x);
u32 ba_bar_match(volatile u8 *f);

/* os/ba_slot.c */
u32 sta_slot_match(const volatile u8 *a1, u32 id, u32 slot, const volatile u8 *a2);
u32 rt_rate_kbps(u32 a, u32 idx, u32 sel, u32 ht);
u32 ba_rx_frame(u32 fr, u32 k);

/* os/barq.c */
void ba_rtx_run(u32 n);

/* os/bcn_ie.c */
void bcn_ie_set_a(u32 i, const void *src);
void bcn_ie_clr_a(u32 i);
void bcn_ie_set_b(u32 i, const void *src);
void bcn_ie_set_c(u32 i, const void *src);
u32 ie_cp_pwr_envelope(void *d);
u32 ie_cp_rsn(void *d);
u32 ie_2a_build(volatile u8 *d);
u32 ie_cp_csa(u32 i, void *d);
u32 ie_cp_pwr_constraint(void *d);
u32 ie_cp_country(void *d);
u32 ie_cp_wsc_probe(u32 i, void *d);
u32 ie_cp_wpa(void *d);
u32 ie_cp_wsc_beacon(u32 i, void *d);
void ie_country_fix(u32 b, volatile u8 *p, s32 n);

/* os/bcnbuild.c */
u32 bcn_build(u32 bss, volatile u8 *cfg, volatile u8 *buf);

/* os/bcntmpl.c */
u32 bcn_tmpl(u32 bss, volatile u8 *cfg);

/* os/board_get.c */
u32 bd_w0(u32 r0, u32 r1, volatile u8 *out, u32 set);
u32 bd_a0(u32 r0, u32 r1, volatile u8 *out, u32 set, u32 k);
u32 bd_w1(u32 r0, u32 r1, volatile u8 *out, u32 set);
u32 bd_b0_bits(u32 i, volatile u8 *out);
u32 bd_l1(u32 r0, u32 r1, void *out, u32 set);
u32 cfg_bd_flags(void);
u32 cfg_8c(void);
u32 cfg_8d(void);
u32 cfg_8e(void);
u32 cfg_1ca98(void);
void bw_pair(volatile u8 *a, volatile u8 *b);

/* os/board_parse.c */
u32 board_data_load(u32 a, u32 b, u32 c, u32 d, void *st);

/* os/board_rec.c */
u32 rec_type_2f(u32 x, u32 off);
u32 rec_type_30(u32 x, u32 off);
u32 rec_type_2a(u32 x, u32 off);
u32 rec_type_34(u32 x, u32 off);
u32 rec_type_35(u32 x, u32 off);
u32 rec_type_3a(u32 x, u32 off);
u32 rec_type_3b(u32 x, u32 off);
u32 rec_type_3d(u32 x, u32 off);
u32 rec_type_3f(u32 x, u32 off);
u32 rec_type_41(u32 x, u32 off);
u32 rec_type_42(u32 x, u32 off);
u32 rec_band2g(u32 x, u32 off);
u32 rec_band5g(u32 x, u32 off);
u32 rec_subband_rates(u32 x, u32 off);
u32 rec_rates2g(u32 x, u32 off);
u32 rec_rates5g(u32 x, u32 off);

/* os/board_src.c */
void irq_save(void);
void irq_restore(void);
void dma_copy(u32 ch, u32 dst, u32 src, u32 len, u32 flag);
u32 host_word(u32 off);
u32 eeprom_word(u32 addr);
u32 bd_read(u32 x, u32 *dst, u32 off, u32 len);
u32 bd_csum_ok(const u8 *p, u32 n);
u32 bd_set_idx(u32 band, u32 i);
s32 bd_interp(s32 y0, s32 y1, s32 x0, s32 x1, s32 x);

/* os/board_tbl.c */
u32 bdt_b0_set(u32 i, const u8 *v);
u32 bdt_b0_get(u32 i, u8 *v);
u32 bdt_b1_set(u32 i, const u8 *v);
u32 bdt_b1_get(u32 i, u8 *v);
u32 bdt_w0_set(u32 i, const u16 *v, u32 set);
u32 bdt_w0_get(u32 i, u16 *v, u32 set);
u32 bdt_a0_set(u32 i, const u16 *v, u32 set, u32 k);
u32 bdt_a0_get(u32 i, u16 *v, u32 set, u32 k);
u32 bdt_w1_set(u32 i, const u16 *v, u32 set);
u32 bdt_w1_get(u32 i, u16 *v, u32 set);
u32 bdt_l1_set(u32 i, const u32 *v, u32 set);
u32 bdt_l1_get(u32 i, u32 *v, u32 set);
u32 bdt_q1_set(u32 i, const void *s, u32 set);
u32 bdt_range_set(u32 i, const void *src, u32 set);
u32 bdt_e_set(u32 i, u32 j, u32 k, const u16 *v);
u32 bdt_rate_set(u32 i, u32 sel, u32 k, u32 j, const u32 *v);
u32 bdt_rate0_set(u32 i, u32 sel, u32 j, const u32 *v);
u32 bdt_h_set(u32 i, u32 sel, u32 j, u32 m, u32 k, const u16 *v);
u32 bdt_k_set(u32 i, u32 sel, u32 j, const u16 *v3, u32 x);
u32 bdt_limit_set(u32 i, const u8 *s);
void bdt_clear_all(void);

/* os/bss.c */
u32 bss_start(u32 id, u8 *bss);
u32 bss_rate_idx(u32 v);
void bss_rates(u8 *bss);
void bss_preamble(u32 id, u32 on);
void bss_cap(u32 id, u32 v, u32 upd);
u32 bss_hw_start(u32 st, u32 id, u32 a, u8 *mac);
void bss_dtim(u32 id, u32 period, u32 cnt);
void bss_stop(u32 id, u8 *mac);
u32 bss_enable(u32 id);
u32 bss_disable(u32 id);
u32 bss_mac_set(u32 idx, u8 *mac, u32 mode, u32 slot);
u32 bss_minmax(void);
u32 bss_bcn_trim(void);
u32 bss_cnt4(void);

/* os/bss_beacon.c */
void bss_bcn_on(u32 b);
void bss_bcn_off(u32 b);
void bss_csa_set(u32 b, const volatile u8 *p);
u32 ac_dis(volatile u8 *s, u32 t);
u32 ac_en(volatile u8 *s, u32 t);
u32 tx_stat_acc(volatile u8 *s, const volatile u8 *fr);

/* os/bss_tbl.c */
void bss_tbl_init(void);
u32 ie_c4_build(u32 i, volatile u8 *buf);

/* os/buf_alloc.c */
u32 buf_alloc(u32 pool);
u32 pool_free_cnt(u32 pool);
u32 buf_ref(u32 p);
u32 buf_alloc_len(u32 a, u32 q, u32 c, u32 n);
u32 buf_hdr(u32 p);
u32 ptr_bad(u32 p);
u32 buf_free(u32 p);
void pool_range(u32 a, u32 b);

/* os/bufpool.c */
u32 pool_init(u32 pool, u32 r1);
void txq_flush(u32 q);

/* os/calpwr.c */
u32 cal_tbl_find(u32 x);

/* os/cam.c */
u32 cam_wr(u32 a, u32 b, u32 w0, u32 w1);
u32 cam_rd(u32 a, u32 b, u32 *w0, u32 *w1);
u32 cam_add(u8 *mac, u32 mode, u8 *fl);
u32 cam_evict(u8 *mac);
void cam_init(void);

/* os/cau_chain.c */
void cau_slot_set(u32 i, u32 chain, const volatile u16 *v);
void cau_slot_add(u32 i, u32 chain, u32 d);
void cau_tbl_load(const volatile u16 *p);
void cau_m4_bic(u32 a, u32 m);
void cau_m4_orr(u32 a, u32 m);

/* os/cau_init.c */
void cau_serial_init(void);

/* os/chansw.c */
u32 chan_switch(void);

/* os/crypto_hw.c */
u32 hwc_wep_tx(volatile u8 *buf, const volatile u32 *key, u32 wide, u32 kid);
u32 hwc_wep_rx(volatile u8 *buf, u32 dst, volatile u8 *key, u32 wide);
u32 hwc_tkip_tx(volatile u8 *buf, u32 pn_lo, u32 pn_hi, u32 hl, u32 kid);
u32 hwc_tkip_rx(volatile u8 *buf, u32 dst, u32 hl);
void hwc_tkip_key(const volatile u32 *k, const void *src);

/* os/csa.c */
void csa_tick(u32 b);
void edca_adapt(const volatile u32 *w, const volatile u8 *sta);

/* os/dfs.c */
u32 dfs_width_class(u32 a, u32 b, u32 chirp, void *st);
u32 dfs_pri_match(u32 pri, u32 w, u32 n, const volatile u16 *tbl, volatile u8 *cnt);

/* os/dfs2.c */
u32 dfs_detect(void *st);

/* os/dfs_classify.c */
u32 dfs_classify(u32 p, u32 w, volatile u8 *cnt, void *st);
void mq_timer_set(u32 q, u32 v, u32 period);
u32 rt_word(void *st, u32 idx);

/* os/dfscfg.c */
void dfs_start(u32 w, u32 u, u32 x);
void dfs_stop(void);
u32 dfs_tick(void);

/* os/dma_chain.c */
void dma_chain_kick(void);

/* os/dmach.c */
void dma_ch_cfg(u32 ch, u32 mode, u32 addr);
void dma_ch_en(u32 ch, u32 on);
void dma_wait_ack(u32 ch);
void dma_ch_off(u32 ch);
u32 dma_start(u32 ch, u32 src);

/* os/dtim.c */
u32 dtim_tick(u32 base, u32 wr);
void bcn_intervals(void);

/* os/events.c */
void mq_count(void);
void ba_tbl_clear(void);
void ev_register_all(void);
void list_push(void *list, void *node);
void bss_evt_set(u32 x);
void mq_count_locked(void);
u32 dl_init(volatile u32 *l);

/* os/ginit.c */
void globals_init(void);

/* os/host_irq.c */
void irq_nop(void);
void cb_nop(void);
u32 thr_wake(u32 i);
u32 thr3_wake(void);

/* os/hostcmd.c */
u8 *hc_fetch(void);
void hc_reply_len(u32 host, u8 *b);
void hc_reply_hdr(u32 host, u8 *b);
void hc_reply_err(u32 host, u8 *b);
u32 hc_dispatch(void);

/* os/hostthr.c */
u32 thr2_wake(void);

/* os/hwq.c */
u32 hwq_full(u32 q);
u32 hwq_peek(u32 q);
u32 hwq_push(u32 v, u32 q);
u32 sq_peek(u32 q);

/* os/ie_find.c */
u32 ret_zero(void);
void mbox_wait(u32 v);
u32 tick_count3(u32 div);
u32 ie_find(const volatile u8 *b, u32 id);

/* os/ie_ht.c */
void ie_ht_set_a(const volatile u8 *b, u32 x);
void ie_ht_set_b(const volatile u8 *b, u32 x);
u32 rate_state_init(void *st);

/* os/init.c */
void fw_init(u32 x);
u32 thr1_create(void);
u32 thr2_create(void);
u32 thr4_create(void);

/* os/key.c */
void key_set(u8 *k, u8 *sta);
void key_del(u8 *k);
u32 tkip_key_load(volatile u8 *e, u32 s, u32 k);
u32 wep_key_group(volatile u8 *e);
u32 wep_key_slot(volatile u8 *e, u32 k);
u32 ccmp_key_of(volatile u8 *e, u32 sel);

/* os/led.c */
u32 led_init(void);
u32 led_off(void);
u32 led_mode2(void);
u32 led_mode1(void);
u32 tick_count2(u32 div);
u32 name32_cpy(volatile u8 *d, const volatile u8 *s);

/* os/libc.c */
void *os_memcpy(void *dst, const void *src, u32 n);
void os_memclr(void *p, u32 n);
void os_dsb(void);

/* os/libc2.c */
s32 os_memcmp(const volatile u8 *a, const volatile u8 *b, u32 n);

/* os/libc3.c */
void os_aeabi_memset(void *d, u32 n, u32 c);

/* os/mac_defaults.c */
u32 ac_blk_clr(u32 e);
void mac_a510_def(void);
void mac_a800_4(void);
void tbtt_slot(u32 i, u32 x);

/* os/mac_init.c */
void mac_init(void *st);

/* os/mac_reg.c */
u32 hif_c10_get(void);
void hif_c2c_set(u32 v);
void mq_reset(void);
u32 mq_pop(u32 *out);
void dpd_tbl_init(void);
void mac_a0_set(u32 i, u32 v);
void mac_a4_set(u32 i, u32 v);
void mac_260_set(u32 i, u32 v);
void mac_e30_set(u32 i, u32 v);
u32 mac_radio_en(u32 on);
void mac_300_b2(u32 on);
void mac_2d4_b1(u32 v);
void mac_644_set(u32 on);
u32 mac_380_count(void);
u32 mac_254_set_wait(u32 bit);
void mac_254_clr(u32 bit);
void mac_ofs_sync(u32 q);
u32 mac_tbl_find(const volatile u8 *mac);
void mac_a2e4(u32 a, u32 v);
void mac_e80_b2(u32 on);
void mac_514_bits(u32 m, u32 on);
void mac_c14_magic(void);

/* os/macmisc.c */
u32 mac_addr_set(u8 *mac);
u32 mac_500_set(u32 m);
u32 mac_600_set(u32 a, u32 b);
u32 mac_640_set(u32 v);
u32 mac_46c_set(u32 on);
u32 mac_e00_clr(u32 i);
u32 ant_update(u32 a, u32 b, u32 c);
u32 tbl_count(void);
u32 rf_reset3(void);
u32 bss_mac_get(u32 id, u8 *out);
u32 own_mac_get(u8 *out, u32 sel, u32 id);
u32 mac2_set(u8 *mac);
u32 ssid_set(u8 *s);
u32 slot_timing(u32 st);
u32 tbl16_load(u16 *src);
u32 hif_ring_init(u32 *p);
u32 hif_copy(u32 unused, u32 n, u32 *src);
u32 mac_cw_init(void);
u32 mac_q_idle(void);
u32 mac_3set(u32 a, u32 b, u32 c);
u32 mac_pre_timing(u32 st);

/* os/macreset.c */
void mac_soft_reset(void);

/* os/macstop.c */
void fw_reenter(void);

/* os/msgpool.c */
u32 msg_pool_init(void);
u32 msg_take(u32 x);

/* os/nullfr.c */
u32 null_send(const volatile u16 *da, const volatile u16 *sa, u32 a2, u32 tid, u32 qos, u32 eosp, volatile u8 *e);

/* os/probe_resp.c */
u32 ht_opmode_set(u32 bss, u32 x);
u32 probe_build(u32 bss, volatile u8 *buf);

/* os/ps_queue.c */
u32 ps_enqueue(u32 sta, u32 pkt, u32 r2, u32 ac, u32 more);
void dma_xfer(u32 ch, u32 a1, u32 src, u32 len, u32 fl);
void rx_desc_post(volatile u8 *d);
u32 txq_kick(u32 ev);

/* os/psdeliver.c */
u32 ps_rx_update(volatile u8 *f, u32 tid, volatile u8 *sta);

/* os/pspoll.c */
u32 ps_poll(volatile u8 *f);

/* os/pwr_load.c */
u32 tick_count(u32 div);
u32 mac_ind_rd(u32 a, u32 b, volatile u32 *out, u32 n);
void fr_rate_desc(volatile u32 *fr);

/* os/radio_boot.c */
void soc_reg_table(void);
void soc_clk_init(void);
void st_rf_variant(void *st);
void st_board_cbs(void *st);
void st_chip_ids(void *st);
void host_mem_init(void);
void mac_e840_init(void);
void st_soc_6c(void *st);
void dma_init(void);
int radio_boot(void *st);

/* os/rate.c */
u32 rt_code(u32 code, u8 *out);
u32 rt_ant(void);
u32 rt_flags(void);
u32 rt_legacy_bw(void);
void rt_mgmt(u8 *b);
u32 rt_ant_set(u32 v);
u32 rt_ant_mask(u32 v);
u32 rt_leg_cls(u32 r);
u32 rt_ht_cls(u32 r, u32 bw);
u32 rt_vht_cls(u32 mcs, u32 bw, u32 nss);
u32 rt_cls(u32 st, u32 k, u32 r);
u32 rt_kbps(u32 *d);
u32 rt_allowed(u32 c, u32 m);

/* os/rate_lim.c */
u32 rt_mode(void);
void rt_tbl_init(void);
u32 rt_limit(u32 sta, u32 idx, u32 gi, u32 bw);
u32 rate_slot_clr(volatile u32 *e);

/* os/rate_load.c */
u32 rt_hw_tbl_load(void);
u32 rt_cls_tbl_load(void);
u32 rt_tbl_reset(void);

/* os/rate_load2.c */
u32 rt_tbl2_load(void);

/* os/rate_word.c */
u32 peer_q_unlink(u32 k, u32 node, u32 q);
u32 rt_cap_ok(u32 sel, u32 rate);
u32 rt_mgmt_word(void *st, u32 idx);

/* os/rateapply.c */
u32 rate_apply(volatile u8 *s, u32 n);
u32 rate_sta_reset(volatile u8 *s);

/* os/ratetab.c */
void rate_tables_build(void);

/* os/ratetbl.c */
u32 rt_tbl14_init(void);
u32 bss_mgmt_rate(u32 id);

/* os/ratew.c */
u32 rate_word(volatile u32 *w, u32 kind, u32 idx, u32 bw, u32 sta);
u32 rate_set_build(volatile u8 *rs, u32 b);

/* os/rf_board.c */
const void *board_rf_tbl(void *st);
const void *board_cau_tbl(void *st);

/* os/rf_boot.c */
void cau_table_m4(const u16 *t);
void rf_boot_regs(void *st);
void rf_boot_dual(void);
u32 rf_cal_upload(void);

/* os/rf_cal.c */
void rf_cal_reset(void);
void rf_cal_loop(void *st);

/* os/rf_misc.c */
u32 cau_read_m5(u32 reg);
void cau_write_m5(u32 reg, u32 v);
u32 cau_chains_test(u32 lo, u32 mask);
u32 cau_xb2_set(u32 v);
u32 rf_cal_set8(u32 a, u32 b);
u32 rf_cal_set4(u32 a, u32 b);
u32 rf_dpd_load(const u16 *buf);
void mac_tbl_clear(void);
void rf_measure(u32 ch, u32 pass, u32 mode, volatile u32 *val, u32 *exp);

/* os/rf_save.c */
void rf_dpd_tbl(void *st);

/* os/rf_txpwr.c */
u32 ch_freq(u32 ch, u32 band, u16 *mhz);
u32 ch_mhz(u32 band, u32 ch);
u32 pwr_rng_get(u32 i, void *dst, u32 set);
u32 pwr_band_idx(u32 band, u32 ch, u32 set);
u32 pwr_lim_get(u32 i, u8 *dst);
u32 rf_txpwr_lim(void *st, void *dst);

/* os/rfmode.c */
void rf_mode_cfg(void *st, u32 m);

/* os/ring.c */
u32 ring_reclaim(void *r);
void ring_fill(void *r);
void peer_tbl_init(void);
u32 rx_desc_peek(void);

/* os/ringinit.c */
void ring_init(void);

/* os/rtos.c */
u32 rtos_bytepool_init(u32 id);
u32 rtos_q_send(u32 q, u32 msg);
u32 rtos_q_recv(u32 q, u32 a, u32 b);
u32 rtos_q_poll(u32 q, u32 a);
u32 rom_q_91e(u32 i, u32 b, u32 c, u32 d);
u32 rom_q_8de(u32 i, u32 b, u32 c, u32 d);
u32 rom_q_8f4(u32 i, u32 b, u32 c, u32 d);

/* os/rtos2.c */
u32 rtos_timer_register(u32 idx, u32 x, u32 y);
u32 rtos_timer_start(u32 idx, u32 ticks, u32 resched);

/* os/rtos3.c */
u32 rtos_ev_register(u32 idx, u32 ev, u32 b, u32 c, u32 d);
u32 rtos_thread_create(u32 idx, u32 entry, u32 input, u32 name, u32 size, u32 prio);
u32 rtos_ev_get(u32 a, u32 b);
u32 rtos_ev_set(u32 a, u32 b);
u32 slot_clr(u32 i);

/* os/rxchain.c */
u32 rx_chain_build(void);

/* os/rxcrypt.c */
u32 rx_decrypt(volatile u8 *h, u32 dst, volatile u8 *e, u32 hl);

/* os/rxdata.c */
u32 rx_pn_out(u32 h);
u32 rx_data_pass(void);

/* os/rxframe.c */
u32 rx_frame(u32 i);

/* os/rxreclaim.c */
void rx_buf_reclaim(void);
void ps_buf_age(void);
void ba_flush(u32 tid);

/* os/rxthread.c */
void rx_stat_log(volatile u8 *f);
u32 rx_stat_pop(volatile u8 *d);

/* os/sq_entry.c */
u32 sq_ent(u32 i);
u32 sq_ent_20(u32 i);
u32 sq_ent_60(u32 i);

/* os/sqinit.c */
void sqram_tables_build(void);

/* os/sta.c */
u32 sta_add(u32 macid, u8 *mac, u32 aid, u32 unused, u32 rates, u8 *p6, u32 v7);
void sta_vht_left(u8 *rates);
void sta_rates(u8 *r, u8 *mac, u32 idx, u32 r9in, u32 slin);
u32 sta_ht_mode(u32 idx);
u32 sta_w30(u32 i);
u32 sta_w34(u32 i);
u32 sta_flag5(u32 i);
u32 sta_ht40(u32 i);
u32 sta_ht_cap(u32 i, u32 lim);

/* os/sta_hash.c */
u32 sta_hash_find(const volatile u8 *mac, volatile u32 *pe, volatile u32 *pidx);
void mac_ctx_init(void);
u32 sta_find_ctx(const volatile u8 *mac);

/* os/sta_init.c */
u32 rx_gain_step(void);
u32 sta_rate_init(volatile u8 *s, u32 x);
void sta_slot_init(u32 i, u32 f);
void all_sta_init(void);
void csa_arm(u32 b, u32 v);

/* os/statbl.c */
u32 sta_insert(u8 *T);
void key_slot_free(u8 *p);
u32 sta_remove(u8 *mac);
u32 sta_ctx_init(u32 macid, u32 aid, u32 sid, u8 *T);
u32 sta_rate_blk(u32 macid, u8 *r, u32 idx);
u32 sta_set_ids(u8 *mac, u32 aid, u32 sid);
u32 sta_tid_set(u32 p, u32 tid, u32 v);
u32 tbl_alloc(u32 l);
u32 sta_unlink(u8 *mac);
void sta_ctx_flush(u32 sid);
u32 sta_macs(u8 *out);

/* os/statedump.c */
void state_dump(u32 dst);

/* os/tim.c */
void tim_update(u32 bss, u32 aid, u32 set);
u32 mac_ind_wr(u32 a, u32 b, const volatile u32 *d, u32 n);
void tim_update_if(u32 bss, u32 aid, u32 set);

/* os/txcrypt.c */
void tx_encrypt(volatile u8 *fr, volatile u8 *e);

/* os/txdesc.c */
u32 tx_desc_post(volatile u8 *fr, s32 q, u32 n, u32 flag, u32 a5, u32 a6);
u32 hwc_ccmp_rx_dma(volatile u8 *h, u32 a, u32 t, u32 n, u32 a5);

/* os/txdone.c */
u32 tx_done(void);

/* os/txenq.c */
u32 txq_enqueue(volatile u8 *pkt, u32 q);

/* os/txhost.c */
u32 tx_from_host(volatile u8 *hd, u32 buf, volatile u32 *paid, volatile u32 *pq, volatile u32 *pe);

/* os/txprep.c */
u32 tx_prepare(volatile u8 *fr, volatile u8 *e, u32 q, u32 aid);

/* os/txpwr_tbl.c */
u32 pwr_tbl_get(u32 band, u32 ch, u32 mode, u32 sel);
void pwr_tbl_for(volatile u16 *out, u32 band, u32 ch, u32 mode, u32 sel);

/* os/txq.c */
u32 txq_cfg(u32 q, u8 *t, u32 a, u32 b, u32 c);
u32 ch_center(u32 ch, u32 bw);
u32 tid_queue(u32 i);
void ac_mark(u32 i);

/* os/txreclaim.c */
void tx_reclaim_all(void);

/* os/txrm.c */
u32 txq_remove(u32 pkt, u32 q, u32 rel);

/* os/txsched.c */
u32 lab_order(u32 v);
void lab_frame(u32 p);
void softba_set(u32 n, u32 v);
u32 softba_count(u32 n);
u32 softba_queue(u32 q);
u32 softba_again(u32 n);
void softba_old(u32 q);
void softba_begin(u32 q, u32 p);
void softba_open(u32 r4, u32 sta, u32 bytes, u32 dens, const u8 *L);
void softba_refill(u32 q);
u32 softba_enqueue(volatile u8 *fr, u32 q);
void softba_tick(void);
u32 softba_closing(u32 q);
void softba_close(u32 r4);
void softba_ba(u32 match, u32 q);
void softba_late(u32 q);
u32 softba_wait(u32 q);
u32 softba_poll(void);
u32 softba_turn(u32 q);
void softba_next(u32 q);
u32 softba_tries(u32 q);
u32 softba_rts(u32 q, u32 more);
u32 softba_room(u32 q, u32 w, u32 safe);
void softba_back(u32 q, u32 status);
u32 ba_rtx_look(u32 n, u32 t0, u32 most);
u32 softba_first(u32 q);
u32 softba_probe(u32 q);
u32 softba_answer(u32 q);
u32 softba_silent(u32 id);
u32 softba_ahead(u32 q, u32 again, u32 d);
u32 softba_passed(u32 q, u32 seq);
void softba_pm(u32 h);
void softba_heard(u32 sta, u32 d);
void softba_check(u32 sta, const u8 *L);
u32 softba_asleep(u32 q, u32 again);
void softba_hold(u32 q);
void softba_go(u32 q);
u32 softba_tail(u32 q, u32 v);
void softba_sent(u32 q, u32 n, u32 seq);
u32 softba_mine(u32 q, u32 start, const volatile u8 *bits);
void softba_came(u32 q, u32 t0);
u32 txq_sched(u32 q);

/* os/txsubmit.c */
u32 tx_hw_submit(volatile u8 *fr, s32 q, u32 a2, u32 a3, u32 a5);
u32 tx_submit_key(volatile u8 *fr, s32 q, volatile u8 *e);

/* os/txthr.c */
u32 qnull_send(u32 sta, u32 tid, u32 eosp, u32 ack);
u32 ndpa_send(u32 sta);

/* in assembly */
void cau_bic(u32 reg, u32 bits);
void cau_mode(u32 mode);
void cau_orr8(u32 reg, u32 bits);
u32 cau_read(u32 reg);
u32 cau_read_m4(u32 reg);
void cau_table(const void *tbl);
void cau_table_dual(const void *tbl);
void cau_wait(void);
void cau_write(u32 reg, u32 val);
void cau_write_m4(u32 reg, u32 val);
void delay(u32 n);
void delay1k(void);
void hook_cache_mmu(void);
void hook_irq(void);
void rf_bic(u32 idx, u32 bits);
void rf_chan(void *st);
u32 rf_chsel(u32 ch, u32 band, u32 bw, u32 bw2);
void rf_or(u32 idx, u32 bits);
int rf_orch(void *st);
u32 rf_rd(u32 idx);
void rf_table(const void *tbl);
void rf_wr(u32 idx, u32 val);
void rom_6024(u32 a);
void rom_reenter(void);
#endif
