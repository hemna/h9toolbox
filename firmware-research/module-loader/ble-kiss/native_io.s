    .section .text,"ax",@progbits
    .globl h9_ble_pin_entry
h9_ble_pin_entry:
    goto h9_ble_allow_pin
    .globl h9_ble_menu_entry
h9_ble_menu_entry:
    goto h9_ble_menu_poll
    .globl h9_usb_kiss_menu_entry
h9_usb_kiss_menu_entry:
    goto h9_usb_kiss_mode

    /* Match the stock Pi32 ABI even at calls into native mode transitions. */
    .macro h9_call name, target
    .globl \name
\name:
    [--sp] = {rets, r14-r4}
    r4 = \target
    call r4
    {pc, r14-r4} = [sp++]
    .endm

    h9_call h9_ble_alloc, 0x01e31068
    h9_call h9_ble_free, 0x01e31066
    h9_call h9_ble_vm_read, 0x01e6285e
    h9_call h9_ble_vm_write, 0x01e62b56
    h9_call h9_ble_set_state, 0x01e4e2c6
    h9_call h9_ble_advertise, 0x01e4e3d8
    h9_call h9_ble_disconnect, 0x01e5e140
    h9_call h9_ble_cccd, 0x01e17c28
    h9_call h9_ble_send, 0x01e5d2e0
    h9_call h9_ble_set_link_parameters, 0x01e5de2e
    h9_call h9_ble_decode_ax25, 0x01e5daf6
    h9_call h9_ble_write_modem, 0x01e5b4aa
    h9_call h9_ble_ptt_press, 0x01e5b144
    h9_call h9_ble_ptt_release, 0x01e5cdec
    h9_call h9_ble_rf_read, 0x01e505fe
    h9_call h9_ble_rf_setup, 0x01e58e3e
    h9_call h9_ble_rf_receive, 0x01e595b6
    h9_call h9_ble_partition_read, 0x01e52cb2
    h9_call h9_ble_partition_write, 0x01e50128
    h9_call h9_ble_redraw, 0x01e53306
    h9_call h9_ble_delay, 0x02000a00
