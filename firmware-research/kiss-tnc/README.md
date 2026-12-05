# TD-H9 KISS TNC for Pat and packet terminals

## Native KISS in the unified Toolbox build

Toolbox advertises the published Mobilinkd/aprs.fi BLE KISS service. It
accepts a continuous KISS stream on the write characteristic and emits
that stream on the notify characteristic. Packet sizes do not depend on
whether a frame fits in one ATT write. The separate programming and App
Manager service is available under the same radio name.

Native KISS carries AX.25 frames up to 329 bytes, including AX.25
addresses, control and protocol fields, and excluding the FCS. Transmit
also has a 511-byte radio-to-modem limit after KISS escaping and the
modem's nine framing bytes. A 329-byte frame can include up to 173
`0xC0` or `0xDB` bytes. Receive supports the full 329 bytes regardless
of how many bytes require escaping. Earlier AF00 firmware has a 255-byte
modem limit and a 246-byte unescaped maximum.

Enable APRS and select the intended RX and TX channels on the H9. Use
the radio's APRS channel settings to choose whether it may borrow the
other side to send. H9 OPS can read battery and channel status and
watchdog diagnostics. To provision a PIN in H9 OPS, confirm **APRS Mute**
on the radio and send the new PIN from the phone within 60 seconds.
With a PIN configured, receive remains available and each phone-originated
transmission needs a fresh authorization.

For Pat or other clients that use KISS TCP or AGWPE, use the matching
[host bridge](host/README.md). The published BLE profile is its default.
Use `--radio-pin` to enter the wireless transmit PIN at a hidden prompt.
Older builds use the legacy AF00 mode described below.

### USB-C KISS

Connect the radio with a USB-C data cable and open its serial port at
115200 baud in a KISS client, or use `--usb-port` with the host bridge
or Pat launcher. On the radio select **Radio Tools → USB KISS**, then
return to the channel screen to transmit. This locally enabled mode
uses the wired port for KISS, including transmit when a wireless PIN is
configured. The normal APRS and channel settings still govern transmit.
Turn the mode off from the same menu or unplug the cable to restore USB
programming and return KISS to Bluetooth. The radio starts with USB KISS
off after a power cycle. Classic Bluetooth serial KISS requires separate
support.

### Toolbox Control

Command `0x0F` sets the operating frequency from an app, the way Ferrite
firmware QSYs a Radtel RT-950 Pro. It is Toolbox's own namespace, not an
H9 OPS op, and both BLE and USB-C KISS accept it.

Frames carry the radio's own storage layout: frequencies and the offset are
4-byte little-endian BCD in 10 Hz units (`FF FF FF FF` for none), and tones
are the 2-byte codes the radio stores — CTCSS as BCD tenths of a hertz
(`06 70` is 67.0 Hz), DCS with its flag bit (`23 80` is D023N, `23 C0` is
D023R), `FF FF` for none. Direction is 0 simplex, 1 minus, 2 plus.

| Op | Request |
| --- | --- |
| `01` GET | `side` (0 A, 1 B, `FF` the selected side) |
| `02` SET | `side rx[4] tx[4] rxtone[2] txtone[2] dir offset[4]` (18 bytes) |

GET replies `0F 81 side rx[4] tx[4] rxtone[2] txtone[2] dir offset[4]`; SET
replies `0F 82 result` and nothing else, so a refusal can never read back as a
stored frequency. An empty TX field means simplex. `result` is `00` applied,
`81` bad side, `82` bad frequency, `83` bad tone, `84` bad direction or
offset, `85` locked, `86` write or verify failed, `87` satellite tracker
armed. Tone `00 00` is accepted as "none" and stored as `FF FF`.

A SET writes the side's stored VFO record, forces that side to VFO mode, then
lets stock reload and redraw, so offset, TX and both tones survive and PTT
uses the new frequency. It does not need a PIN when none is configured;
otherwise it needs the H9 OPS unlock, which the SET does not consume. A QSY
sticks: there is no auto-restore, and an armed beacon reports its own refusal
rather than transmitting on the old frequency.

This is host-tested and not yet flashed or run on a radio. The bench
checklist and the code table are in the
[design note](../../docs/superpowers/specs/2026-12-05-ble-frequency-control-design.md).

## Legacy AF00 firmware and modem

This setup carried a Winlink upload over 1200-baud AX.25 through K9ESV-10. It pairs the TD-H9 Type-C main firmware with the separate APRS 1.0.15 modem and a local Bluetooth bridge. The same Python host setup targets macOS, Windows, and Linux.

## Radio firmware

Install the main and APRS images separately. Keep the factory images and a radio backup for recovery. Use only these versions for this setup.

| Component | Image | What changed |
| --- | --- | --- |
| Main CPU, Type-C v1.0.38 | [TD-H9-v1.0.38-KISS.fw](TD-H9-v1.0.38-KISS.fw) · [SHA-256 and patch offsets](main_kiss_patch.json) | Accepts port-zero KISS writes on AF01 and forwards raw AX.25 on AF02, including 15-byte link control frames. The active channel is used for packet receive. |
| Separate APRS modem v1.0.15 | [APRS-1.0.15-rx15-rxff.bin](APRS-1.0.15-rx15-rxff.bin) · [release manifest](APRS-1.0.15-rx15-rxff.release.json) | Accepts 15-byte AX.25 bodies with a valid FCS and preserves `0xFF` as data. The stock modem could mistake that byte for an empty queue. |

