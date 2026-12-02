# H9 Toolbox Firmware v0.1.10-rc.11

For the USB-C TD-H9 with the Type-C v1.0.38 factory base. The installer
provides matching main firmware and far payloads for every combination of
Quick Change, experimental 33 cm controls, and the optional APRS modem
updater. The App Manager catalog is shared by all eight pairs.

After installing the firmware, update **APRS** in App Manager. Send shows
the transmit channel name and frequency and scrolls long labels. Built-in
messages and beacons use frequencies the radio's transmit checks allow,
including outside 2 m. See the [changelog](../../../../CHANGELOG.md).

The App Manager update also offers Tracker, Bootscreen, Snake, Mineswiper,
Othello and 8 Ball Pool, contributed by dkxce. Install Tracker and update
APRS to navigate to a positioned station with **6 NAV** from Station Info
or Map. This catalog update uses the existing RC11 firmware.

The expanded catalog includes the TDH9Apps game adaptations, Tracker Saver,
DKXCEPIC, and the lock tools. Choose which apps to install within
the 124 KiB app slot. Passlock provides a session PIN. The stock keypad
lock remains available on the channel screen.

About v1.3 recognizes all eight RC11 builds. Brick Breaker v1.1-dev uses
**4/6** for the paddle and **Back** to exit. GPS Info v0.4-dev reads the
selected speed unit. These app updates work on the existing RC11 firmware.

After updating the original Tracker Saver, open **Original Points** to browse
its saved positions. Select a point, press **Menu**, and choose **Save Point**
to copy it into the new list. The original sector remains readable, including
its 255th point.

The host tests cover transmit review, scrolling, and a simulated 70 cm
beacon. Over-the-air testing on the radio is pending. Run
`sha256sum -c SHA256SUMS` to verify the release files.

## Rebuild the firmware pairs

Set up the [pinned stock package and toolchain](../../../setup/README.md)
and build the [resource-service base](../../../resource-service/README.md).
From `firmware-research/module-loader`, run the following with absolute
paths in `stock_app` and `stock_package`.

```sh
release=0.1.10-rc.11
for options in '' '-no-33cm' '-no-quick' '-no-quick-no-33cm'; do
    set --
    case "$options" in *-no-quick*) set -- "$@" --no-quick-change ;; esac
    case "$options" in *-no-33cm*) set -- "$@" --no-33cm ;; esac
    variant="$release$options"
    output="$(pwd)/build/$variant"
    modem_output="$(cd ../on-radio-aprs && pwd)/build/$variant"
    python3 -I build.py --stock-image "$stock_app" --stock-package "$stock_package" \
        --output "$output" --firmware-version "$release" --aprs-mute \
        --disable-morse --dev-kiss --resident-beacon --flash-shared \
        --resident-tx --far-menu --unified-menu "$@"
    python3 -I menu-replacement/prepare_trial.py "$output" --stock-base "$stock_package"
    python3 ../on-radio-aprs/combine_rc4.py "$output" --stock-package "$stock_package" \
        --output "$modem_output" --version "$release"
done
python3 -I publish_catalog.py --smartbeacon --bundle "build/$release/h9_modules.bin" \
    --output "releases/$release/apps"
```

For each variant, use the modem-updater pair from its combiner output. The
`-no-modem` pair uses `h9_toolbox_modules_OFFLINE_EXPERIMENT.fw` and
`unified-far-0xEA000.bin` from the loader build, with the latter padded
with `0xFF` to `0x12000` bytes. Use the variant names and hashes in
`builds.json` to verify the pair.
