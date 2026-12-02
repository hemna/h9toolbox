# About

About displays the version reported by the H9 Toolbox Firmware on the radio. It also has rows for **Quick Change**, **Channel Edit**, **Faster Scroll**, **33 cm Tools**, and **Modem Updater**. The app uses version-specific checks for these rows. Installing or updating **About** in App Manager changes the app itself. [App source](../../firmware-research/module-loader/modules/about/about.c)

## Find the firmware version

1. In [App Manager](../guide/App-Manager.md), select or update **About** and write the bundle to the radio.
2. From the channel screen, press **Menu** and choose **Setup → About**.
3. Read the first row, **FIRMWARE**. For example, `V0.1.10-RC11` corresponds to installer version `0.1.10-rc.11`.
4. Press **Menu** or **Back** to close.

The firmware version on this screen is separate from the About app version shown in the catalog. The app can show the same firmware version across different feature selections. [RC11 catalog](../../firmware-research/module-loader/releases/0.1.10-rc.11/apps/catalog.json) · [Firmware installer guide](../guide/Firmware-Installer.md)

## Read the feature rows

| Value | Meaning |
| --- | --- |
| **INCLUDED** | This app recognizes a build where that feature is included. |
| **EXCLUDED** | This app recognizes a build where that feature is excluded. |
| **UNKNOWN** | The app cannot determine that option for the current firmware. |

If RC11 shows **UNKNOWN** on all five option rows, update **About** from v1.2 to v1.3 in App Manager and choose **Write to radio**. This app update works on the installed RC11 firmware. About v1.3 recognizes all eight RC11 and RC12 feature combinations. Full shows **INCLUDED** on all five rows. The **Modem Updater** row describes the updater supplied with the main firmware. [Feature detection](../../firmware-research/module-loader/modules/about/about.c)

For troubleshooting, copy the exact **FIRMWARE** value including **RC** and its number. If the **FIRMWARE** row itself shows **UNKNOWN**, the module loader did not supply a usable version marker to the app. [Module API](../../firmware-research/module-loader/modules/common/h9mod.h)

[App library](../Apps.md)