### Main CPU

Use the [main USB updater](../h9-flasher/README.md#custom-main-image-offline-validation-and-recovery) with the factory Type-C v1.0.38 package as `--stock-base`. This tool uses the BR23 USB mass-storage loader, entered by holding **8** at power-on. Follow the guide for your operating system to identify the radio, create a backup, and verify the write. The separate HID recovery mode remains available with **PTT+2**. [HID recovery guide](../hid-recovery/README.md)

To verify or reproduce the distributed main image from the repo root:

```text
python firmware-research/setup/fetch_stock.py
python firmware-research/h9-flasher/h9_flasher.py inspect firmware-research/kiss-tnc/TD-H9-v1.0.38-KISS.fw --stock-base firmware-research/setup/stock/TD-H9-V1.0.38.fw
python firmware-research/kiss-tnc/build_main_kiss.py firmware-research/setup/stock/TD-H9-V1.0.38.fw rebuilt-kiss.fw
```

The builder applies the exact tested changes to the repo’s pinned H9 Toolbox main app. It checks the starting package and app, verifies every patch span and the resulting app hash, and rebuilds the official factory package with the patched app. It reproduces the shipped file byte for byte.

### APRS modem

The [experimental dev-site updater](https://dev.h9toolbox.com/aprs-update/) uses Web Serial in desktop Chrome or Edge. It supports the pinned packet fix and stock recovery image. A macOS Chrome hardware test left APRS Info on **Querying…** after reboot. The page offers recovery downloads on macOS and disables writing there. Use the Windows procedure below for the hardware-verified route.

Use Windows for the hardware-verified update path. Before entering update mode, have the modified image, its release manifest, and the stock APRS 1.0.15 recovery image ready. The [stock image reference](../h9-firmware-research/README.md#aprs-and-pi32-work) gives its source and SHA-256. Both images are 17,304 bytes. The APRS modem firmware requires its own stock recovery image.

Run this preflight in PowerShell from the repo root. Set `$stock` to your copy of the verified stock image. The modified and stock hashes should match `image_sha256` and `base_image_sha256`, respectively, in the release manifest. The `plan` command runs without opening a serial port.

```powershell
py -3 -m pip install pyserial
$flasher = "firmware-research/h9-firmware-research/aprs_flasher.py"
$image = "firmware-research/kiss-tnc/APRS-1.0.15-rx15-rxff.bin"
$manifest = "firmware-research/kiss-tnc/APRS-1.0.15-rx15-rxff.release.json"
$stock = "C:\path\to\stock\APRS-1.0.15.bin"
Get-FileHash -Algorithm SHA256 -LiteralPath $image,$stock
py -3 $flasher plan $image
```

With USB connected, power the radio off, then hold **PTT+7** while powering on. The screen should show **APRS Update**. List ports and substitute the radio’s actual COM port for `COM4`.

```powershell
py -3 $flasher ports
py -3 $flasher flash $image --port COM4 --baud 38400 --allow-modified `
  --release-manifest $manifest --recovery-image $stock --yes
```

The updater sets DTR and RTS before opening the port and waits for **20 ms of serial silence** before the first block. A completed transfer has 136 block acknowledgments and an exit acknowledgment. The updater saves them to a JSONL journal. After a normal power cycle, check that **APRS Info** shows **V1.0.15**, then verify an over-the-air packet connection and a received data frame. Earlier Mac runs returned transfer acknowledgments and still showed **Querying…** after reboot.

If the write fails or APRS Info stays on **Querying…**, re-enter **APRS Update** on Windows and restore the stock image from the beginning.

```powershell
py -3 $flasher flash $stock --port COM4 --baud 38400 --yes
```

The modem patch can also be rebuilt with:

```text
python firmware-research/kiss-tnc/build_aprs_rx.py /path/to/stock/APRS-1.0.15.bin regenerated-aprs.bin
```

## Connect a computer

Follow the [bridge README](host/README.md) for setup on macOS, Windows or Linux.
The bridge exposes AGWPE at `127.0.0.1:8000` for Pat and Paracon, and keeps
standard port-zero KISS TCP at `127.0.0.1:8100`. The Pat launcher uses the
bridge's built-in AX.25 engine and the same local Pat mailbox.
Use `--legacy-af00` with the historical main firmware linked above. The
published BLE KISS service used by newer Toolbox builds is the default.

The AX.25 engine retains the H9 profile used by the earlier host setup.
It uses v2.0 sequencing, a one-frame window, up to 80 information bytes
per frame, a 100 ms initial write batch, three retries and an 18-second
idle poll. The bridge keeps a 1.60-second interval between frames and a
0.70-second receive-to-transmit guard. The published BLE service accepts
fragmented writes. The older AF00 service uses one write per frame, so its
limit can be smaller when a digipeater path or escaping uses more bytes.

The earlier host configuration completed a Winlink upload on macOS.
The Pat and Paracon client libraries exchanged data through the integrated
engine against a simulated radio. The integrated engine still needs an
over-the-air check.
See the [historical tncd patch](host/tncd-h9.patch) for the previous setup.
