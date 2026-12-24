    .syntax unified
    .arch armv6t2
    .thumb
    .text
    .section .text.ve_cau_mode,"ax",%progbits
    .align 1
    .global ve_cau_mode
    .thumb_func
ve_cau_mode:
    push {ip, lr}
    bl cau_mode
    pop {ip, pc}
    .section .text.ve_cau_wait,"ax",%progbits
    .align 1
    .global ve_cau_wait
    .thumb_func
ve_cau_wait:
    push {r3, ip, lr}
    bl cau_wait
    pop {r3, ip, pc}
    .section .text.ve_hif_two,"ax",%progbits
    .align 1
    .global ve_hif_two
    .thumb_func
ve_hif_two:
    push {r1, r2, r3, ip, lr}
    bl hif_two
    pop {r1, r2, r3, ip, pc}
    .section .text.ve_hif_c10_get,"ax",%progbits
    .align 1
    .global ve_hif_c10_get
    .thumb_func
ve_hif_c10_get:
    push {r1, r2, r3, ip, lr}
    bl hif_c10_get
    pop {r1, r2, r3, ip, pc}
    .section .text.ve_hif_c2c_set,"ax",%progbits
    .align 1
    .global ve_hif_c2c_set
    .thumb_func
ve_hif_c2c_set:
    push {r0, r2, r3, ip, lr}
    bl hif_c2c_set
    pop {r0, r2, r3, ip, pc}
    .section .text.ve_mq_reset,"ax",%progbits
    .align 1
    .global ve_mq_reset
    .thumb_func
ve_mq_reset:
    push {r2, r3, ip, lr}
    bl mq_reset
    pop {r2, r3, ip, pc}
    .section .text.ve_mq_pop,"ax",%progbits
    .align 1
    .global ve_mq_pop
    .thumb_func
ve_mq_pop:
    push {r3, ip, lr}
    bl mq_pop
    pop {r3, ip, pc}
    .section .text.ve_dpd_tbl_init,"ax",%progbits
    .align 1
    .global ve_dpd_tbl_init
    .thumb_func
ve_dpd_tbl_init:
    push {r3, ip, lr}
    bl dpd_tbl_init
    pop {r3, ip, pc}
    .section .text.ve_mac_a0_set,"ax",%progbits
    .align 1
    .global ve_mac_a0_set
    .thumb_func
ve_mac_a0_set:
    push {r1, r3, ip, lr}
    bl mac_a0_set
    pop {r1, r3, ip, pc}
    .section .text.ve_mac_a4_set,"ax",%progbits
    .align 1
    .global ve_mac_a4_set
    .thumb_func
ve_mac_a4_set:
    push {r1, r3, ip, lr}
    bl mac_a4_set
    pop {r1, r3, ip, pc}
    .section .text.ve_mac_260_set,"ax",%progbits
    .align 1
    .global ve_mac_260_set
    .thumb_func
ve_mac_260_set:
    push {r1, r3, ip, lr}
    bl mac_260_set
    pop {r1, r3, ip, pc}
    .section .text.ve_mac_e30_set,"ax",%progbits
    .align 1
    .global ve_mac_e30_set
    .thumb_func
ve_mac_e30_set:
    push {r3, ip, lr}
    bl mac_e30_set
    pop {r3, ip, pc}
    .section .text.ve_mac_radio_en,"ax",%progbits
    .align 1
    .global ve_mac_radio_en
    .thumb_func
ve_mac_radio_en:
    push {r2, r3, ip, lr}
    bl mac_radio_en
    pop {r2, r3, ip, pc}
    .section .text.ve_mac_300_b2,"ax",%progbits
    .align 1
    .global ve_mac_300_b2
    .thumb_func
ve_mac_300_b2:
    push {r2, r3, ip, lr}
    bl mac_300_b2
    pop {r2, r3, ip, pc}
    .section .text.ve_mac_2d4_b1,"ax",%progbits
    .align 1
    .global ve_mac_2d4_b1
    .thumb_func
ve_mac_2d4_b1:
    push {r2, r3, ip, lr}
    bl mac_2d4_b1
    pop {r2, r3, ip, pc}
    .section .text.ve_mac_644_set,"ax",%progbits
    .align 1
    .global ve_mac_644_set
    .thumb_func
ve_mac_644_set:
    push {r2, r3, ip, lr}
    bl mac_644_set
    pop {r2, r3, ip, pc}
    .section .text.ve_rf_rd,"ax",%progbits
    .align 1
    .global ve_rf_rd
    .thumb_func
