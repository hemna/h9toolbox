# APRS Monitor

APRS Monitor is a receive-only diagnostic that shows decoded packets and GPS text arriving from the radio's modem. Use it to check whether the modem is passing data to the radio. For station details, maps, and messaging, use the [APRS app](aprs.md).

## Install and open

In App Manager, add **APRS Monitor (probe)** and choose **Write to radio**. On current unified firmware, open **Menu → Diagnostics → APRS Monitor**. Tune the radio to the intended APRS receive channel before opening the monitor. Press **Back** to return to Toolbox. [App Manager guide](../guide/App-Manager.md)

## Read the display

| Label | Meaning |
| --- | --- |
| **WRITE** | Where the modem's incoming serial data is being written in the radio's circular buffer. |
| **READ** | How far the monitor has read. Matching indices mean the monitor has caught up at that instant. The indices wrap as new data arrives. |
| **PKT** | Count of decoded AX.25 packets displayed by this session. |
| **GPS** | Count of completed GPS text sentences the monitor has seen. |
| **?** | Count of other modem commands and malformed packets. |
| Station rows | Last four packets shown newest first, with the source callsign and a short text excerpt. |
| Bottom row | Beginning of the most recent GPS text sentence, when available. |

## Diagnose a quiet channel

1. Open the monitor while listening to a channel with known APRS traffic. Compare **PKT** before and after a packet you expect the modem to decode.
2. If **GPS** rises while **PKT** stays flat, GPS data is reaching the radio. Check the selected receive frequency and wait for a readable packet.
3. If the indices and both counts stay unchanged, the monitor has observed no new modem data. Exit with **Back** and compare with the radio's ordinary receive behavior. This screen cannot determine the cause from a quiet buffer alone.

The monitor reads a shared buffer while it is open. Its four displayed entries and counters reset each time you launch it. Excerpts are limited to 26 characters and nonprinting bytes appear as dots.

## References

- [Apps overview](../Apps.md)
- [APRS Monitor implementation and modem framing](../../firmware-research/module-loader/modules/aprs_monitor/aprs_monitor.c)
- [Matching RC11 App Manager catalog](../../firmware-research/module-loader/releases/0.1.10-rc.11/apps/catalog.json)
