# Build and test

Use the [architecture overview](Architecture.md) to find the browser, native
firmware, app catalog, and research code. Web tests can run with the tracked
fixtures. Firmware builds also require the pinned vendor inputs and the JieLi
toolchain. [Home](../Home.md) · [Repository instructions](../../AGENTS.md)

## Web tools and services

Run these commands from the repository root with Node.js and Python 3
available. The Worker suite uses simulated storage.

```sh
node --test test/*.test.mjs
node --test services/channel-share/worker.test.mjs
```

The web suite covers the clone protocol, channel encoders, settings, imports
and sharing, App Manager over USB, resource uploads, installer and recovery
planning, KISS, and the deployment scripts. Run one file, such as
`node --test test/firmware-update.test.mjs`, to focus on a change.
[Web tests](../../test) · [Channel share Worker](../../services/channel-share/README.md)

Site build scripts write generated files into `dist/`, so use separate
checkouts for the build you want to compare. Run `bash scripts/build-site.sh`
on the production source or `bash scripts/build-dev-site.sh` on staging
source. The staging script calls the production script first, then applies
its release and catalog selection. For local browsing from the chosen
checkout, serve the generated site and open the relevant route.

```sh
python3 -m http.server 8000 --bind 127.0.0.1 --directory dist
```

The normal browser tools require supported Chrome or Edge hardware APIs.
A working static page or simulated transport test establishes browser
behavior up to the mocked device boundary. Check the documented radio mode
and use a real connected radio to validate transfers.
[Production script](../../scripts/build-site.sh)
· [Staging script](../../scripts/build-dev-site.sh)

## Main firmware inputs

Use the [setup guide](../../firmware-research/setup/README.md) to install
USB Python dependencies, fetch and verify the Type-C v1.0.38 stock files,
extract the bundled JieLi tools, and build the Docker environment. These
commands prepare firmware compilation from the repository root.

```sh
python3 -I firmware-research/setup/fetch_stock.py
sh firmware-research/toolchain/jieli/setup.sh
docker build --platform linux/amd64 -t h9-jieli firmware-research/toolchain
```

On Apple Silicon the documented Colima configuration runs the Linux
x86-64 compiler. Doom also has separate DMC100-Doom and host compiler
setup. Keep stock packages, private device backups, and local outputs in
the documented ignored locations. [Toolchain](../../firmware-research/toolchain/README.md)
· [Doom build](../../firmware-research/doom-firmware/README.md)

## Build a matching release

1. Build the H9 Toolbox resource-service base. The module loader validates
   this intermediate against a pinned hash. Use the stage `bb-s2` inputs
   from the setup step.

   ```sh
   stock_app="$(pwd)/firmware-research/setup/stock/app.bin"
   stock_package="$(pwd)/firmware-research/setup/stock/TD-H9-V1.0.38.fw"
   python3 -I firmware-research/resource-service/build.py --stage bb-s2 \
     --stock-image "$stock_app" --stock-package "$stock_package"
   ```

2. Follow the target release's build recipe. The
   [RC11 recipe](../../firmware-research/module-loader/releases/0.1.10-rc.11/README.md)
   passes the same release version to each main build, changes the Quick
   Change and 33 cm switches, then assembles the corresponding pairs with
   and without the APRS modem updater. Each pair has a main package and
   a far-flash payload. Preserve the options, file names and hashes in the
   release manifest. [Build pairs](../../firmware-research/module-loader/releases/0.1.10-rc.11/builds.json)
3. For an app change, update its source, the module build wiring, and the
   catalog metadata that changed. Keep related helper modules in the app's
   entry. Rebuild the bundle in a separate output directory, then run the
   recipe's `publish_catalog.py` command to make the matching catalog
   and `.h9mod` artifacts. Keep the app version and radio controls
   accurate. Generated catalog entries include the on-radio name, sizes,
   CRCs, and package hash. Check the generated release screenshots and
   credited licenses when they apply.
   [App style](../../firmware-research/module-loader/APP-STYLE.md)
   · [App metadata](../../firmware-research/module-loader/modules/catalog.json)
   · [Catalog publisher](../../firmware-research/module-loader/publish_catalog.py)

Keep the boot-time route back to a USB update mode. Compare all writes with
the flash map. Resource-flash writes use documented guarded allocations so
the radio can be restored by erasing Toolbox data. For address changes or
RAM growth, inspect the generated manifest alongside the checks in
`build.py`. [Build script](../../firmware-research/module-loader/build.py)
· [Hardware and recovery rules](../../firmware-research/TD-H9-HANDBOOK.md)

## Firmware and recovery tests

Run these from the repository root. The native C suites use a host C
compiler that supports UndefinedBehaviorSanitizer.

```sh
SATDATA="$PWD/test/fixtures/satpass-satdata.bin" python3 -I firmware-research/module-loader/test_modules.py --native
python3 -I firmware-research/module-loader/test_build.py
python3 -m unittest discover -s firmware-research/hid-recovery -p 'test_*.py'
python3 -m unittest discover -s firmware-research/h9-flasher -p 'test_*.py'
```

`SATDATA` points the native satellite-tracking test to a tracked fixture.
The separate [SAT PASS accuracy comparison](../../firmware-research/module-loader/test_satpass.py)
requires the Python `sgp4` package in your test environment. Run it with
`python3 firmware-research/module-loader/test_satpass.py firmware-research/module-loader/modules/satpass/default.tle`
to compare the radio's orbit model against SGP4.

The [unified menu C harnesses](../../firmware-research/module-loader/menu-replacement/run_host_tests.py)
run in the `h9-hostcc` Debian/GCC image. The module test runner also uses
that image if you omit `--native`. Run purpose-specific tests when changing
the modem stager, BLE profile, updater, or radio settings. Research-tool
tests sit beside the tools they exercise. Some Python tests skip when the
optional USB dependencies or private stock fixtures are missing.
[Module host-test runner](../../firmware-research/module-loader/test_modules.py)
· [Research test commands](../../firmware-research/README.md)

Real hardware verification checks the firmware boot and radio controls
first, then the affected app or transport, then USB recovery entry. Use a
verified recovery plan for the test radio and record the radio version,
payload hashes, observed result, and any tests still pending. Log new hardware
findings in the research log.
[Research log](../../firmware-research/resource-flash-log.md)
· [Vendor HID recovery](../../firmware-research/hid-recovery/README.md)

## Promotion checks

1. Record the intended public firmware version. Verify the release's published
   SHA-256 checksums with
   `sha256sum -c SHA256SUMS` from the release folder.
2. Build the production candidate and visit `/firmware-update/`,
   `/firmware/` and `/apps/` with their normal URLs. Verify the displayed
   version and default install choice, the selected main and far payload
   URLs, and the default catalog. Confirm that the production output
   contains those payloads with the expected hashes.
3. Keep the README, updater text, firmware page, catalog, changelog, and
   promotion description aligned with the intended version. Record the
   exact firmware selected if the production default still differs. Staging
   verifies the `dev` branch and reports its built commit at `/dev-build.txt`.
   Production verification uses the output produced for `main`.

Pushes, merges and public posts follow the repository's explicit approval
rules. [Release rules](../../AGENTS.md)
· [Deployment regression tests](../../test/firmware-version.test.mjs)
· [Changelog](../../CHANGELOG.md)
