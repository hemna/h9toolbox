/* Entered by the stock battery painter after it selects the layout's own
 * rectangle. The stock stack frame still supplies x/y. r4-r7 retain the
 * stock style and bounds for the fallback path. */
    .section .text,"ax",@progbits
    .globl ml_battery_status
ml_battery_status:
    r8 = 0x29900
    r8 = b[r8+0] (u)
    if (r8 != 2) goto battery_stock_icon
    r0 = h[sp+4] (u)
    r1 = h[sp+6] (u)
    r2 = r6
    r3 = r7
    r8 = BATTERY_FAR_DRAW
    call r8
    if (r0 == 0) goto battery_stock_icon
    r8 = 0x01e51586
    goto r8
battery_stock_icon:
    r0 = h[sp+4] (u)
    r0 += -1
    r2 = -2048
    r8 = 0x01e5149a
    goto r8
