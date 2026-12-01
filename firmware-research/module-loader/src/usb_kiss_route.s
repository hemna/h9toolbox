    .section .text,"ax",@progbits

    /* Stock task app+0x78BAA calls the clone wrapper with (buf, len, kind).
     * Kind 1 was read by the BR23 USB CDC driver. Kind 2 came from the UART.
     * Keep the read loop and its transport selection intact. The KISS
     * callback may consume a zero-length CDC poll to send queued output. */
    .globl h9_usb_kiss_route
h9_usb_kiss_route:
    if (r2 != 1) goto usb_clone_route
    [--sp] = {rets, r5, r4}
    r4 = r0
    r5 = r1
    call h9_usb_kiss_ingress
    if (r0 != 0) goto usb_kiss_consumed
    r0 = r4
    r1 = r5
    r2 = 1
    {rets, r5, r4} = [sp++]
usb_clone_route:
    r3 = 0x01e78b6a
    goto r3
usb_kiss_consumed:
    {pc, r5, r4} = [sp++]

    /* Stock CDC write (usb_id, buf, len) returns the prefix accepted. The
     * caller keeps the suffix on a short write and sends from USB task
     * context with IRQs enabled. The stock call takes the CDC mutex. */
    .globl h9_usb_kiss_write
h9_usb_kiss_write:
    [--sp] = {rets, r14-r4}
    r2 = r1
    r1 = r0
    r0 = 0
    r3 = 0x01e5ee0c
    call r3
    {pc, r14-r4} = [sp++]

    /* A readiness snapshot mirrors the write gate and requires CDC to be
     * the active clone transport. CDC's bits can stay set after a tty close,
     * so this does not prove that the user still has the serial port open. */
    .globl h9_usb_kiss_available
h9_usb_kiss_available:
    r0 = 0
    r1 = 0xb864
    r1 = b[r1+0] (u)
    if (r1 != 1) goto usb_kiss_ready_return
    r1 = 0x11c40
    r1 = [r1+0]
    if (r1 == 0) goto usb_kiss_ready_return
    r1 = 0x1dda8
    r1 = b[r1+0] (u)
    r1 &= 0x12
    if (r1 != 0x12) goto usb_kiss_ready_return
    r0 = 1
usb_kiss_ready_return:
    rts
