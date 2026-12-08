# Start here

H9 Toolbox targets the USB-C TIDRADIO TD-H9. Before flashing, confirm your radio model and connector and read the [firmware compatibility notes](../reference/Firmware-Compatibility.md). Use desktop Chrome or Edge in a normal HTTPS tab for direct radio access. Pick a data-capable USB-C cable and charge the radio first.

## Choose what you need

| Task | Radio state | Browser tool |
| --- | --- | --- |
| Install or restore main firmware | Hold **PTT + 2** during power-on. The screen is blank and the top LED is green. | [Firmware installer](https://h9toolbox.com/firmware-update/) |
| Add or update Toolbox apps | Power on normally with compatible Toolbox firmware. Enable Bluetooth programming, or connect its USB serial port. | [App Manager](https://h9toolbox.com/apps/) |
| Read, edit, and save channels or settings | Power on normally. Connect over Bluetooth programming or supported USB serial. | [Channel programmer](https://h9toolbox.com/programmer/) |
| Change the startup image | Power on normally and use a compatible resource-service connection. | [Boot logo](https://h9toolbox.com/boot-logo/) |

You can also open a previously saved programmer image on a computer and edit it offline. A shared-channel link can show a preview before you connect a radio. [Channel programmer](Channel-Programmer.md) · [Channel files and sharing](Channel-Files-and-Sharing.md)

## First install

1. Save an original `.img` in the Programmer if you want a copy of your channels and settings. Save a lossless JSON archive too if your image already has Toolbox long names.
2. Open the [Firmware installer guide](Firmware-Installer.md). Full is the default on RC11. Review the build options and flash map.
3. Decide whether you need an exact firmware rollback file. Leave the optional backup box clear for a normal install with stock recovery available. Select it to save your current firmware, allowing time for a full read if needed. [Backup and recovery](Backup-and-Recovery.md)
4. After install and verification, turn on the radio normally. Use the [App Manager](App-Manager.md) linked from the installer to add or update the apps you want.
5. Press **Menu** on the channel screen, open the appropriate group, and check that the installed app opens. See the [app library](../Apps.md) for each app's controls.

If a picker shows no radio, check that the radio is in the mode for that particular tool and that the cable transfers data. [Troubleshooting](Troubleshooting.md)

[Wiki home](../Home.md)
