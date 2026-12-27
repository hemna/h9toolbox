# Design: set the operating frequency over BLE

Date: 2026-12-05
Status: implemented, host-tested, **not yet flashed or run on a radio**

## Intent

Let a phone app set the TD-H9's operating frequency over Bluetooth, the way
Ferrite firmware lets an app QSY a Radtel RT-950 Pro: an APRS client finds a
repeater, sends one frame, and the radio is on that frequency with the right
offset and tone. The user is someone running H9 Toolbox Firmware with an APRS
client on their phone; the why is not typing six digits, a shift and a tone
while mobile, which is where wrong-channel mistakes come from.

## What exists today

- **BLE bridge** (`firmware-research/module-loader/ble-kiss/`): KISS service;
  `stream.c` decodes and filters frames, `native.c` dispatches them from
  `poll()`, which runs from the my_app loop hook (`h9_ble_tick`), and replies
  are queued as KISS frames on the notify characteristic.
- **H9 OPS compatibility** (`ops_protocol.c`): command `0x06` SetHardware
  carries `H9`-prefixed ops (radio info, watchdog, PIN setup, one-shot
  unlock). Host-tested.
- **A complete save path already exists on the radio**: the menu's scanner
  result save (`menu-replacement/radio_scan.c`, `save_result`) writes the
  per-side VFO record in partition 4 (`0x1950` A / `0x1960` B, 16 bytes: RX
  at +0, TX at +4, RX tone at +8, TX tone at +10, offset direction in byte 14
  bits 0-1), then clears mode bits 0-1 of `0xCA2`/`0xCA3` to force that side
  to VFO mode, verifying each write and rolling back on failure. Host-tested
  only.
- **The live retune sequence is hardware-proven** by the satellite tracker
  (`modules/satpass/satauto.c`): band byte `+0x10CD`, working copy `+0x1BC`,
  retune `0x01E595B6`, redraw `0x01E53306(0)`, persistence through
  `0x01E56038` + `0x01E50128` so PTT keeps the new frequency.
- **No live frequency command exists** in stock or in H9 OPS P2
  (Deadly447/H9-OPS reads channel frequencies; it does not set them).

The safe composition is the record write (which carries TX, offset and both
tones) followed by a stock refresh, not a hand-written RAM update.

## Approach

Add KISS command `0x0F`, **Toolbox Control**, with two ops. Own namespace, so
no invented H9 OPS op and no collision with a future H9 OPS addition.

Alternatives rejected: an op inside `SetHardware` (borrows another project's
protocol); a second BLE service (relocated ATT table has no room); writing a
scratch memory channel and pointing the VFO at it (a channel-image sector
erase per change, a channel slot burned, display refresh missed in 1 of 4
hardware attempts).

Two transport changes are required, not one: `input_limit()` in `stream.c`
returns 0 for unknown commands, so a `0x0F` frame is dropped before parsing,
and `h9_kiss_stream_send()` only allows DATA and SetHardware. Both gain a case
for `0x0F`.

## Protocol

KISS frames: `C0`, command `0x0F`, payload, `C0`. Frequencies are 4-byte
little-endian BCD in 10 Hz units, `FF FF FF FF` for none. Tones are the
radio's own 2-byte encoding: CTCSS as BCD tenths of a hertz (`0x0670` =
67.0 Hz) or DCS with the flag bits (`0x8023` = D023N, `0xC023` = D023R),
`FF FF` for none. Direction: 0 simplex, 1 minus, 2 plus.

| Op | Request | Reply |
|---|---|---|
| `0x01` GET | `side` (0 A, 1 B, `FF` selected) | `0F 81 side rx[4] tx[4] rxtone[2] txtone[2] dir offset[4]` |
| `0x02` SET | `side rx[4] tx[4] rxtone[2] txtone[2] dir offset[4]` (18 B) | `0F 82 result` |

An empty TX field (`FF FF FF FF`) means simplex: the radio stores TX = RX and
direction 0. `result`: `00` applied, `81` bad side, `82` bad frequency (not
BCD, outside 18-600 MHz, not a multiple of 10 Hz), `83` bad tone, `84` bad
direction or offset, `85` locked, `86` write or verify failed, `87` satellite
tracker armed, `88` transmitting.

