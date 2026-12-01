# Architecture

The TD-H9 build extends the factory USB-C v1.0.38 application on the JieLi
BR23 main processor. The radio has a separate APRS modem, 1 MiB of main
flash, 16 MiB of SPI resource flash, and a 160 × 128 RGB565 display. The
receiver supplies demodulated audio to the processors. Research on the
APRS modem and receiver therefore starts with their packet and audio paths.
[Home](../Home.md) · [TD-H9 handbook](../../firmware-research/TD-H9-HANDBOOK.md)

## Interfaces

| Interface | Radio state | Repository entry point |
| --- | --- | --- |
| BLE clone programming | Normal firmware with its programming service available | [Programmer](../../dist/programmer/index.html), [clone protocol](../../dist/protocol.mjs), [channel and settings parsing](../../dist/channel.mjs) |
| App and resource transfer | H9 Toolbox's resource service over Bluetooth, or experimental USB serial App Manager support | [App Manager](../../dist/apps/app.mjs), [resource uploader](../../dist/doom/upload.mjs) |
| Vendor USB HID update | **PTT + 2** at power-on, USB VID:PID `4C4A:4155` | [Installer](../../dist/firmware-update/update.js), [HID recovery CLI](../../firmware-research/hid-recovery/README.md) |
| BR23 ROM update | **8** at power-on on stock or Toolbox firmware, USB VID:PID `4C4A:2342` | [BR23 flasher and desktop backup](../../firmware-research/h9-flasher/README.md) |
| BLE or USB KISS packet stream | Toolbox firmware with APRS configured for packet operation | [Native and legacy KISS profiles](../../firmware-research/kiss-tnc/README.md), [Python bridge](../../firmware-research/kiss-tnc/host/README.md) |

On HID, the installer scans with command `C4` and compares CRCs to reference
images or expected target sectors. The exact backup reader reconstructs
missing bytes using overlapping shifted CRC windows. The installer maps
erasable application blocks, preserves retained settings, writes planned
sectors, and verifies readback. The fastest route uses the normal install
plan. The optional exact archive can require additional readback on an
unknown or partly matching image. [Installer readback](../../dist/firmware-update/readback.mjs)
· [Stock catalog](../../dist/firmware-update/stock-catalog.mjs)
· [Flash map](../../dist/firmware-update/flash-map.mjs)

The clone protocol carries ordinary channel and configuration operations.
Toolbox's resource service also exposes its guarded resource slots.
Service identity is checked independently of the connected radio's ordinary
clone identity. The published BLE KISS service advertises separate packet
write and notify characteristics. USB KISS explicitly routes the serial
port to packets while it is enabled. [Resource service](../../firmware-research/resource-service/README.md)
· [Native BLE KISS profile builder](../../firmware-research/module-loader/ble_kiss_profile.py)
· [USB KISS route](../../firmware-research/module-loader/src/usb_kiss_route.s)

## Main firmware and apps

The firmware builder verifies the exact factory input, checks patch sites,
links Pi32v2 assembly and C at fixed addresses, and repacks the main
application. The resource service is the base. Recent unified-menu builds
also have a far-flash body with the menu and other routines. Ship the
main `.fw` and its matching far payload together. App Manager normally
installs the apps separately. [Main builder](../../firmware-research/module-loader/build.py)
· [Unified menu](../../firmware-research/module-loader/menu-replacement/README.md)
· [RC11 build pairs](../../firmware-research/module-loader/releases/0.1.10-rc.11/builds.json)

| Storage | Role |
| --- | --- |
| Main flash `0x05000–0xD9FFF` | Encrypted application region containing patched stock firmware. The boot region below it is protected by HID. |
| Main flash `0xDA000–0xE9FFF` | Settings VM, retained by the ordinary install path. |
| Main flash beginning at `0xEA000` | Unencrypted far region. Unified builds place code here and must preserve the stock data region above it. |
| RAM `0x29F00–0x2BEFF` | 8 KiB overlay for one module. Stack, shared state, and requests still have their own boundaries. |
| Resource flash `0xCC0000` directory, `0xCC1000–0xCDFFFF` payload | App bundle, with 124 KiB of space outside the directory sector. |
| Resource flash `0x900000` | Stock `rw_freq` partition. Keep custom resource allocations out of it. |

The handbook also maps the game and music slots, waypoint journal, saved
GPS fix, and Robot 36 gallery. Read the relevant guard code before changing
a layout. Historical logs also contain abandoned candidate addresses.
[Main and resource flash maps](../../firmware-research/TD-H9-HANDBOOK.md)
· [Uploader slot definitions](../../dist/doom/upload.mjs)

A bundle starts with `H9MODS01`, a version, a count, and a table of module
names, sizes, entry offsets, and CRCs. It may end with `H9MENU01`, which
carries per-module menu categories. The flash directory and completion
marker are part of the verified upload. The loader copies the selected
module into RAM, checks its bounds and CRC, and clears the declared BSS
before calling `module_main(const struct h9_api *api, unsigned self)`.
The API includes resource reads and version information. Larger apps
switch between small modules through the request mailbox and reserve
shared state within the overlay. With that design, a leading-dot helper
can be packaged with its parent app and hidden from the general app list.
[Module ABI](../../firmware-research/module-loader/modules/common/h9mod.h)
· [Loader stub](../../firmware-research/module-loader/src/stub.s)
· [Browser bundle codec](../../dist/apps/bundle.mjs)

API 4 adds the resident APRS service and API 5 adds stable jumps to shared
flash helpers. The common header also defines an API 6 Messages-menu
request. The built-in APRS app checks for the menu's runtime marker
with the supported loader ABI. Foreground modules share the stock radio
task's opportunity to refresh state. A resident feature such as the
beacon scheduler needs its own cooperative service and transmit checks. Keep an app's model,
screen code, and native hardware calls distinguishable when testing.
[Shared helpers](../../firmware-research/module-loader/modules/common)
· [Resident service](../../firmware-research/module-loader/resident-service/README.md)
· [App catalog](../Apps.md)

## Browser tools and publishing

The static pages run in the browser. Shared modules in `dist/` encode
channel records, settings, file formats, transfer framing, and share links.
`dist/apps/` handles the app catalog and changes to the verified resource
bundle. `dist/firmware-update/` handles WebHID, stock matching, payload
selection, exact rollback, and sector verification. App Manager's service
worker uses a fresh same-origin fetch when online.
[Static source tree](../../dist)
· [App Manager cache behavior](../../dist/apps/sw.js)

Production publishes `dist/` from `main` through GitHub Pages. The
`dev` branch stages future releases through Cloudflare Pages. Build scripts
copy and check the release artifacts, then set the firmware and catalog
defaults in the generated HTML. The optional encrypted channel share
Worker lives in `services/channel-share/` and has its own deployment.
The Programmer can also use self-contained links.
[Production workflow](../../.github/workflows/pages.yml)
· [Staging script](../../scripts/build-dev-site.sh)
· [Channel share Worker](../../services/channel-share/README.md)
· [Build and test](Build-and-Test.md)
