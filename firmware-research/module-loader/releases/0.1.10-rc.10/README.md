# H9 Toolbox Firmware v0.1.10-rc.10

This candidate targets the USB-C TD-H9 with the Type-C v1.0.38 factory base.
The installer uses a matched main firmware and far payload for each
combination of Quick Change, experimental 33 cm controls, and the APRS
modem updater. All profiles include the unified menu, battery percentage,
scan speed, squelch tail and RX filter settings, and BLE and USB KISS.

Install Robot 36 or update SAT PASS from the matching App Manager catalog.
Robot 36 saves complete and partial captures. Press **2** from its setup
screen to browse saved images. For USB KISS, use **Radio Tools → USB KISS**
and return to the channel screen before transmitting.

The main and far binaries passed offline build and readback checks. Live
USB, BLE, RF and audio capture tests on a physical radio are pending.
Run `sha256sum -c SHA256SUMS` to verify the release files.

## Rebuild the firmware pairs

Set up the [pinned stock package and toolchain](../../../setup/README.md)
and build the [resource-service base](../../../resource-service/README.md).
Run these commands from `firmware-research/module-loader` with absolute
paths in `stock_app` and `stock_package`.

```sh
release=0.1.10-rc.10
for options in '' '-no-33cm' '-no-quick' '-no-quick-no-33cm'; do
    set --
    case "$options" in *-no-quick*) set -- "$@" --no-quick-change ;; esac
    case "$options" in *-no-33cm*) set -- "$@" --no-33cm ;; esac
    variant="$release$options"
    output="$(pwd)/build/$variant"
    python3 -I build.py --stock-image "$stock_app" --stock-package "$stock_package" \
        --output "$output" --firmware-version "$release" --aprs-mute \
        --disable-morse --dev-kiss --resident-beacon --flash-shared \
        --resident-tx --far-menu --unified-menu "$@"
    python3 -I menu-replacement/prepare_trial.py "$output" --stock-base "$stock_package"
    python3 ../on-radio-aprs/combine_rc4.py "$output" --stock-package "$stock_package" \
        --output "$output/modem" --version "$release"
done
```

For each `variant`, take the modem pair from `build/$variant/modem` and
use the variant names in `builds.json`. For the `-no-modem` pair, use
`h9_toolbox_modules_OFFLINE_EXPERIMENT.fw` and `unified-far-0xEA000.bin`
from `build/$variant`. Fill the remaining far bytes with `0xFF` to bring
that file to exactly `0x12000` bytes. The verified far payload matches its
own main image, including when the firmware version shown on the radio is
the same.

The app bundle is shared by all variants. Generate the catalog from the
full build with `python3 -I publish_catalog.py --smartbeacon --bundle
build/0.1.10-rc.10/h9_modules.bin --output releases/0.1.10-rc.10/apps`.