ve_rf_rd:
    push {r2, r3, ip, lr}
    bl rf_rd
    pop {r2, r3, ip, pc}
    .section .text.ve_rf_wr,"ax",%progbits
    .align 1
    .global ve_rf_wr
    .thumb_func
ve_rf_wr:
    push {r0, r1, r3, ip, lr}
    bl rf_wr
    pop {r0, r1, r3, ip, pc}
    .section .text.ve_ba_win,"ax",%progbits
    .align 1
    .global ve_ba_win
    .thumb_func
ve_ba_win:
    push {ip, lr}
    bl ba_win
    pop {ip, pc}
    .section .text.ve_ch_freq,"ax",%progbits
    .align 1
    .global ve_ch_freq
    .thumb_func
ve_ch_freq:
    push {r1, r2, ip, lr}
    bl ch_freq
    pop {r1, r2, ip, pc}
    .section .text.ve_rt_code,"ax",%progbits
    .align 1
    .global ve_rt_code
    .thumb_func
ve_rt_code:
    push {r1, ip, lr}
    bl rt_code
    pop {r1, ip, pc}
    .section .text.ve_rt_ant,"ax",%progbits
    .align 1
    .global ve_rt_ant
    .thumb_func
ve_rt_ant:
    push {r1, r2, r3, ip, lr}
    bl rt_ant
    pop {r1, r2, r3, ip, pc}
    .section .text.ve_rt_leg_cls,"ax",%progbits
    .align 1
    .global ve_rt_leg_cls
    .thumb_func
ve_rt_leg_cls:
    push {r2, r3, ip, lr}
    bl rt_leg_cls
    pop {r2, r3, ip, pc}
    .section .text.ve_rt_ht_cls,"ax",%progbits
    .align 1
    .global ve_rt_ht_cls
    .thumb_func
ve_rt_ht_cls:
    push {r1, r2, r3, ip, lr}
    bl rt_ht_cls
    pop {r1, r2, r3, ip, pc}
    .section .text.ve_rt_vht_cls,"ax",%progbits
    .align 1
    .global ve_rt_vht_cls
    .thumb_func
ve_rt_vht_cls:
    push {r1, ip, lr}
    bl rt_vht_cls
    pop {r1, ip, pc}
    .section .text.ve_sta_ht_mode,"ax",%progbits
    .align 1
    .global ve_sta_ht_mode
    .thumb_func
ve_sta_ht_mode:
    push {r3, ip, lr}
    bl sta_ht_mode
    pop {r3, ip, pc}
    .section .text.ve_bss_bcn_trim,"ax",%progbits
    .align 1
    .global ve_bss_bcn_trim
    .thumb_func
ve_bss_bcn_trim:
    push {ip, lr}
    bl bss_bcn_trim
    pop {ip, pc}
    .section .text.ve_rt_kbps,"ax",%progbits
    .align 1
    .global ve_rt_kbps
    .thumb_func
ve_rt_kbps:
    push {r1, r2, r3, ip, lr}
    bl rt_kbps
    pop {r1, r2, r3, ip, pc}
    .section .text.ve_mac_cw_init,"ax",%progbits
    .align 1
    .global ve_mac_cw_init
    .thumb_func
ve_mac_cw_init:
    push {r3, ip, lr}
    bl mac_cw_init
    pop {r3, ip, pc}
    .section .text.ve_mac_3set,"ax",%progbits
    .align 1
    .global ve_mac_3set
    .thumb_func
ve_mac_3set:
    push {r0, r1, r2, ip, lr}
    bl mac_3set
    pop {r0, r1, r2, ip, pc}
    .section .text.ve_mac_pre_timing,"ax",%progbits
    .align 1
    .global ve_mac_pre_timing
    .thumb_func
ve_mac_pre_timing:
    push {r2, r3, ip, lr}
    bl mac_pre_timing
    pop {r2, r3, ip, pc}
    .section .text.ve_pwr_tbl_for,"ax",%progbits
    .align 1
    .global ve_pwr_tbl_for
    .thumb_func
