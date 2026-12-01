# App Manager

App Manager installs apps into the modules slot on the TD-H9's resource chip. Use a compatible H9 Toolbox firmware release and open the App Manager linked from its installer. The main firmware and its app catalog have separate release contents. [Open App Manager](https://h9toolbox.com/apps/) · [App library](../Apps.md)

## Connect and choose apps

1. Power the radio on normally. For Bluetooth, enable Bluetooth programming, select **Connect Bluetooth**, and choose your TD-H9. For the experimental USB-C path, connect a data cable, select **Connect USB-C**, and choose the normal serial port.
2. Wait for App Manager to read the installed bundle. **Read from radio** rereads it. Confirm that the available catalog matches the firmware you installed.
3. Open **Info** on an app to see its release, description, controls, and any preview screens. Choose **Add** or **Update** for the apps you want. Add their required data through the same catalog entry. For satellite passes, refresh the orbital data from the app info panel when available.
4. Review pending updates and the memory meters. Choose **Discard changes** to return to the last loaded bundle before writing.
5. Select **Write to radio**. Wait for **Upload verified** before disconnecting or turning off the radio. On the unified menu press **Menu** from the channel screen, then open the appropriate app group.

| Meter | What it measures |
| --- | --- |
| App storage | Up to 124 KiB for the whole bundle, including code and supporting data |
| RAM slot | Up to 8 KiB for the app currently running. The largest selected module must fit. |
| Menu entries | App entries visible on the radio. Supporting data can consume flash without adding a row. |

Some older firmware uses a loadable App Manager menu. If **Update menu** is offered, it stages an update you can review before writing. Unified menu builds include native menus in the firmware. The on-radio channel and recovery functions still have an entry when no valid app bundle is installed. [Unified menu notes](../../firmware-research/module-loader/menu-replacement/README.md)

## Update or recover an app bundle

Use **Update** on the installed app and then **Write to radio**. The update reuses stable bundle layout where possible, writes changed sectors, and verifies the completed bundle. You can update one app while keeping your other selections. To undo an update before sending it, choose **Discard changes**.

If an update is interrupted, reconnect and retry with the staged apps in the same tab. If the page was reloaded and the radio contains an unfinished or checksum-invalid upload, load a saved bundle or reselect the intended apps before writing. Keep **Remove all apps from the radio** for when you mean to clear the modules slot.

### Advanced files

| Action | Use |
| --- | --- |
| Add from file… | Add a compatible `.h9mod` or replace an existing module with the same name |
| Load whole bundle… | Stage an entire bundle, including its menu module |
| Save bundle (.bin) | Download the staged install list as a reusable bundle |

Check dependencies and firmware compatibility when using local modules. The boot logo has its own panel and storage area. [Boot logo](Boot-Logo.md)

## Connection errors

**H9 Toolbox app service unavailable** means the app-write service could not identify itself. Stock firmware will not provide that service. If Toolbox is already installed, power-cycle the radio and reconnect in normal operation. The same message can appear when the service is unavailable for another reason. The Programmer can still use the stock clone interface on supported radios.

If USB-C cannot open the service, exit USB KISS and close any serial-capable packet client. Try Bluetooth programming mode if the firmware and catalog support it. [Troubleshooting](Troubleshooting.md)

[App Manager source](../../dist/apps/) · [Wiki home](../Home.md)
