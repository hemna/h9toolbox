# Troubleshooting

Start with the operation that failed and keep the exact error text. The USB firmware installer, Bluetooth programming, USB serial programming, and KISS use different interfaces on the same radio.

| What failed | First check |
| --- | --- |
| Firmware installer cannot connect | Use desktop Chrome or Edge, a data-capable cable, and **PTT + 2** at power-on. Look for **JieLi**. |
| App Manager or Boot Logo cannot connect | Power on normally and enable Bluetooth programming. For a supported USB serial connection, use App Manager, which also has a Boot Logo panel. Both tools require the Toolbox resource service. |
| Channel Programmer cannot read or write | Start on the normal channel screen. Connect over Bluetooth programming or the radio's USB serial port. Check the write capability if using USB. |
| Packet client cannot connect or send | Choose BLE KISS or turn on **Radio Tools → USB KISS** for a serial KISS client. Check APRS routing and the modem setup. |

[Choose a tool and radio mode](Start-Here.md) · [KISS and packet radio](KISS-and-Packet-Radio.md)

## Firmware installer and recovery

1. **JieLi is missing.** Turn the radio off and plug it directly into the computer. Hold **PTT + 2** during power-on. A blank screen and green top light are expected in this mode. In the installer, choose **Connect radio** and select **JieLi**. If it is absent, try another data cable or port and close other updater tabs.
2. **An exact backup is slow.** Matching reference sectors speed up recovery of the firmware bytes. A backup with unmatched sectors can take 45 minutes or longer. Type-C v1.0.38 is among the known stock references, and the installer still checks the individual radio. You can leave the optional exact backup checkbox clear for a standard Toolbox install. The updater offers factory stock recovery as a separate option.
3. **Radio timed out on command 0xc4.** The browser waited five seconds for the HID reply to a flash CRC read. The installer uses that read for sector checks and for rebuilding exact backups. The message locates the failure at the read step and leaves the cause undetermined. It provides no firmware identification or evidence that battery saver put the radio to sleep. Record the current phase and address or progress shown. Re-enter update mode with a direct cable and retry. If the failure occurred during an optional pre-install backup, you can proceed with the default install path after reconnecting and reviewing the plan.
4. **An install stopped, or the radio no longer boots to channels.** Keep the original updater tab and files. With the installer idle, reconnect in **PTT + 2** mode and use the recovery guide to retry the same build, restore its matching backup, or install stock Type-C v1.0.38. After verification, follow the restart instructions and check the channel screen. If the computer still cannot see JieLi, the recovery guide covers the separate ROM loader and its desktop tools.

[Firmware installer](Firmware-Installer.md) · [Backup and recovery](Backup-and-Recovery.md) · [HID timeout and CRC implementation](../../dist/firmware-update/firmware.mjs)

## App Manager and Boot Logo

- **H9 Toolbox app service unavailable** or **No resource service at status slot**. App Manager expected a Toolbox status signature and did not receive it. A reply starting with `ff ff ff ff` does not identify the running firmware. Stock lacks this service. On a radio known to run Toolbox, power-cycle it, start on the normal channel screen, and reconnect using the App Manager linked from its installer. For USB-C, turn off USB KISS and close any packet client using the port. Try Bluetooth programming if USB serial still fails. Install Toolbox if you have confirmed the radio runs stock and want to add Toolbox apps.
- **Resource flash is still starting.** Wait until the radio finishes booting. Power-cycle and reconnect if the service stays unready.
- **An app is missing or its old controls still show.** Check the matching catalog in App Manager. Choose **Add** or **Update**, then **Write to radio**, and wait for verification. Look in the app's menu group. If a write stopped, reconnect and retry the staged bundle in the same tab.
- **About shows UNKNOWN.** Read the **FIRMWARE** row separately. The About v1.2 app can display the RC11 firmware marker while showing **UNKNOWN** for its build-option rows. The option checks cover particular releases. Refer to your installer selection to confirm which options you chose.

[App Manager](App-Manager.md) · [Boot Logo](Boot-Logo.md) · [About](../apps/about.md) · [Resource status checks](../../dist/boot-logo/resource.mjs)

## Channel Programmer and Bluetooth

- **The radio is missing from the browser device list.** Enable the radio's Bluetooth programming mode and open the picker in desktop Chrome or Edge with Bluetooth enabled on the computer. Close any second programming session. When idle, switch the radio's Bluetooth off and on or power-cycle, then reconnect. If available, try USB serial from the normal channel screen.
- **USB can back up the radio but Write is unavailable.** Some firmware exposes read-only access over USB serial. Keep your working edits open or export them, then connect to the same radio over Bluetooth to write. Turn off USB KISS first if trying USB programming again.
- **A shared link or imported file has loaded, but the radio looks unchanged.** Open the working channel list and confirm the intended slots. Changes reach the radio after a compatible connection and a confirmed write. Keep an original `.img` when you want to restore channels and settings later.

[Channel programmer](Channel-Programmer.md) · [Channel files and sharing](Channel-Files-and-Sharing.md) · [Storage and privacy](../reference/Storage-and-Privacy.md)

## On-radio controls and reception

| Symptom | What to check |
| --- | --- |
| Quick Change or Spectrum opens a different screen | Start from the normal, unlocked channel screen. Hold **Back** for Quick Change on a build that includes it. Hold **7** for the factory Spectrum on the supported builds. |
| Dual Watch disagrees with the menu | Read the firmware version and repeat the toggle from the radio settings or Quick Change. Record the menu value and whether traffic was still heard on each side. Include which side was selected and whether the change persisted after a restart. |
| APRS hears nothing or misses weak packets | Check the local packet frequency and **APRS RX channel**. Try the foreground **Stations** screen, which wakes the receiver when needed and opens the receive audio path while keeping the speaker quiet. Background reception can miss a packet that arrives while battery saver has the receiver powered down. |
| APRS sends from an unexpected frequency | Check **APRS TX channel** and the A/B VFO or memory assignments. Read the channel name and frequency in **Review Send**. If the route changes, review it again before sending. |
| Robot 36 reports **ADC BUSY**, **AUDIO PIN UNAVAILABLE**, or a failed tone test | Turn Bluetooth extended mode off, return to a normal FM channel, and rerun **1 Test Audio**. Try the other input. Direct Audio Input intentionally mutes the speaker during the test. With Speaker to Mic, check volume and record whether you hear the tone. Persistent failures on both inputs are useful hardware evidence. |
| A received image or APRS message did not persist | Check the app's status, firmware support for storage, and available slots. For Robot 36, look for the image in **2 Images** or DKXCEPIC. The app can show a capture before confirming it was saved. |

[Radio controls](Radio-Controls.md) · [APRS](../apps/aprs.md) · [Robot 36 audio guide](../apps/robot_36.md) · [DKXCEPIC](../apps/picture_viewer.md)

## Report a repeatable problem

Include the page URL, radio model, exact firmware version including any RC number, connection method, browser and OS, and the steps that reproduce the failure. Add the full error and the phase of the operation. For a missed RF packet or failed audio test, include the selected mode and input, the relevant radio settings, and what appeared on-screen. Share a redacted screenshot or activity log and keep full radio backups private.

[H9 Toolbox issues](https://github.com/melidosian/h9toolbox/issues) · [Wiki home](../Home.md)