ve_pwr_tbl_for:
    push {r0, r3, ip, lr}
    sub sp, #4
    ldr ip, [sp, #20]
    str ip, [sp, #0]
    bl pwr_tbl_for
    add sp, #4
    pop {r0, r3, ip, pc}
    .section .text.ve_hwc_wep_tx,"ax",%progbits
    .align 1
    .global ve_hwc_wep_tx
    .thumb_func
ve_hwc_wep_tx:
    push {r2, r3, ip, lr}
    bl hwc_wep_tx
    pop {r2, r3, ip, pc}
    .section .text.ve_hwc_wep_rx,"ax",%progbits
    .align 1
    .global ve_hwc_wep_rx
    .thumb_func
ve_hwc_wep_rx:
    push {r3, ip, lr}
    bl hwc_wep_rx
    pop {r3, ip, pc}
    .section .text.ve_hwc_tkip_tx,"ax",%progbits
    .align 1
    .global ve_hwc_tkip_tx
    .thumb_func
ve_hwc_tkip_tx:
    push {r2, r3, lr}
    sub sp, #4
    ldr ip, [sp, #16]
    str ip, [sp, #0]
    bl hwc_tkip_tx
    add sp, #4
    pop {r2, r3, pc}
    .section .text.ve_hwc_tkip_rx,"ax",%progbits
    .align 1
    .global ve_hwc_tkip_rx
    .thumb_func
ve_hwc_tkip_rx:
    push {r0, r1, r2, lr}
    bl hwc_tkip_rx
    pop {r0, r1, r2, pc}
    .section .text.ve_rt_mode,"ax",%progbits
    .align 1
    .global ve_rt_mode
    .thumb_func
ve_rt_mode:
    push {r1, r2, r3, ip, lr}
    bl rt_mode
    pop {r1, r2, r3, ip, pc}
    .section .text.ve_sta_slot_match,"ax",%progbits
    .align 1
    .global ve_sta_slot_match
    .thumb_func
ve_sta_slot_match:
    push {r3, ip, lr}
    bl sta_slot_match
    pop {r3, ip, pc}
    .section .text.ve_rt_rate_kbps,"ax",%progbits
    .align 1
    .global ve_rt_rate_kbps
    .thumb_func
ve_rt_rate_kbps:
    push {r1, r2, r3, lr}
    bl rt_rate_kbps
    pop {r1, r2, r3, pc}
    .section .text.ve_ba_rx_frame,"ax",%progbits
    .align 1
    .global ve_ba_rx_frame
    .thumb_func
ve_ba_rx_frame:
    push {r3, ip, lr}
    bl ba_rx_frame
    pop {r3, ip, pc}
    .section .text.ve_mq_timer_set,"ax",%progbits
    .align 1
    .global ve_mq_timer_set
    .thumb_func
ve_mq_timer_set:
    push {r2, ip, lr}
    bl mq_timer_set
    pop {r2, ip, pc}
    .section .text.ve_ring_fill,"ax",%progbits
    .align 1
    .global ve_ring_fill
    .thumb_func
ve_ring_fill:
    push {ip, lr}
    bl ring_fill
    pop {ip, pc}
    .section .text.ve_peer_tbl_init,"ax",%progbits
    .align 1
    .global ve_peer_tbl_init
    .thumb_func
ve_peer_tbl_init:
    push {ip, lr}
    bl peer_tbl_init
    pop {ip, pc}
    .section .text.ve_irq_restore,"ax",%progbits
    .align 1
    .global ve_irq_restore
    .thumb_func
ve_irq_restore:
    push {r2, r3, ip, lr}
    bl irq_restore
    pop {r2, r3, ip, pc}
    .section .text.ve_rtos_bytepool_init,"ax",%progbits
    .align 1
    .global ve_rtos_bytepool_init
    .thumb_func
ve_rtos_bytepool_init:
    push {r1, r2, r3, ip, lr}
    bl rtos_bytepool_init
    pop {r1, r2, r3, ip, pc}
    .section .text.ve_rtos_timer_register,"ax",%progbits
    .align 1
    .global ve_rtos_timer_register
    .thumb_func
ve_rtos_timer_register:
    push {r1, r2, ip, lr}
    bl rtos_timer_register
    pop {r1, r2, ip, pc}
    .section .text.ve_rtos_ev_register,"ax",%progbits
    .align 1
    .global ve_rtos_ev_register
    .thumb_func
ve_rtos_ev_register:
    push {r1, r2, r3, ip, lr}
    sub sp, #4
    ldr ip, [sp, #24]
    str ip, [sp, #0]
    bl rtos_ev_register
    add sp, #4
    pop {r1, r2, r3, ip, pc}
    .section .text.ve_rtos_thread_create,"ax",%progbits
    .align 1
    .global ve_rtos_thread_create
    .thumb_func
ve_rtos_thread_create:
    push {r3, lr}
    sub sp, #8
    ldr ip, [sp, #16]
    str ip, [sp, #0]
    ldr ip, [sp, #20]
    str ip, [sp, #4]
    bl rtos_thread_create
    add sp, #8
    pop {r3, pc}
    .section .text.ve_wep_key_group,"ax",%progbits
    .align 1
    .global ve_wep_key_group
    .thumb_func
ve_wep_key_group:
    push {ip, lr}
    bl wep_key_group
    pop {ip, pc}
    .section .text.ve_wep_key_slot,"ax",%progbits
    .align 1
    .global ve_wep_key_slot
    .thumb_func
ve_wep_key_slot:
    push {ip, lr}
    bl wep_key_slot
    pop {ip, pc}
    .section .text.ve_ccmp_key_of,"ax",%progbits
    .align 1
    .global ve_ccmp_key_of
    .thumb_func
ve_ccmp_key_of:
    push {r2, r3, ip, lr}
    bl ccmp_key_of
    pop {r2, r3, ip, pc}
    .section .text.ve_fr_rate_desc,"ax",%progbits
    .align 1
    .global ve_fr_rate_desc
    .thumb_func
ve_fr_rate_desc:
    push {r0, ip, lr}
    bl fr_rate_desc
    pop {r0, ip, pc}
    .section .text.ve_os_memcmp,"ax",%progbits
    .align 1
    .global ve_os_memcmp
    .thumb_func
ve_os_memcmp:
    push {ip, lr}
    bl os_memcmp
    pop {ip, pc}
    .section .text.ve_led_init,"ax",%progbits
    .align 1
    .global ve_led_init
    .thumb_func
ve_led_init:
    push {r3, ip, lr}
    bl led_init
    pop {r3, ip, pc}
    .section .text.ve_led_off,"ax",%progbits
    .align 1
    .global ve_led_off
    .thumb_func
ve_led_off:
    push {r3, ip, lr}
    bl led_off
    pop {r3, ip, pc}
    .section .text.ve_led_mode2,"ax",%progbits
    .align 1
    .global ve_led_mode2
    .thumb_func
ve_led_mode2:
    push {r3, ip, lr}
    bl led_mode2
    pop {r3, ip, pc}
    .section .text.ve_led_mode1,"ax",%progbits
    .align 1
    .global ve_led_mode1
    .thumb_func
ve_led_mode1:
    push {r3, ip, lr}
    bl led_mode1
    pop {r3, ip, pc}
    .section .text.ve_name32_cpy,"ax",%progbits
    .align 1
    .global ve_name32_cpy
    .thumb_func
ve_name32_cpy:
    push {ip, lr}
    bl name32_cpy
    pop {ip, pc}
    .section .text.ve_mac_e80_b2,"ax",%progbits
    .align 1
    .global ve_mac_e80_b2
    .thumb_func
ve_mac_e80_b2:
    push {r2, r3, ip, lr}
    bl mac_e80_b2
    pop {r2, r3, ip, pc}
    .section .text.ve_mac_514_bits,"ax",%progbits
    .align 1
    .global ve_mac_514_bits
    .thumb_func
ve_mac_514_bits:
    push {r0, r3, ip, lr}
    bl mac_514_bits
    pop {r0, r3, ip, pc}
    .section .text.ve_mac_c14_magic,"ax",%progbits
    .align 1
    .global ve_mac_c14_magic
    .thumb_func
ve_mac_c14_magic:
    push {r2, r3, ip, lr}
    bl mac_c14_magic
    pop {r2, r3, ip, pc}
    .section .text.ve_sq_ent,"ax",%progbits
    .align 1
    .global ve_sq_ent
    .thumb_func
ve_sq_ent:
    push {r2, r3, ip, lr}
    bl sq_ent
    pop {r2, r3, ip, pc}
    .section .text.ve_sq_ent_20,"ax",%progbits
    .align 1
    .global ve_sq_ent_20
    .thumb_func
ve_sq_ent_20:
    push {r2, r3, ip, lr}
    bl sq_ent_20
    pop {r2, r3, ip, pc}
    .section .text.ve_sq_ent_60,"ax",%progbits
    .align 1
    .global ve_sq_ent_60
    .thumb_func
ve_sq_ent_60:
    push {r2, r3, ip, lr}
    bl sq_ent_60
    pop {r2, r3, ip, pc}
    .section .text.ve_sta_flag5,"ax",%progbits
    .align 1
    .global ve_sta_flag5
    .thumb_func
ve_sta_flag5:
    push {r2, r3, ip, lr}
    bl sta_flag5
    pop {r2, r3, ip, pc}
    .section .text.ve_dma_wait_ack,"ax",%progbits
    .align 1
    .global ve_dma_wait_ack
    .thumb_func
ve_dma_wait_ack:
    push {r2, r3, ip, lr}
    bl dma_wait_ack
    pop {r2, r3, ip, pc}
    .section .text.ve_sta_w30,"ax",%progbits
    .align 1
    .global ve_sta_w30
    .thumb_func
ve_sta_w30:
    push {r2, r3, ip, lr}
    bl sta_w30
    pop {r2, r3, ip, pc}
    .section .text.ve_sta_w34,"ax",%progbits
    .align 1
    .global ve_sta_w34
    .thumb_func
ve_sta_w34:
    push {r2, r3, ip, lr}
    bl sta_w34
    pop {r2, r3, ip, pc}
    .section .text.ve_cfg_bd_flags,"ax",%progbits
    .align 1
    .global ve_cfg_bd_flags
    .thumb_func
ve_cfg_bd_flags:
    push {r1, r2, r3, ip, lr}
    bl cfg_bd_flags
    pop {r1, r2, r3, ip, pc}
    .section .text.ve_ret_zero,"ax",%progbits
    .align 1
    .global ve_ret_zero
    .thumb_func
ve_ret_zero:
    push {r1, r2, r3, ip, lr}
    bl ret_zero
    pop {r1, r2, r3, ip, pc}
    .section .text.ve_tid_queue,"ax",%progbits
    .align 1
    .global ve_tid_queue
    .thumb_func
ve_tid_queue:
    push {r2, r3, ip, lr}
    bl tid_queue
    pop {r2, r3, ip, pc}
    .section .text.ve_mbox_wait,"ax",%progbits
    .align 1
    .global ve_mbox_wait
    .thumb_func
ve_mbox_wait:
    push {r2, r3, ip, lr}
    bl mbox_wait
    pop {r2, r3, ip, pc}
    .section .text.ve_rx_stat_log,"ax",%progbits
    .align 1
    .global ve_rx_stat_log
    .thumb_func
ve_rx_stat_log:
    push {ip, lr}
    bl rx_stat_log
    pop {ip, pc}
    .section .text.ve_ptr_bad,"ax",%progbits
    .align 1
    .global ve_ptr_bad
    .thumb_func
ve_ptr_bad:
    push {r3, ip, lr}
    bl ptr_bad
    pop {r3, ip, pc}
    .section .text.ve_mac_a2e4,"ax",%progbits
    .align 1
    .global ve_mac_a2e4
    .thumb_func
ve_mac_a2e4:
    push {r1, r2, r3, ip, lr}
    bl mac_a2e4
    pop {r1, r2, r3, ip, pc}
    .section .text.ve_rx_decrypt,"ax",%progbits
    .align 1
    .global ve_rx_decrypt
    .thumb_func
ve_rx_decrypt:
    push {r3, ip, lr}
    bl rx_decrypt
    pop {r3, ip, pc}
    .section .text.ve_tim_update_if,"ax",%progbits
    .align 1
    .global ve_tim_update_if
    .thumb_func
ve_tim_update_if:
    push {r0, r1, r2, ip, lr}
    bl tim_update_if
    pop {r0, r1, r2, ip, pc}
    .section .text.ve_ba_tbl_rd,"ax",%progbits
    .align 1
    .global ve_ba_tbl_rd
    .thumb_func
ve_ba_tbl_rd:
    push {r1, r2, ip, lr}
    bl ba_tbl_rd
    pop {r1, r2, ip, pc}
    .section .text.ve_mac_254_clr,"ax",%progbits
    .align 1
    .global ve_mac_254_clr
    .thumb_func
ve_mac_254_clr:
    push {r0, ip, lr}
    bl mac_254_clr
    pop {r0, ip, pc}
    .section .text.ve_dl_init,"ax",%progbits
    .align 1
    .global ve_dl_init
    .thumb_func
ve_dl_init:
    push {r0, r2, r3, ip, lr}
    bl dl_init
    pop {r0, r2, r3, ip, pc}
    .section .text.ve_cau_tbl_load,"ax",%progbits
    .align 1
    .global ve_cau_tbl_load
    .thumb_func
ve_cau_tbl_load:
    push {ip, lr}
    bl cau_tbl_load
    pop {ip, pc}
    .section .text.ve_rf_tbl_sel,"ax",%progbits
    .align 1
    .global ve_rf_tbl_sel
    .thumb_func
ve_rf_tbl_sel:
    push {r3, ip, lr}
    bl rf_tbl_sel
    pop {r3, ip, pc}
    .section .text.ve_rx_stat_pop,"ax",%progbits
    .align 1
    .global ve_rx_stat_pop
    .thumb_func
ve_rx_stat_pop:
    push {r0, ip, lr}
    bl rx_stat_pop
    pop {r0, ip, pc}
    .section .text.ve_cfg_ec,"ax",%progbits
    .align 1
    .global ve_cfg_ec
    .thumb_func
ve_cfg_ec:
    push {r1, r2, r3, ip, lr}
    bl cfg_ec
    pop {r1, r2, r3, ip, pc}
    .section .text.ve_ie_country_fix,"ax",%progbits
    .align 1
    .global ve_ie_country_fix
    .thumb_func
ve_ie_country_fix:
    push {ip, lr}
    bl ie_country_fix
    pop {ip, pc}
    .section .text.ve_mac_254_set_wait,"ax",%progbits
    .align 1
    .global ve_mac_254_set_wait
    .thumb_func
ve_mac_254_set_wait:
    push {ip, lr}
    bl mac_254_set_wait
    pop {ip, pc}
    .section .text.ve_buf_alloc_len,"ax",%progbits
    .align 1
    .global ve_buf_alloc_len
    .thumb_func
ve_buf_alloc_len:
    push {ip, lr}
    bl buf_alloc_len
    pop {ip, pc}
    .section .text.ve_ba_seq_get,"ax",%progbits
    .align 1
    .global ve_ba_seq_get
    .thumb_func
ve_ba_seq_get:
    push {r1, r2, r3, ip, lr}
    bl ba_seq_get
    pop {r1, r2, r3, ip, pc}
    .section .text.ve_ba_seq_inc,"ax",%progbits
    .align 1
    .global ve_ba_seq_inc
    .thumb_func
ve_ba_seq_inc:
    push {r2, r3, ip, lr}
    bl ba_seq_inc
    pop {r2, r3, ip, pc}
    .section .text.ve_bss_cnt4,"ax",%progbits
    .align 1
    .global ve_bss_cnt4
    .thumb_func
ve_bss_cnt4:
    push {r1, r2, r3, ip, lr}
    bl bss_cnt4
    pop {r1, r2, r3, ip, pc}
    .section .text.ve_bss_evt_set,"ax",%progbits
    .align 1
    .global ve_bss_evt_set
    .thumb_func
ve_bss_evt_set:
    push {ip, lr}
    bl bss_evt_set
    pop {ip, pc}
    .section .text.ve_rate_slot_clr,"ax",%progbits
    .align 1
    .global ve_rate_slot_clr
    .thumb_func
ve_rate_slot_clr:
    push {r2, r3, ip, lr}
    bl rate_slot_clr
    pop {r2, r3, ip, pc}
    .section .text.ve_ac_mark,"ax",%progbits
    .align 1
    .global ve_ac_mark
    .thumb_func
ve_ac_mark:
    push {r3, ip, lr}
    bl ac_mark
    pop {r3, ip, pc}
    .section .text.ve_mac_ofs_sync,"ax",%progbits
    .align 1
    .global ve_mac_ofs_sync
    .thumb_func
ve_mac_ofs_sync:
    push {r2, r3, ip, lr}
    bl mac_ofs_sync
    pop {r2, r3, ip, pc}
    .section .text.ve_tx_prepare,"ax",%progbits
    .align 1
    .global ve_tx_prepare
    .thumb_func
ve_tx_prepare:
    push {r0, r1, r2, r3, ip, lr}
    bl tx_prepare
    pop {r0, r1, r2, r3, ip, pc}
    .section .text.ve_popcount,"ax",%progbits
    .align 1
    .global ve_popcount
    .thumb_func
ve_popcount:
    push {r3, ip, lr}
    bl popcount
    pop {r3, ip, pc}
    .section .text.ve_ba_bar_match,"ax",%progbits
    .align 1
    .global ve_ba_bar_match
    .thumb_func
ve_ba_bar_match:
    push {ip, lr}
    bl ba_bar_match
    pop {ip, pc}
    .section .text.ve_sta_ldpc,"ax",%progbits
    .align 1
    .global ve_sta_ldpc
    .thumb_func
ve_sta_ldpc:
    push {r1, ip, lr}
    bl sta_ldpc
    pop {r1, ip, pc}
    .section .text.ve_delay,"ax",%progbits
    .align 1
    .global ve_delay
    .thumb_func
ve_delay:
    push {r2, r3, ip, lr}
    bl delay
    pop {r2, r3, ip, pc}
    .section .text.ve_delay1k,"ax",%progbits
    .align 1
    .global ve_delay1k
    .thumb_func
ve_delay1k:
    push {r1, r2, r3, ip, lr}
    bl delay1k
    pop {r1, r2, r3, ip, pc}
    .section .text.ve_mac_a510_def,"ax",%progbits
    .align 1
    .global ve_mac_a510_def
    .thumb_func
ve_mac_a510_def:
    push {r2, r3, ip, lr}
    bl mac_a510_def
    pop {r2, r3, ip, pc}
    .section .text.ve_bw_pair,"ax",%progbits
    .align 1
    .global ve_bw_pair
    .thumb_func
ve_bw_pair:
    push {r0, r3, ip, lr}
    bl bw_pair
    pop {r0, r3, ip, pc}
    .section .text.ve_mac_a800_4,"ax",%progbits
    .align 1
    .global ve_mac_a800_4
    .thumb_func
ve_mac_a800_4:
    push {r2, r3, ip, lr}
    bl mac_a800_4
    pop {r2, r3, ip, pc}
    .section .text.ve_pool_range,"ax",%progbits
    .align 1
    .global ve_pool_range
    .thumb_func
ve_pool_range:
    push {r0, r1, r3, ip, lr}
    bl pool_range
    pop {r0, r1, r3, ip, pc}
    .section .text.ve_cfg_8c,"ax",%progbits
    .align 1
    .global ve_cfg_8c
    .thumb_func
ve_cfg_8c:
    push {r1, r2, r3, ip, lr}
    bl cfg_8c
    pop {r1, r2, r3, ip, pc}
    .section .text.ve_cfg_8d,"ax",%progbits
    .align 1
    .global ve_cfg_8d
    .thumb_func
ve_cfg_8d:
    push {r1, r2, r3, ip, lr}
    bl cfg_8d
    pop {r1, r2, r3, ip, pc}
    .section .text.ve_cfg_8e,"ax",%progbits
    .align 1
    .global ve_cfg_8e
    .thumb_func
ve_cfg_8e:
    push {r1, r2, r3, ip, lr}
    bl cfg_8e
    pop {r1, r2, r3, ip, pc}
    .section .text.ve_cfg_1ca98,"ax",%progbits
    .align 1
    .global ve_cfg_1ca98
    .thumb_func
ve_cfg_1ca98:
    push {r1, r2, r3, ip, lr}
    bl cfg_1ca98
    pop {r1, r2, r3, ip, pc}
    .section .text.ve_tbtt_slot,"ax",%progbits
    .align 1
    .global ve_tbtt_slot
    .thumb_func
ve_tbtt_slot:
    push {ip, lr}
    bl tbtt_slot
    pop {ip, pc}
    .section .text.ve_rings_sync,"ax",%progbits
    .align 1
    .global ve_rings_sync
    .thumb_func
ve_rings_sync:
    push {ip, lr}
    bl rings_sync
    pop {ip, pc}
    .section .text.ve_tx_pick_q,"ax",%progbits
    .align 1
    .global ve_tx_pick_q
    .thumb_func
ve_tx_pick_q:
    push {ip, lr}
    bl tx_pick_q
    pop {ip, pc}
    .section .text.ve_pwr_mode_cls,"ax",%progbits
    .align 1
    .global ve_pwr_mode_cls
    .thumb_func
ve_pwr_mode_cls:
    push {r1, r2, r3, ip, lr}
    bl pwr_mode_cls
    pop {r1, r2, r3, ip, pc}
    .section .text.ve_pwr_interp,"ax",%progbits
    .align 1
    .global ve_pwr_interp
    .thumb_func
ve_pwr_interp:
    push {r2, r3, ip, lr}
    sub sp, #4
    ldr ip, [sp, #20]
    str ip, [sp, #0]
    bl pwr_interp
    add sp, #4
    pop {r2, r3, ip, pc}
    .section .text.ve_cal_tbl_find,"ax",%progbits
    .align 1
    .global ve_cal_tbl_find
    .thumb_func
ve_cal_tbl_find:
    push {ip, lr}
    bl cal_tbl_find
    pop {ip, pc}
    .section .text.ve_cal_h_get,"ax",%progbits
    .align 1
    .global ve_cal_h_get
    .thumb_func
ve_cal_h_get:
    push {r3, ip, lr}
    bl cal_h_get
    pop {r3, ip, pc}
    .section .text.ve_cal_w_get,"ax",%progbits
    .align 1
    .global ve_cal_w_get
    .thumb_func
ve_cal_w_get:
    push {r3, ip, lr}
    sub sp, #4
    ldr ip, [sp, #16]
    str ip, [sp, #0]
    bl cal_w_get
    add sp, #4
    pop {r3, ip, pc}
    .section .text.ve_cal_w0_get,"ax",%progbits
    .align 1
    .global ve_cal_w0_get
    .thumb_func
ve_cal_w0_get:
    push {r2, r3, ip, lr}
    bl cal_w0_get
    pop {r2, r3, ip, pc}
    .section .text.ve_cal_h3_get,"ax",%progbits
    .align 1
    .global ve_cal_h3_get
    .thumb_func
ve_cal_h3_get:
    push {ip, lr}
    sub sp, #4
    ldr ip, [sp, #12]
    str ip, [sp, #0]
    bl cal_h3_get
    add sp, #4
    pop {ip, pc}
    .section .text.ve_cal_seg_find,"ax",%progbits
    .align 1
    .global ve_cal_seg_find
    .thumb_func
ve_cal_seg_find:
    push {r1, r2, ip, lr}
    bl cal_seg_find
    pop {r1, r2, ip, pc}
    .section .text.ve_bd_rec8_get,"ax",%progbits
    .align 1
    .global ve_bd_rec8_get
    .thumb_func
ve_bd_rec8_get:
    push {r1, ip, lr}
    bl bd_rec8_get
    pop {r1, ip, pc}
    .section .text.ve_cal_h_clr,"ax",%progbits
    .align 1
    .global ve_cal_h_clr
    .thumb_func
ve_cal_h_clr:
    push {r3, ip, lr}
    bl cal_h_clr
    pop {r3, ip, pc}
    .section .text.ve_ba_rtx_done,"ax",%progbits
    .align 1
    .global ve_ba_rtx_done
    .thumb_func
ve_ba_rtx_done:
    push {r1, r2, r3, lr}
    bl ba_rtx_done
    pop {r1, r2, r3, pc}
    .section .text.ve_irq_nop,"ax",%progbits
    .align 1
    .global ve_irq_nop
    .thumb_func
ve_irq_nop:
    push {r0, r1, r2, r3, ip, lr}
    bl irq_nop
    pop {r0, r1, r2, r3, ip, pc}
    .section .text.ve_cb_nop,"ax",%progbits
    .align 1
    .global ve_cb_nop
    .thumb_func
ve_cb_nop:
    push {r0, r1, r2, r3, ip, lr}
    bl cb_nop
    pop {r0, r1, r2, r3, ip, pc}
    .section .text.ve_timer_start2,"ax",%progbits
    .align 1
    .global ve_timer_start2
    .thumb_func
ve_timer_start2:
    push {r2, r3, ip, lr}
    bl timer_start2
    pop {r2, r3, ip, pc}
    .section .text.ve_thr2_wake,"ax",%progbits
    .align 1
    .global ve_thr2_wake
    .thumb_func
ve_thr2_wake:
    push {r3, ip, lr}
    bl thr2_wake
    pop {r3, ip, pc}
    .section .text.ve_tick_tmr_init,"ax",%progbits
    .align 1
    .global ve_tick_tmr_init
    .thumb_func
ve_tick_tmr_init:
    push {r1, r2, r3, ip, lr}
    bl tick_tmr_init
    pop {r1, r2, r3, ip, pc}
    .section .text.ve_cal_grp_clr,"ax",%progbits
    .align 1
    .global ve_cal_grp_clr
    .thumb_func
ve_cal_grp_clr:
    push {ip, lr}
    bl cal_grp_clr
    pop {ip, pc}
    .section .text.ve_rate_hist_push,"ax",%progbits
    .align 1
    .global ve_rate_hist_push
    .thumb_func
ve_rate_hist_push:
    push {ip, lr}
    bl rate_hist_push
    pop {ip, pc}
    .section .text.ve_rate_adapt,"ax",%progbits
    .align 1
    .global ve_rate_adapt
    .thumb_func
ve_rate_adapt:
    push {r2, r3, ip, lr}
    bl rate_adapt
    pop {r2, r3, ip, pc}
    .section .text.ve_minmaxavg,"ax",%progbits
    .align 1
    .global ve_minmaxavg
    .thumb_func
ve_minmaxavg:
    push {r1, ip, lr}
    bl minmaxavg
    pop {r1, ip, pc}
    .section .text.ve_tmr_tramp,"ax",%progbits
    .align 1
    .global ve_tmr_tramp
    .thumb_func
ve_tmr_tramp:
    push {ip, lr}
    bl tmr_tramp
    pop {ip, pc}
    .section .text.ve_tx_stat_acc,"ax",%progbits
    .align 1
    .global ve_tx_stat_acc
    .thumb_func
ve_tx_stat_acc:
    push {ip, lr}
    bl tx_stat_acc
    pop {ip, pc}
    .section .text.ve_irq_mac_mask,"ax",%progbits
    .align 1
    .global ve_irq_mac_mask
    .thumb_func
ve_irq_mac_mask:
    push {r2, r3, ip, lr}
    bl irq_mac_mask
    pop {r2, r3, ip, pc}
    .section .text.ve_irq_host_mask,"ax",%progbits
    .align 1
    .global ve_irq_host_mask
    .thumb_func
ve_irq_host_mask:
    push {r2, r3, ip, lr}
    bl irq_host_mask
    pop {r2, r3, ip, pc}
