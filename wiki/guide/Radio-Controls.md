# Radio controls

On the unified menu builds, power on normally and press **Menu** from the channel screen. **Up** and **Down** move the selection. Hold either key to scroll faster, or use a listed keypad shortcut. **Menu** opens a row or saves an edit. **Back** returns, cancels an edit, or exits to the channel screen. Hold **\*** on the channel screen for the radio keypad lock, or hold **#** to start a normal scan. [Unified menu](../../firmware-research/module-loader/menu-replacement/README.md)

## Find a setting

| Menu path or shortcut | Use |
| --- | --- |
| **Radio Settings** | Radio-wide operating, display, button, Bluetooth, and scan settings |
| **Channel Settings** | Select and edit a numbered memory. Type a number to jump to the slot. |
| **APRS → APRS Beacon → Beacon Type** | Choose Off, Timed, PTT, or Smart |
| **APRS → APRS Settings → APRS Mute** | Mute received packet audio at the speaker |
| **APRS → Messages** | Open New Message, Inbox, Sent, or Drafts |
| **Radio Tools → USB KISS** | Enable packet traffic on the wired serial port |
| **Setup → About** | Read the version marker when About has been installed |
| Hold **7** from the radio screen | Open [Factory Spectrum](../apps/factory_spectrum.md) |

Some changes take effect when you exit the menu, including changes that reload the RF configuration. Recheck Bluetooth after changing settings if you have an active session.

## Edit a memory

Open **Channel Settings**, select a slot from 1–199, and press **Menu**. Enter frequency in MHz using three whole digits and up to five fractional digits. For example, `14652` saves 146.520 MHz and `14652000` saves 146.52000 MHz. Choose tones, power, and other settings with the arrows. Save with **Menu** and cancel with **Back**.

Each slot holds an eight-character short name and can also have a 32-character long name. A long name appears in supported name-and-number views and scrolls when it exceeds the visible width. If you move channels between radios, use a CSV, config JSON, or lossless JSON archive for long names. [Channel programmer](Channel-Programmer.md)

## Quick Change

With Quick Change included, hold **Back** from an unlocked channel screen. Use the digit on a tile or navigate with arrows and **Menu**. **Back** or **#** closes the grid. **PTT** exits to the radio. **0** opens Radio Settings.

| Key | Control |
| --- | --- |
| 1 | Cycle transmit power. |
| 2 | Choose squelch 0–9. |
| 3 | Set a tone. Use **#** to choose TX, RX, or both. |
| 4 | Set scan resume to Time, Carrier, or Stop. |
| 5 | Latch Monitor on a memory, or enter a TX frequency in VFO mode. |
| 6 | Toggle VOX. |
| 7 | Toggle Dual Watch. |
| 8 | Toggle 12.5 or 25 kHz bandwidth. |
| 9 | Cycle the live backlight level. |

For an entered VFO TX split, use eight digits. Enter the RX frequency to restore simplex. Quick Change persists per-channel RF options for the selected memory or VFO and saves some settings, including dual watch, radio-wide. The Monitor latch is temporary. With squelch open, RF changes requiring a reload are deferred or unavailable. The Squelch, Monitor and Bright controls remain available.

## Scan and receive settings

On firmware v0.1.10-rc.14, open **Menu → Radio Settings → Display & buttons**. Choose **PF1 short press**, **PF1 long press**, **PF2 short press**, or **PF2 long press**, select **Start Scan**, and press **Menu** to save. Return to the unlocked channel screen and use the assigned gesture. It runs the normal channel or VFO scan with your existing scan settings. The web Programmer offers the same four assignments under **Radio settings → Display & buttons**.

For a long-press shortcut, set the same button’s short press to **None** or another non-PTT action. **PTT2** and **OD PTT** take the button as soon as you press it.

Under **Radio Settings → VFO & scan**, **Scan Speed** offers Slow (stock), Normal, and Fast. In **Radio Settings → Radio**, **SQ Tail** shortens how long the speaker remains open, with stock tail timing retained for the configured APRS receive channel. **RX Filter** offers Stock, Wide, and Wide+ to change receive filtering. These selections persist across power cycles.

Experimental 33 cm builds show **900TX** in **Radio Settings → Radio** after **500TX**. In Ham or unlocked mode it enables 902–928 MHz handling. It defaults to Off. Use a dummy load to verify output power, synthesizer lock and spurious emissions before on-air use. [Firmware compatibility](../reference/Firmware-Compatibility.md)

[APRS](../apps/aprs.md) · [App library](../Apps.md) · [Wiki home](../Home.md)
