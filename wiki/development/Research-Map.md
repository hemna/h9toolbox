# Research map

Start with the [TD-H9 handbook](../../firmware-research/TD-H9-HANDBOOK.md)
for the stock v1.0.38 hardware, recovery modes, flash and RAM maps, and
stock routine addresses. The [resource-flash log](../../firmware-research/resource-flash-log.md)
records the experiments in time order. The [architecture overview](Architecture.md)
describes the current Toolbox build. [Home](../Home.md)

## Read evidence in context

- **HW** in the handbook means an observation on a real radio. Check the
  exact firmware, test setup and date before applying it to a new build.
- **STATIC** means the result comes from the pinned stock image and its
  disassembly. A correct code path still needs a device test for its
  timing and side effects.
- **HYP** means a working hypothesis. Offline models, host tests, and
  captured radio traces answer different questions. A simulated routing
  or TX-state display can establish what software requested. Actual RF
  and its frequency require measurement.

Older READMEs and scripts record the state of individual trials. Use the
release manifest and its changelog for the code you are working on.
Record new hardware findings with the version, offsets or hashes,
procedure, result, and uncertainties.
[Handbook evidence tags](../../firmware-research/TD-H9-HANDBOOK.md)
· [Release changelog](../../CHANGELOG.md)

## Source and tooling

| Directory or file | What to look for |
| --- | --- |
| [Firmware research index](../../firmware-research/README.md) | Research orientation, firmware inputs, recoverable experiments, and Python test entry points. |
| [Stock analysis](../../firmware-research/h9-firmware-research/README.md) | Main firmware container parsing and repacking, Ghidra analysis, Pi32 tracing, main RAM analysis, and controller flasher tools. |
| [Stock evidence](../../firmware-research/h9-firmware-research/evidence/stock) | Narrow findings about startup, UI, clone storage, Bluetooth, GPS, RF/AF audio, and APRS command routing. |
| [APRS code map](../../firmware-research/h9-firmware-research/APRS_CODE_MAP.md) | Main-to-modem serial protocol, frame parsing, AFSK and ADC paths, and the difference between proven and proposed links. |
| [APRS TX routing model](../../firmware-research/h9-firmware-research/aprs_tx_route_model.py) and [timed beacon model](../../firmware-research/h9-firmware-research/aprs_timed_beacon_model.py) | Offline models of stock routing and timed-beacon state. Compare model assumptions to the build under test. |
| [Resource service](../../firmware-research/resource-service/README.md) | S1 read and S2 guarded erase/program extensions to stock programming. Includes the stock resource partition map and derived image builder. See the dated hardware results there. |
| [Module loader](../../firmware-research/module-loader/README.md) and [unified menu](../../firmware-research/module-loader/menu-replacement/README.md) | Source for the RAM overlay, Toolbox menu, radio settings and display patches. The original loader README describes its earliest trial. |
| [Resident APRS service](../../firmware-research/module-loader/resident-service/README.md) | Cooperative background dispatch, scheduler status, and transmit handoff checks. [TX context plan](../../firmware-research/module-loader/resident-service/TX-CONTEXT-PLAN.md) |
| [KISS main and modem work](../../firmware-research/kiss-tnc/README.md) and [on-radio APRS updater](../../firmware-research/on-radio-aprs/README.md) | Main KISS integration, separate APRS modem builds, bridge options, and how the modem update is staged and applied. |
| [Robot 36 audio research](../../firmware-research/module-loader/modules/robot36/AUDIO.md) | Audio sources, their probes, and the distinction between decoder tests and a verified radio audio path. |
| [Replacement source](../../firmware-research/replacement-source/README.md) | Stock-derived display task tested on one radio, plus partial main and APRS source ports. Standalone firmware remains incomplete. [Replacement log](../../firmware-research/replacement-source/RESEARCH_LOG.md) |
| [C-hello](../../firmware-research/c-hello/README.md) | Small native C display, keypad, and ROM-loader experiments used before more complex takeovers. |
| [Brick Breaker source package](../../firmware-research/brick-breaker/README.md) | Independently buildable earlier stock-UI game, with its pinned Pi32v2 tools and recovery path. The current App Manager edition uses the module loader. |
| [Doom firmware](../../firmware-research/doom-firmware/README.md) | Separate takeover firmware, LCD and audio ports, host tests, and resource packing. |
| [USB flasher](../../firmware-research/h9-flasher/README.md) and [HID recovery](../../firmware-research/hid-recovery/README.md) | Main flash backup and recovery for the BR23 ROM and vendor HID interfaces. Each mode has its own tools and safeguards. |
| [CHIRP investigation](../../firmware-research/chirp/README.md) | Serial clone behavior and experiments with readback verification. The Programmer has its own protocol implementation. |
| [Setup and toolchain](../../firmware-research/setup/README.md) | Reproducible inputs, the bundled JieLi environment, and local prerequisites. |

## Browser experiments

| Prototype | Purpose |
| --- | --- |
| [Resource reader](../../prototypes/resource-reader/README.md) | Inspect the external chip and compare repeat reads on matching service firmware. Includes a guarded S2 sector-write test. |
| [Data upload](../../prototypes/data-upload/index.html) | Early guarded game data, module, and music upload workflow. The shared upload implementation is under `dist/doom/`. |
| [RAM probe](../../prototypes/ram-probe/index.html) | Read heap state on a matching research firmware. Keep captures private because they can include live radio state. |
| [VFO control](../../prototypes/vfo-control/README.md) | Isolate clone settings by comparing radio snapshots. Hardware reports confirm selection of VFO B in a test and variable behavior after channel changes. |
| [KISS TNC test page](../../prototypes/kiss-tnc/README.md) | Browser packet and link experiments alongside the supported host-bridge workflow. |
| [APRS Web Serial updater](../../prototypes/aprs-update/index.html) | Staging-only web prototype for the separate APRS MCU. Confirm the main and modem update modes independently. |

## Archived experiments

- [Far-flash samples](../../firmware-research/archive/far-hello/README.md)
  tested executing native code directly in an unused area of main flash.
- [Trap monitor](../../firmware-research/archive/trap-test) checked candidate
  code regions under particular stock workloads.
- [Takeover design](../../firmware-research/archive/takeover/DESIGN.md) and
  [Doom size notes](../../firmware-research/archive/takeover/DOOM-SIZE.md)
  preserve the early replacement-task plans.
- [Resource USB trial](../../firmware-research/archive/resource-usb/README.md)
  and [WebUSB probe](../../firmware-research/archive/webusb-probe.html)
  document earlier USB experiments.
- [Resource loader design](../../firmware-research/archive/resource-loader-design.md)
  records the proposal that preceded today's module loader.

For active changes follow [Build and test](Build-and-Test.md). Keep official
firmware inputs, radio backups and diagnostic captures in private local
storage. Use the catalog and [App library](../Apps.md) for supported
on-radio workflows.