A SET reply carries only its result code, never a record: echoing the request
back on a refusal would let a client read a rejected frequency as if the radio
had stored it. A client that wants the stored values follows with a GET. Tone
`00 00` is accepted as the other spelling of "none" and stored as `FF FF`.

`83` covers the tone's family and range, not the radio's exact code list: a
CTCSS code must be BCD tenths of a hertz between 50.0 and 300.0, a DCS code
three octal digits with its normal or inverted flag bit. A code inside those
bounds that the radio cannot generate is written, read back and applied
silently. Checking the full list would need the radio's tone tables, about
300 bytes of a code window whose fit is not yet verified, and the client's
own lists already carry only supported codes.

A GET of a side whose record holds no frequency answers frequency zero rather
than staying silent; a GET whose side byte is not 0, 1 or `FF` is dropped like
any other malformed frame.

`86` is an addition to the table in the earlier revision of this document: a
partition write that fails, or whose read-back differs, now has its own code
instead of a generic error, because the client's retry decision depends on
telling "the radio refused" from "the write did not land".

## Applying a SET

From `poll()` in the my_app hook, never from the BLE callback:

1. Read the side and compare the six values already stored. If they match, reply
   `00` without touching flash: a client that re-sends its state must not cost
   an erase.
2. Read the 16-byte side record; write RX, TX, both tones and byte 14's
   direction bits 0-1; write the offset word to partition 4 `0xCB0 + 4*side`
   when the direction is not simplex (the layout `aprs_send.c:107` already
   reads).
3. Verify by reading back; on mismatch restore the original and reply `86`. If
   the record cannot be restored, leave the side in VFO mode so the mode byte
   and the record still agree.
4. Clear mode bits 0-1 of `0xCA2`/`0xCA3` so the side is in VFO mode and the
   change takes effect from the radio's ordinary channel screen. The mode byte
   is only written when it still says channel mode.
5. Call `0x01E58E3E(0)` (full RF refresh) so stock reloads both VFOs from the
   saved records and retunes, then `0x01E53306(0)` to redraw the rows.

A reply that cannot be queued is not retried by re-running the command: the
caller waits for a free reply slot before running a control frame, so a full
outgoing queue can never turn one SET into a loop of flash writes.

This gives repeater QSY (RX, TX, offset, CTCSS/DCS) in one op with no RAM
fields written by hand.

## Code size

The module links at app+`0xA3000`, where stock stored the GMRS manual QR
image: the unified menu draws its own lossless copies of the manual images, so
the 8,616-byte range `0xA3000`-`0xA51A8` is free, and the S2 resource service
starts at the upper bound. The menu still calls the module's old entry table at
`0xA5510`, `0xA5514` and `0xA5518`, so each slot keeps a four-byte jump to the
new entry at `0xA3000`, `0xA3004` and `0xA3008`. The original window was 5,168
bytes and the build without this command already used 5,132 of it.

The 1,472-byte modem staging block at `0xA6940`-`0xA6F00` stays a fixed
reservation: the build zeroes it for the on-radio modem updater and reports
`ble_kiss.modem_spill` as `0xa6940`/1,472, which is what `combine_rc4.py`
checks before staging the modem image. Staging the Full and Ham base pairs
reconstructed the same modem image in both, the RC15 image
`fe2872db934e7f45965238cf2306f3ccad26a338f7e56fb67291191eaf9e1430`.

## Authorisation

SET follows the existing transmit rule rather than testing `unlocked`
directly (`ops_protocol.c:145`): if no PIN is configured, allow; otherwise
require the H9 OPS unlock. One unlock covers the session and is not consumed
by a SET; disconnect clears it through `h9_ops_link_reset`. GET needs no
unlock. `ops_protocol.c` gains `h9_ops_unlocked()`.

