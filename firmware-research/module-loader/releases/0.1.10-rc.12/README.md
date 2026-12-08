# H9 Toolbox Firmware v0.1.10-rc.12

This candidate targets the USB-C TD-H9 with the Type-C v1.0.38 factory base.
Use the installer to select a main and far-flash pair, then update GPS Info,
About, and Brick Breaker in the matching App Manager catalog.

- **Radio Settings → GNSS** adds MPH for GPS Info. The distance selector distinguishes statute and nautical miles. Fixed latitude and its direction precede longitude and its direction.
- **Radio Tools → GPS** shows speed in the selected unit and displays the saved latitude and longitude in degrees. GPS Info bounds its text rows and keeps its GNSS working data in the app slot. Back waits for release on exit from GPS Info and the Toolbox root. Saving an unchanged GNSS value skips the factory settings reload.
- **Setup → About** identifies all five feature rows across the eight installer profiles.
- **Games → Brick Breaker** shows **4/6 BACK EXIT**. Back returns to Toolbox during play and at Game Over.
- **Radio Information** shows **UNKNOWN** when the radio reports an unrecognized band-mode value.

**Toolbox Spectrum v0.2** is available in App Manager under **Utilities**. Add it, write the apps to the radio, then open **Menu → Radio Tools → Spectrum**. The factory sweep opens by holding **7** on the channel screen. An H9 already running RC12 can install the app without flashing firmware.

The [RC11 build procedure](../0.1.10-rc.11/README.md#rebuild-the-firmware-pairs) also builds RC12 with `release=0.1.10-rc.12`. The eight main/far pairs share one app catalog. Run `sha256sum -c SHA256SUMS` from this directory to verify the packaged files.

Two RC11 white screens followed a GNSS exit. The exact page, edit history and LCD behavior on the affected radio are unknown. Host tests cover Back from all four GPS pages and repeated GNSS settings exits after viewing, canceling and saving. Reproduction on a physical radio and the separate report of silent receive after flashing remain open.
