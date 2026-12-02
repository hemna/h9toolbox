# Firmware installer

The H9 Toolbox installer writes verified firmware to a USB-C TD-H9 over WebHID. Use desktop Chrome or Edge and a charged radio. If you have an armed APRS schedule, disarm it before powering down so it stays off after restart. [Open the installer](https://h9toolbox.com/firmware-update/)

## Choose a build

Each preset selects features of the displayed firmware version. Full is preselected for a fresh visit to the RC11 installer.

| Preset | Quick Change | Experimental 33 cm controls | APRS modem updater |
| --- | --- | --- | --- |
| Full | On | On | On |
| Ham | On | Off | On |
| GMRS | On | Off | Off |
| Custom | Your choice | Your choice | Your choice |

Core Toolbox features remain included. The app loader, long channel names, Bluetooth packet support, persistent APRS messages, and channel editor are examples shown in the installer. Choosing Ham or GMRS sets a feature preset. Set the radio's own Ham, GMRS, or Normal operating mode on the radio. The experimental 33 cm controls expose a separate `900TX` setting that defaults to Off. [Compatibility and variants](../reference/Firmware-Compatibility.md) · [Radio controls](Radio-Controls.md)

The APRS modem updater option stages an on-radio update for the separate modem. Complete the optional keypad process after installing the main firmware if you want the full KISS path. [KISS and packet radio](KISS-and-Packet-Radio.md)

## Connect, review, and install

1. Turn off the radio and connect a data-capable USB-C cable directly to your computer.
2. Hold **PTT + 2** while turning on the radio. A blank LCD and green top LED indicate HID mode. Select **Connect radio**, then the **JieLi** device.
3. Choose your preset or edit the feature checkboxes, then load the **H9 Toolbox Firmware** package. For factory firmware, expand **Advanced · Install stock firmware** and fetch **Stock Type-C v1.0.38** or select the verified local stock `.fw`.
4. In **Install and verify**, leave the exact firmware backup box clear for the default path. Select it to save an exact rollback copy first. A full read can take 45 minutes or longer. [Backup and recovery](Backup-and-Recovery.md)
5. Review the flash plan and acknowledge the update. The installer verifies model data and checks the current flash before allowing the write. Keep USB and power connected through **verified**.
6. Let the installer request a restart. If the radio remains in update mode, follow the manual restart instructions and power it on normally. Open the matching App Manager from the restart step.

## Interpret the flash map

Each block represents 4 KiB. Select or focus a block to inspect its state and address.

| State | Meaning |
| --- | --- |
| To write | The plan includes this sector. |
| Writing | The installer is processing this sector. |
| Verified | The written data passed readback verification. |
| Left alone | The current sector already matches or is outside the write plan. |
| Protected | The sector is deliberately outside the installable regions. |
| Interrupted | A previous write to the sector may have stopped partway. |

RC11 uses a matching main firmware and far-flash payload. The updater verifies both firmware regions. A different preset may change the bytes and sectors written while the release label stays the same. The channel/settings image and the app resource slot have separate tools. [Flash map implementation](../../dist/firmware-update/flash-map.mjs) · [Storage and privacy](../reference/Storage-and-Privacy.md)

## After the restart

Check **Setup → About**, if installed, for the firmware marker. About v1.3 shows the options included in each RC11 and RC12 preset. If RC11 shows five **UNKNOWN** rows, update About in the matching App Manager catalog. Update APRS for RC11's transmit review. To use the ISS-TV shortcut, add Robot 36 and update FM Satellite Passes. [APRS](../apps/aprs.md) · [Robot 36](../apps/robot_36.md) · [FM Satellite Passes](../apps/sat_pass.md)

[Installer source](../../dist/firmware-update/index.html) · [Recover after an interrupted update](Backup-and-Recovery.md) · [Wiki home](../Home.md)
