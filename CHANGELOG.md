# Changelog

## H9 Toolbox Firmware v0.1.10-rc.15

- After a Bluetooth or USB KISS transmission, the radio keeps the modem receive path open for up to two seconds on the configured APRS receive channel. The speaker follows the usual squelch setting. This targets missed early replies reported in [#22](https://github.com/melidosian/h9toolbox/issues/22). On-radio reception still needs verification.
- Update **About** to v1.5 in App Manager to see the options installed with RC15.

## H9 Toolbox Firmware v0.1.10-rc.14

- Assign **Start Scan** to a short or long press of **PF1** or **PF2** in **Radio Settings → Display & buttons** or the web Programmer. The shortcut works from the unlocked channel screen in every build preset. For a long press, use a non-PTT short action on that button.

## H9 Toolbox Firmware v0.1.10-rc.12

- **Toolbox Spectrum v0.2** is available as an optional RC12 app. Add it in App Manager under **Utilities**, then open **Menu → Radio Tools → Spectrum** to enter a sweep center and see the first and last frequencies. Hold **7** from the channel screen for factory Spectrum.
- **Radio Settings → GNSS** adds **MPH** for GPS Info and identifies statute miles in the distance selector. The fixed-position editor shows latitude before longitude.
- **GPS Info v0.4-dev** corrects the decimal point in saved coordinates and fits long GNSS readouts to the display. Back waits for key release when leaving GPS Info or returning from the Toolbox menu to the channel screen. Saving an unchanged GNSS setting skips the factory settings reload.
- **About v1.3** displays the five build options on RC11 and RC12. **Brick Breaker v1.1-dev** uses **4** and **6** for the paddle and **Back** to exit during play or at Game Over. Both apps can be updated on RC11 through App Manager.
- **Radio Information** displays **UNKNOWN** for an unrecognized band-mode value.

## H9 Toolbox Firmware v0.1.10-rc.11

- **APRS → Send** shows the selected transmit channel’s saved name and frequency. Long lines scroll to show the full name and frequency. When a saved name is unavailable, the display uses the channel number or VFO.
- **Review Send** resolves the actual transmit route and frequency before you confirm. If the route changes before transmission, Send asks you to review it again. [#15](https://github.com/melidosian/h9toolbox/issues/15)
- Built-in APRS messages and beacons can use frequencies beyond 2 m when the radio’s stock transmit checks allow them.
- Install **v0.1.10-rc.11**, then update **APRS** in the matching **App Manager** catalog. Host tests exercised 70 cm transmit routing. An on-air check with a physical TD-H9 is pending.

## H9 Toolbox Firmware v0.1.10-rc.10

- The installer offers **Full**, **Ham**, **GMRS**, and **Custom** presets.
  Feature selections use the same firmware version. Check **Setup → About**
  for the installed options.
- App Manager rewrites the changed sectors when updating apps. Interrupted
  writes can resume without a full erase.
- Added native BLE and USB KISS. The BLE watchdog can restart missing
  advertisements and recover from stalled packet notifications.
- Experimental Robot 36 SSTV saves complete and interrupted captures.
  Press **2** from the setup screen to browse saved images.

## H9 Toolbox Firmware v0.1.10-rc.2

- **Menu → Apps → Robot 36** decodes Robot 36 SSTV on the radio and displays a 160 × 120 color image. Press **1** to test audio capture using the radio's internal tone generator.
- In **SAT PASS → ISS-TV → Track**, press **5** to open Robot 36 with Doppler correction.
- This candidate has passed offline tests. Live RF decoding still needs a physical TD-H9 check.

## H9 Toolbox Firmware v0.1.9

- Hold **7** on the radio screen to open the factory Spectrum. Press **Back** to return to the radio.
- **SAT PASS → ISS-TV** tracks the SSTV downlink with Doppler correction and defaults to VFO A. Use a separate Robot 36 decoder for the received audio.

## H9 Toolbox Firmware v0.1.8

- **Menu** opens the built-in Toolbox menu immediately after a fresh
  firmware install. App Manager can add optional apps later. [#11](https://github.com/melidosian/h9toolbox/issues/11)

- **Radio Settings → Radio → 900TX** enables experimental 902–928 MHz
  transmit in Ham or unlocked mode. The setting defaults to Off and
  saves across power cycles.
- Enter a 33 cm frequency from the home-screen VFO or Channel Settings
  with 900TX enabled. Quick Change supports splits within the band.
- With 900TX Off, a 33 cm transmit request exits before the RF chip is
  switched to transmit mode.

## H9 Toolbox Firmware v0.1.7

### Quick Change

- Hold **Back** from the channel screen to open Quick Change, even with
  Monitor on or the squelch set to 0. Hold **#** to start scanning and
  hold **\*** to lock or unlock the keypad.
- Use **1–9** for Power, Squelch, Tone, Scan Resume, Monitor or VFO TX
  frequency, VOX, Dual Watch, Width and Brightness. Press **0** for
  Radio Settings.
- Brightness cycles and updates on the grid. Squelch can be raised from
  level 0 while the receiver is open.

### Toolbox menu

- Press **Menu** on the channel screen to open Toolbox. The unified menu
  brings together radio settings, channel editing and APRS.
- The Type-C TD-H9 release includes the optional on-radio APRS modem
  update and a matching App Manager catalog.

### Channel Settings and scrolling

- Open **Channel Settings** to pick a memory directly from **001–199**.
  The list uses the Toolbox menu colors and shows long channel names
  when available. Scrolling redraws just the channel rows.
- Frequencies display at least three decimal places and keep up to five
  fractional digits. Enter **14223** and press **Menu** to save **142.230 MHz**.
- A tap of **Up** or **Down** moves one item. Hold for half a second to
  repeat, then keep holding to scroll faster. The same behavior applies
  across Toolbox menus and the APRS, GPS and satellite apps.

### APRS app v1.0

- The six-message on-radio inbox and outbox now survive power cycles in a
  guarded two-sector resource-flash journal. Outgoing messages retain their
  packet ID and ACK state. Other stations' messages no longer evict them.
- Messages distinguish incoming and outgoing traffic. Outgoing messages show
  SENT until an ACK or REJ from the recipient is heard; the detail shows
  NO ACK YET, ACK RECEIVED or REJECTED.
- The mailbox refuses writes when the game directory claims either sector,
  the sector contains foreign data, or the saved callsign differs. The Messages
  screen reports when storage is unavailable. A first interrupted write can
  resume for the same callsign; later writes preserve the previous commit.
- The game uploader and firmware S2 service reserve the six-sector voice tail
  starting at 0x3FA000 for the mailbox, settings, VFO recovery and GPS fix.
- Menu on a message detail opens Send addressed to that station. Send remembers a
  draft while switching APRS screens, and focuses the message field when a
  recipient is already selected. Send from Map uses its highlighted station.
- The matching App Manager catalog includes the hidden mailbox worker.
- Station notes, messages and send previews wrap at word boundaries on the
  radio's narrow screen.

## H9 Toolbox Firmware v0.1.5

### Firmware and installer

- The Type-C TD-H9 browser installer checks and stages the APRS modem
  upgrade while installing H9 Toolbox Firmware. It verifies the stage
  before writing the main firmware and preserves occupied staging space.
- Optional **Step 5 · Unlock KISS TNC** explains how to unplug USB, start
  the radio with **PTT + 7**, and finish the modem update from the keypad.
  The updater validates the image and checks the modem's version reply
  after flashing. **V1.0.15X** identifies the patched APRS modem.
- The KISS firmware passes 15-byte AX.25 control frames through Bluetooth
  and preserves received data bytes with value `0xFF`.
- App Manager can connect over USB-C as an experimental option.
  The APRS Beacon app can keep Smart Beacon active when returning to
  the radio with **Back**.
- Earlier Toolbox packages are recognized for backup and upgrade.
  Restoring the main firmware leaves channels, settings, and the
  separate APRS modem firmware in place.

### Packet software

- **Step 5** includes a downloadable bridge ZIP with setup instructions.
  The Python bridge connects to the H9 over Bluetooth and serves plain
  KISS TCP on `127.0.0.1:8100`.
- Pat and Paracon can use the bridge's built-in AX.25 and AGWPE endpoint
  on `127.0.0.1:8000`, radio port **0**. The Pat launcher starts the bridge
  and Pat directly.
- The bridge defaults to receive-only mode. `--allow-tx` enables RF
  transmission, and the terminal shows live AX.25 RX and TX.

### Validation

- A Type-C bench radio completed the unplugged modem flash and still
  showed **V1.0.15X** in APRS Info after reboot.
- Pat completed secure login and uploaded one test message over the air
  through KC9GMW-12 with the built-in AX.25 bridge. Pat moved the
  message to Sent. Inbox loopback delivery remains unconfirmed.
- The Pat and Paracon client libraries exchanged data through a simulated
  radio. The browser installation flow also passed simulation, including
  stage verification, an occupied staging slot, and main firmware restore.
  The exact browser package still needs a physical install check.

See the [firmware build changelog](firmware-research/module-loader/CHANGELOG.md)
and [bridge setup guide](firmware-research/kiss-tnc/host/README.md).