A missing VM record (the stock VM's `-252`) is a confirmed factory default and
leaves SET open. A read error, a short read or a malformed record clears
`pin_ready`, and SET stays locked because it can no longer tell an absent PIN
from a lost one.

The same dispatcher serves the BLE and USB-KISS links. Both accept `0x0F`;
the PIN rules are identical, and USB is physically at the radio.

## Busy and refusals

- During programming mode `h9_ble_att_write()` drops bytes before parsing
  (`native.c:167`), so a SET then gets no reply at all, not an error. The PR
  documents that, and does not add new plumbing for it.
- `h9_ble_menu_poll()` dispatches with `radio_idle = 0`; control frames stay
  in the DATA-only path there, so a SET cannot apply while the module menu is
  open.
- An armed satellite tracker rewrites the VFO and restores the user's
  frequencies at pass end. SET replies `87` while it is armed.
- While the radio is transmitting (`TX_FLAG` set or RF register `0x30` bit 14
  set), SET replies `88` without writing flash or refreshing the RF.
- A running beacon will refuse to transmit after a QSY until it is re-armed
  (`beacon_tx.c` `vfo_refusal` compares the side's TX word with its config).
  Documented, not blocked: the beacon status shows the refusal.

## Non-goals

- No PTT, no packet-transmit changes, no power/SQL/bandwidth edits.
- No RSSI streaming, no channel or settings-image programming.
- No auto-restore of the previous frequency: a QSY sticks, like a dial step.
- No throttle on SET: each one is one partition-4 read-modify-write with
  interrupts off, the same write stock does per dial step. A client that
  sends a slider's worth of SETs will hear the gaps; documented.

## Constraints and risks

1. The record recipe is host-tested, not hardware-tested; the RAM retune
   sequence next to it is hardware-tested. The bench checklist has to prove
   the combination.
2. Partition writes happen while receiving (interrupts off for one sector).
   Stock does this on every dial step; the tracker does it per 400 Hz.
3. DCS tone validation must accept the packed-octal codes `radio_scan.c` and
   `dist/channel.mjs` already enumerate, or every DCS repeater is refused.
4. Offset limits and direction validation prevent an out-of-band transmit.

## Tests

- `ble-kiss/test_control_protocol.c`: GET for one side and the selected side,
  parse, validation (frequency, both tone families, direction, TX/offset
  agreement), empty-TX-means-simplex, PIN gating, read-back echo, every
  refusal code, and a full outgoing queue retried to the same result. Host
  tests only, in the style of `test_ops_protocol.c`.
- `ble-kiss/test_native.c`: the frame through `h9_ble_att_write` into the
  dispatcher with a stubbed partition 4, proving the record fields, the forced
  VFO mode byte, the shift word, the stock refresh and redraw, the tracker
  refusal, the PIN refusal and the rollback after a failed write. It also
  covers each PIN-record state: a missing record applies a SET, a read error
  or a malformed record replies `85`, and a configured record replies `85`
  before the unlock and `00` after.
- `ble-kiss/test_stream.c`: `0x0F` accepted in and out, its limit enforced, and
  an oversized frame rejected as malformed.
- `test_build.py`, the module tests and `node --test test/*.test.mjs` still
  pass.
- A real firmware build and every hardware item below are still outstanding.
  The full bench build links the module at 6,652 bytes in the 8,616-byte
  `0xA3000`-`0xA51A8` region, and a staged modem pair rebuilt the RC15 modem
  image, but nothing has run on a TD-H9.

## Bench checklist

Run after flashing, before merge. None of it has been run yet.

1. GET both sides from the channel screen; each reply matches the displayed
   frequency, offset and tone.
2. SET simplex 146.520 MHz on the selected side; the display and a second GET
   agree, and RX audio is present.
3. SET a repeater with a minus shift and CTCSS; the display shows the shift,
   PTT transmits on the shifted frequency (checked on a second receiver), and
   the tone opens the repeater if one is in range.
4. SET a DCS-coded simplex channel; the tone fields survive a GET.
5. SET across bands (e.g. 2 m to 70 cm); the radio retunes and PTT stays on
   the new band.
6. Power cycle; the frequency, offset and tones are still there.
7. Configure a PIN, disconnect, reconnect: SET replies `85` before unlock and
   `00` after, and the unlock is not consumed by the SET.
8. Arm a satellite pass, then SET: reply `87`, and the pass still tracks.
9. SET while a beacon is armed: the beacon reports its refusal instead of
   transmitting on the old frequency.
10. Send a burst of SETs while receiving; note the audio gaps, which should
    match a dial step's.

## Release and PR

Branch from `dev`, PR to `dev`, no version bump or release promotion here.
The PR states the firmware must be flashed and the checklist run before merge,
and records the result in `resource-flash-log.md` as the repo requires.
