# Channel programmer

The Programmer edits TD-H9 channels and mapped radio settings in a working image. You can read a radio or open a saved image, review the edits, then write changed blocks. The web tool runs in desktop Chrome or Edge over HTTPS and requires no account. [Open the Programmer](https://h9toolbox.com/programmer/)

## Connect and save the original

1. On the radio, enter Bluetooth programming mode. Click **Connect Bluetooth** and pick the TD-H9. For USB-C, start the radio normally, connect a data cable, click **Connect USB-C**, and select its serial port. Turn off **USB KISS** if enabled.
2. The Programmer reads the mode, channel/settings image, and supported long names when it connects. Go to **Read & back up** and choose **Save original .img**. A lossless JSON archive can also preserve long-name metadata.
3. Work offline with **Open .img or JSON**. A lossless JSON archive can open on its own. Config JSON needs a destination image. If you connect with edits open, review the option to keep the working image or use the newly read radio image.

Bluetooth programming can work on stock and Toolbox. USB-C writing requires firmware that advertises verified sector-aware USB writes. If the page reports a backup-only USB connection, use Bluetooth to write. **Bluetooth options** can select a UART profile, an additional UUID, or a 36/37-byte read reply setting. Start with automatic detection. [Programmer interface](../../dist/programmer/index.html) · [Compatibility](../reference/Firmware-Compatibility.md)

## Edit the working image

In **Channels**, search by name or frequency. Turn on **Show empty** to view vacant slots. Use **Create channel** with a number from 1–199 or leave the number blank for the next free slot. Choose **Edit** on an existing row. Apply the row before going to a different channel. **Remove** asks before clearing a slot.

| Channel section | Fields |
| --- | --- |
| Identity | Slot, eight-character short name, and optional long name on compatible Toolbox firmware |
| RF | RX and TX frequency in MHz, offset direction, FM/AM and wide/narrow mode, transmit power |
| Squelch tones | Separate TX and RX CTCSS or DCS, with DCS polarity |
| Channel behavior | Enabled, scan inclusion, busy lockout, hopping RX, PTT ID, and scramble code |

RX changes can update TX automatically for simplex and common repeater pairs. For example, the US suggestions include a −600 kHz shift for 146.61–146.97 MHz outputs and +600 kHz for 147.00–147.39 MHz. The 70 cm direction depends on the local repeater. Review both frequencies and tone directions against its listing. A manually entered TX stays fixed until you choose **Use suggested TX** or edit it. [Channel plan logic](../../dist/channel-plan.mjs) · [ARRL band plan](https://www.arrl.org/band-plan)

For bulk changes, use [channel CSV, share links, or the GMRS preset](Channel-Files-and-Sharing.md). All edits and imports stage to the working image.

## Edit radio-wide settings

Open **Radio settings**, expand a group, and inspect the current values. The mapped categories cover general radio behavior, VFO and scan, display and buttons, Bluetooth, SMS and Morse, DTMF controls, GNSS, and APRS. Choose **Apply settings to image**. Badge and status changes confirm which settings were staged. Fixed GNSS coordinates, stored DTMF codes, FM broadcast presets, and undocumented bytes remain in the image without editable fields. Review any APRS beacon or relay changes because they can initiate transmissions. [Settings mapping](../../dist/settings.mjs)

## Write and verify

1. Connect the destination radio, preserving the working image. Use a baseline read from that radio in the same operating mode.
2. Open **Write changes**. Review the changed-block and long-name counts, verify the edited channels and settings, and select the review checkbox.
3. Select **Write changed blocks**. The Programmer checks the mode identity and compares the intended blocks and long names to the baseline before sending writes. It waits for acknowledgments and reads the changed data back.
4. If verification fails, keep the Activity log, reread the radio, and compare the new baseline before retrying the remaining edits. Check the final frequencies and mode on the radio.

To restore channels and settings from an older `.img`, select **Open .img or JSON** and choose the backup from that same radio. The Programmer reads the current radio for comparison when it is connected. You can also open the file first and connect afterward. Save a copy of the current radio with **Save original .img**, then review and write the proposed changes. The restore covers the Programmer’s writable regions. The review screen shows whether the radio’s data outside those regions differs from the file. Stock firmware uses Bluetooth for writes. [Programmer source](../../dist/app.js) · [Backups and recovery](Backup-and-Recovery.md)

[File formats](Channel-Files-and-Sharing.md) · [Troubleshooting](Troubleshooting.md) · [Wiki home](../Home.md)
