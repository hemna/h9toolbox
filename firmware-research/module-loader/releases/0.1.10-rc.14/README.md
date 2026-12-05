# H9 Toolbox Firmware v0.1.10-rc.14

On the channel screen, PF1 and PF2 can start the normal channel or VFO scan. Open **Menu → Radio Settings → Display & buttons**, choose a short or long press, select **Start Scan**, and save with **Menu**. The matching Programmer can also write these assignments. Short-press **PTT2** and **OD PTT** reserve the button for transmit, so use a different short action on a button assigned to scan on long press.

All eight installer profiles include the shortcut, including the profiles with Quick Change disabled. Existing button assignments carry over. Update **About** in the matching App Manager to see this candidate’s build options.

Use the [firmware rebuild instructions](../0.1.10-rc.11/README.md#rebuild-the-firmware-pairs) with `release=0.1.10-rc.14`. The host and package checks exercise the settings, native key dispatch, and installer variants. Physical button timing awaits a TD-H9 test.
