# Backup and recovery

Choose the recovery goal first. The radio uses separate storage for its main firmware, settings and channels, apps, and APRS modem firmware.

| Goal | What you need |
| --- | --- |
| Return to factory main firmware | **Stock Type-C v1.0.38** under **Advanced · Install stock firmware** in the installer |
| Roll back to the exact main and far firmware present before an install | The same radio's **.h9hid** file with both regions |
| Restore original channels or settings | An untouched Programmer **.img** or lossless JSON archive |
| Restore a Toolbox app selection | A saved App Manager bundle or the compatible catalog |
| Restore the separate APRS modem | The matching recovery image and [modem recovery procedure](../../firmware-research/kiss-tnc/README.md#aprs-modem) |

## Default install and optional exact backup

The default installer path checks the TD-H9 model data, verifies the selected package, and checks the sectors it needs to change. It skips exporting a firmware archive. The installer can still reload a supported H9 Toolbox package or stock Type-C v1.0.38. The main and far firmware plan preserves radio settings and the protected boot region. [Firmware installer](Firmware-Installer.md)

Choose **Save an exact firmware backup before installing** if you need the current contents of the managed firmware regions. Start the plan while connected in **PTT + 2** mode. Wait for the download and confirm that a `.h9hid` file was saved. Keep it with the date and radio label. **Cancel backup** lets you cancel the read before any radio write.

### Why one backup takes longer than another

- The backup tries recognized H9 Toolbox and Type-C stock references. A candidate stock reference is selected using signature-sector CRCs and its downloaded package is checked against the pinned hashes.
- It verifies sections against the radio. Matching bytes can be reconstructed locally from the reference. It reads and verifies the changed areas and reads the far region where the archive requires it. A difference near a sector edge can also require reads in the bordering region.
- The archive contains the managed recovery image even when most bytes came from a reference. A displayed stock version alone gives no estimate of the amount of changed data.
- With no usable reference, the installer uses a slower HID read path. It can take 45 minutes or longer. Keep the cable connected and look at the Activity log for progress or the failing command. [Stock catalog](../../dist/firmware-update/stock-catalog.mjs) · [Reference matching](../../dist/firmware-update/stock-source.mjs) · [Backup readback](../../dist/firmware-update/readback.mjs)

## Recover from an interruption

1. If the radio disconnected or the browser closed during a write, return to **PTT + 2** HID mode and reconnect.
2. To continue, select the identical verified firmware and preset. If the previous plan used an exact backup, select that same file. Keep the same browser profile and site if possible so the updater can use its local resume marker.
3. Review the new plan. The installer checks what is present and rewrites sectors that need it. Wait for verification and restart normally.
4. To abandon the update and return to factory main firmware, load **Stock Type-C v1.0.38** in Advanced. To restore your own image, expand **Use a saved restore point**, select the archive from this radio, and choose **Review restore plan** followed by **Restore backup**. A combined main/far rollback requires both regions.

If you still see a blank or white screen after verified installation, unplug USB and power on without holding any buttons. If normal boot still fails, return to **PTT + 2** and follow the [browser recovery guide](https://h9toolbox.com/firmware-update/recovery/).

## Desktop recovery

When the radio enters HID mode but the browser route stops, use the maintained [desktop HID recovery guide](../../firmware-research/hid-recovery/README.md) with the verified restore point it calls for. If HID mode does not appear, try holding **8** at power-on with USB connected. The [desktop BR23 flasher](../../firmware-research/h9-flasher/README.md) covers **BR23 UBOOT1.00**. Check another data cable and a direct USB port if neither mode enumerates. Preserve the installer log so a failing stage can be identified.

For **APRS Info → Querying…** after a modem update, use the separate APRS recovery path. Main firmware rollback leaves the modem's firmware in place. [KISS and packet radio](KISS-and-Packet-Radio.md)

[File scope and personal data](../reference/Storage-and-Privacy.md) · [Troubleshooting](Troubleshooting.md) · [Wiki home](../Home.md)
