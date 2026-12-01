# Doom on the TD-H9

This experimental port plays Freedoom's first level, E1M1, on the TD-H9, with sound effects and optional chiptune music. It has its own web installer and temporarily replaces the main radio firmware. Restore H9 Toolbox Firmware or stock firmware when you want to transmit or receive again. The release page reports testing on one TD-H9 from macOS. [Doom installer](https://h9toolbox.com/doom/) · [Released r36 files](../../dist/doom/files/doom-manifest.json)

## Install the firmware over USB-C

1. Use desktop Chrome or Edge and a data-capable USB-C cable. Open the [Doom installer](https://h9toolbox.com/doom/) and choose **Load Doom**. The page checks the hosted files against their published hashes.
2. Power the radio off, connect USB-C, and hold **PTT + 2** during power-on. In vendor HID update mode the screen stays blank and the top LED lights green.
3. Click **Connect radio** and choose the JieLi HID device.
4. Click **Back up radio** and keep the downloaded `.h9hid` for recovery. Use **Skip the backup** if you already have the relevant recovery archive from the web flasher. Doom's backup reads the firmware area. Save a programmer `.img` separately if you need a copy of your channels and settings.
5. Confirm the experimental install and click **Install Doom**. Keep the cable connected through verification.

The installer writes the separate Doom code first and then the firmware sectors that differ from the release. The write section usually takes a few minutes. The backup time depends on how much the installed firmware matches available reference images. If the write is interrupted, reconnect in HID mode and run **Install Doom** again. The installer checks the existing sectors and rewrites missing or mismatched data. [Installer workflow](../../dist/doom/index.html) · [Backup and install code](../../dist/doom/doom.mjs)

## Upload the game over Bluetooth

1. With the firmware verified, unplug USB and power-cycle the radio. With no playable game data, it enters **BLUETOOTH UPLOAD**. Hold **2** at power-on to open that mode again later.
2. On the Doom page, click **Connect Bluetooth** and pick the **TD-H9** device.
3. Click **Upload game data** and keep the tab open. The E1M1 pack is about 1 MB. The page estimates 20–25 minutes over Bluetooth. After an interruption, reconnect and upload the same pack again to resume.
4. To add the music, click **Upload music**. The roughly 29 KB track has its own slot and takes about a minute.
5. Power-cycle normally to play. The startup screen reports the game data, sound effects and music status.

If the radio remains in the upload screen, let the game upload finish verification, then restart without holding **2**. **NO MUSIC** means the optional track is unavailable. The game can run with its built-in sound effects. [Upload instructions](../../dist/doom/index.html) · [Game startup](../../firmware-research/doom-firmware/port/td_main.c)

## Play E1M1

| Key | Action |
| --- | --- |
| **2** or **Up** | Move forward. |
| **5** or **Down** | Move backward. |
| **4** or **Menu** | Turn left. |
| **6** or **Back** | Turn right. |
| **1** | Fire. |
| **3** | Use doors and switches. |
| **7** | Toggle music. |

These are the in-game controls. Holding **3** at startup enters the ROM USB loader. The Doom error screen also provides that loader when you hold **3** for about two seconds. [Key mapping](../../firmware-research/doom-firmware/port/td_platform.c) · [Recovery entry points](../../firmware-research/doom-firmware/port/td_main.c)

## Return to normal radio firmware

1. Power the radio off. Hold **PTT + 2** while powering it on, then connect through the H9 Toolbox firmware updater.
2. Install H9 Toolbox Firmware, select stock Type-C v1.0.38, or restore the `.h9hid` you saved. The web updater uses the vendor HID mode entered with **PTT + 2**. Hold **3** in Doom for the separate ROM loader if using the recovery procedure that calls for it. [Backup and recovery guide](../guide/Backup-and-Recovery.md) · [Firmware updater](https://h9toolbox.com/firmware-update/)
3. If you want to reclaim the game and music slots, use **Remove Doom data** on the Doom page while connected over Bluetooth. You can do this in Doom's upload mode or with H9 Toolbox Firmware. **Remove music only** keeps the game pack. The page reads the recorded sectors back after erasing them. [Removal controls](../../dist/doom/index.html) · [Removal implementation](../../dist/doom/upload.mjs)

The game and music live on the 16 MB resource chip, so they can remain available for a later Doom install after you restore radio firmware. The installer writes main firmware and code separately from those slots. [TD-H9 flash map](../../firmware-research/TD-H9-HANDBOOK.md)

## Developer references

The installer also accepts a local `.fw` image, a matching Doom code `.bin`, a DMC100 game data pack, and optional `.h9mu` music. The research directory has the build and packaging scripts, host test, platform port, and storage notes. The public installer follows the current USB-then-Bluetooth workflow. [Firmware source and research](../../firmware-research/doom-firmware/README.md)

[App library](../Apps.md) · [Freedoom](https://freedoom.github.io/) · [DMC100-Doom](https://github.com/ArturBieniek4/DMC100-Doom)
