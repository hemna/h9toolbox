/* Pinned stock 1.0.38. Feature logic lives in radio_rx_options.c; these
 * shims preserve the original Pi32 entry and branch ABI. */
    .section .text,"ax",@progbits

    .globl ml_rx_scan_counter
ml_rx_scan_counter:
    /* The stock timer verified that the counter at r5+70 is active. */
    r1 = h[r5+70] (u)
    r1 += 1
    r1 = r1.l (u)
    r0 = RADIO_RX_OPTIONS_STATE
    r0 = b[r0+0] (u)
    r0 &= RADIO_RX_SCAN_MASK
    if (r0 == 1) goto scan_normal
    if (r0 == 2) goto scan_fast
    if (r1 >= 12) goto scan_reset
    goto scan_done
scan_normal:
    if (r1 >= 10) goto scan_reset
    goto scan_done
scan_fast:
    if (r1 < 8) goto scan_done
scan_reset:
    r1 = 0
scan_done:
    h[r5+70] = r1
    r0 = 0x01e8971e
    goto r0

    .globl ml_rx_register_write
ml_rx_register_write:
    /* Replay the prologue replaced at app+0x5060a. r4 temporarily retains
     * the register number while the standard C ABI returns a new value. */
    [--sp] = {rets, r6-r4}
    .ifdef ML_KISS_REPLY
    if (r0 == 0x30) goto register_adjust
    if (r0 == 0x47) goto register_adjust
    .endif
    if (r0 == 0x43) goto register_adjust
    if (r0 != 0x4e) goto register_rejoin
register_adjust:
    r4 = r0
    call h9_rx_register
    r1 = r0
    r0 = r4
register_rejoin:
    r4 = r1
    r3 = 0x01e5070e
    goto r3

    .globl ml_rx_close
ml_rx_close:
    /* Stock requires two consecutive closed samples. Only the explicit
     * Instant setting may accept the first sample outside APRS receive. */
    if (r1 >= 2) goto close_now
    [--sp] = rets
    sp += -12
    [sp+0] = r1
    [sp+4] = r2
    [sp+8] = r3
    call h9_rx_close_immediately
    if (r0 == 0) goto close_wait
    r0 = 0x01e7b49a
    goto close_rejoin
close_wait:
    r0 = 0x01e7b796
close_rejoin:
    r1 = [sp+0]
    r2 = [sp+4]
    r3 = [sp+8]
    sp += 12
    {rets} = [sp++]
    goto r0
close_now:
    r0 = 0x01e7b49a
    goto r0

    .globl h9_rx_vm_read
h9_rx_vm_read:
    [--sp] = {rets, r14-r4}
    r4 = 0x01e6285e
    call r4
    {pc, r14-r4} = [sp++]

    .globl h9_rx_write
h9_rx_write:
    /* Replay an adjusted register without overwriting the stock-value cache.
     * The stock continuation saves its usual scratch registers and handles SPI. */
    [--sp] = {rets, r6-r4}
    goto register_rejoin

/* Called by stock after distinguishing short and long presses. The native
 * release handlers are separate, including the immediate PTT2 / OD PTT path. */
    .globl ml_pf_short
ml_pf_short:
    if (r0 == 9) goto pf_scan
    [--sp] = {rets, r5, r4}
    r2 = r0
    r3 = 0x01e7e31c
    goto r3

    .globl ml_pf_long
ml_pf_long:
    if (r0 == 9) goto pf_scan
    [--sp] = {rets, r4}
    r4 = r0
    r3 = 0x01e7e3fa
    goto r3

pf_scan:
    goto h9_pf_start_scan

    .ifdef ML_KISS_REPLY
    .globl ml_reply_sleep
ml_reply_sleep:
    /* Stock reached the sleep edge of its duty cycle. If a packet reply is
     * due, restart the idle counter before stock toggles the RF route. */
    [--sp] = {rets, r2-r0}
    call h9_reply_listening
    if (r0 != 0) goto reply_awake
    {rets, r2-r0} = [sp++]
    r1 = b[r4+73] (u)
    r3 = 0x01e7bbd0
    goto r3
reply_awake:
    {rets, r2-r0} = [sp++]
    r3 = 0x01e7bc10
    goto r3
    .endif
