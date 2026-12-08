# Firmware compatibility

## Hardware

H9 Toolbox Firmware is built around the USB-C TIDRADIO TD-H9 and its Type-C v1.0.38 factory image. The browser installer verifies package and TD-H9 model data. The Type-C target and separate legacy loader should be checked before using any of the device-specific firmware files.

| Connection | Radio state | Uses |
| --- | --- | --- |
| Bluetooth programming | Normal power-on with programming mode enabled | Channel/settings clone on compatible stock and Toolbox, App Manager with the Toolbox resource service |
| USB serial | Normal power-on with USB-C | Channel backup, writes on firmware with the verified USB write capability, experimental App Manager, optional USB KISS |
| USB HID | **PTT + 2** at power-on | Browser firmware install and main firmware recovery |
| BR23 USB loader | **8** at power-on with USB connected | Desktop flashing and fallback recovery |
| APRS modem update | **PTT + 7** at power-on | Separate modem workflow, including the staged optional updater |

Web connections rely on the browser's supported Web Bluetooth, Web Serial, or WebHID API. Use desktop Chrome or Edge for H9 Toolbox's web tools. [TD-H9 handbook](../../firmware-research/TD-H9-HANDBOOK.md) · [Start here](../guide/Start-Here.md)

## Read the release and catalog

RC11 stands for **v0.1.10-rc.11**. The installer, primary firmware, far-flash payload, App Manager catalog, and individual app versions each serve a different purpose.

- Read the installer version before loading. It determines the main package and matching far payload. Customizing options retains that release version.
- Open the App Manager linked at the end of the install. Read the installed apps and check the offered catalog. An app catalog can gain releases within the same main firmware version.
- Check **Setup → About** to confirm the firmware marker. About v1.3 shows the feature flags on RC11 and RC12. Use About v1.4 for RC14 and v1.5 for RC15. [About guide](../apps/about.md)
- The public installer and App Manager follow the [firmware version on main](https://github.com/melidosian/h9toolbox/blob/main/firmware-research/module-loader/VERSION). The original RC11 public catalog has nine entries. This wiki describes the expanded 27-entry catalog in the later RC11 source. An app may be absent if your deployment serves the earlier catalog. [Public build configuration](https://github.com/melidosian/h9toolbox/blob/main/scripts/build-site.sh) · [Expanded catalog](../../firmware-research/module-loader/releases/0.1.10-rc.11/apps/catalog.json)

## RC11 feature combinations

The RC11 manifest includes eight main/far payload pairs spanning Quick Change, experimental 33 cm controls, and the optional APRS modem updater. Full enables all three, Ham enables Quick Change and the modem updater, and GMRS enables Quick Change. Custom allows each feature to be selected individually. The operating mode lives separately on the radio. A hardware or operating-mode restriction still applies regardless of preset.

The experimental **900TX** option handles 902–928 MHz in Ham or unlocked mode when the corresponding feature is present and enabled. It starts Off. The package's offline verification does not characterize RF output on each radio. Check the [33 cm notes](../../firmware-research/module-loader/menu-replacement/README.md#experimental-33-cm-transmit) for bench validation and limitations.

## Stock references and older builds

**Stock Type-C v1.0.38** is the factory firmware offered for restoring the main CPU. Stock reference images for 1.0.23, 1.0.24, 1.0.27, 1.0.28, 1.0.29, 1.0.32, 1.0.33, and 1.0.38 can accelerate an optional exact backup when sectors match. The reference release list serves backup reconstruction. [Backup and recovery](../guide/Backup-and-Recovery.md) · [Stock catalog](../../dist/firmware-update/stock-catalog.mjs)

Earlier Toolbox releases may have a different menu shortcut, preset list, or app catalog. On v0.1.5 hold **Back** for the App Menu. Builds with Quick Change use hold **Back** for that control; unified builds open the menu with **Menu**. Keep the package, payload, and app catalog together during upgrades. [Release history](../../CHANGELOG.md) · [RC11 build manifest](../../firmware-research/module-loader/releases/0.1.10-rc.11/builds.json)

[App library](../Apps.md) · [Firmware installer](../guide/Firmware-Installer.md) · [Wiki home](../Home.md)
