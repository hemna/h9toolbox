# KISS and packet radio

H9 Toolbox Firmware v0.1.10-rc.11 lets a phone or computer use the USB-C TD-H9 as a 1200 bit/s AX.25 packet radio. Its native KISS connection runs over Bluetooth LE or the radio's USB-C serial port. The matching desktop bridge also provides local KISS TCP and AGWPE for clients such as Paracon and Pat.

The on-radio APRS app reads stations, sends short messages, and displays beacon status from the keypad. KISS carries AX.25 frames between the radio and a client that handles the packet protocol. Both use the same modem and half-duplex RF channel. In **Menu → APRS → APRS Settings**, enable **APRS**. Set the intended RX and TX sides under **APRS relay & routing** and tune the selected channel before starting. Return to the normal channel screen for KISS transmit. [APRS app](../apps/aprs.md)

## Install the main firmware and update the modem

The main firmware provides the KISS connections. A separate APRS modem runs the over-the-air decoder and encoder. Its V1.0.15X update accepts short 15-byte AX.25 bodies with a valid FCS and preserves received bytes with the value `0xFF`.

1. In the H9 Toolbox installer, include **APRS modem updater** and verify the main firmware installation. The installer reports whether it staged the separate update. If **APRS Info** already shows **V1.0.15X**, you can skip the keypad update. [Firmware installer](Firmware-Installer.md)
2. Unplug USB and power off. Hold **PTT + 7** while turning the radio on, then release the keys at **APRS Update**.
3. Press **Menu** once and wait for **APRS STAGE READY**. Press **Menu** again to write the modem or **Back** to leave the ready screen. Leave the radio on until it shows **APRS BOOT VERIFIED**.
4. Power cycle normally. In **Menu → APRS → Stations & Status → APRS Info**, look for **V1.0.15X**. [On-radio modem updater](../../firmware-research/on-radio-aprs/README.md#run-on-the-radio)

If the keypad stage is unavailable, check that the main firmware includes the modem updater and that the installer reported staging success. The installer preserves occupied staging space.

## Connect directly over Bluetooth LE

1. Enable Bluetooth on the radio. Close App Manager, channel programming tools, and any other connection to the radio before pairing from a packet client.
2. In a compatible phone or computer client, select the TD-H9 using the **Mobilinkd/aprs.fi BLE KISS** profile. In **H9 OPS** on Android, connect to the radio from the app. The H9 OPS protocol can also read radio and connection status. [H9 OPS source](https://github.com/Deadly447/H9-OPS)
3. To set a packet transmit PIN from H9 OPS, open **Menu → APRS → APRS Settings**, select **APRS Mute**, and confirm it with **Menu**. This opens a 60-second setup window. Send the new PIN from the phone inside that window. The firmware accepts four to eight printable non-space characters. A configured PIN authorizes each outgoing BLE frame individually. Receiving packets remains available. [PIN protocol](../../firmware-research/module-loader/ble-kiss/ops_protocol.c)

For a client that asks for full UUIDs, these are the service and characteristics used by RC11. Subscribe to the notify characteristic and send a KISS stream on port **0**.

| Role | UUID |
| --- | --- |
| Service | `00000001-ba2a-46c9-ae49-01b0961f68bb` |
| Write | `00000002-ba2a-46c9-ae49-01b0961f68bb` |
| Notify | `00000003-ba2a-46c9-ae49-01b0961f68bb` |

The radio's Classic Bluetooth serial service carries its native commands. Use a client's BLE KISS option for packet data. App Manager and channel programming use their own service. [Native Bluetooth profile](../../firmware-research/module-loader/ble_kiss_profile.py)

### Older AF00 firmware

Older Toolbox builds expose **AF00** with **AF01** for KISS writes and **AF02** for raw received AX.25 notifications. Use the matching bridge with `--legacy-af00`. The bridge converts the raw notifications into the KISS stream expected by a TCP client. Legacy transmit needs one complete frame per BLE write.

## Connect over USB-C serial

1. Power on normally and connect a USB-C data cable. Open the radio's serial port in a direct KISS client at **115200 baud**. With the bridge, install PySerial and start it with `--usb-port` and the actual port name.
2. In **Menu → Radio Tools → USB KISS**, press **Menu** to switch it on. Return to the channel screen. Local opt-in authorizes the radio's wired KISS input. The bridge still requires `--allow-tx` to forward outgoing frames.
3. Turn **USB KISS** off or unplug the cable when finished. The radio returns the USB port to programming and starts with USB KISS off after a power cycle.

RC11's RF receive forwarding still checks a stock Bluetooth connection flag before handing packets to either KISS connection. The USB receive test sets that flag in its fixture. With a USB-only session, you may be able to transmit while incoming packets never reach the host. Use native BLE KISS for monitoring if you hit this case. [Native RX forwarding](../../firmware-research/module-loader/ble-kiss/native.c) · [USB test fixture](../../firmware-research/module-loader/ble-kiss/test_native.c)

## Use the desktop bridge, Paracon, or Pat

Download **KISS bridge and README** from the matching installer's restart step. Unzip it, install Python 3.11 or later, and set up the virtual environment and dependencies in the bridge README. Run the examples below with that Python environment from the extracted **H9-KISS-Bridge** folder. [Host setup guide](../../firmware-research/kiss-tnc/host/README.md)

For BLE, scan and copy the identifier shown next to your radio.

```sh
python bridge.py --scan
python bridge.py --device "DEVICE_ID"
```

For USB, substitute the actual port for `COM4`, such as `/dev/cu.usbmodem101` on macOS.

```sh
python -m pip install pyserial
python -m serial.tools.list_ports
python bridge.py --usb-port COM4
```

Keep the bridge running. Connect your program on the same computer.

| Client | Connection | Address and port |
| --- | --- | --- |
| Direct KISS TCP client | KISS TCP | `127.0.0.1:8100`, radio port **0** |
| Paracon or Pat | AGWPE | `127.0.0.1:8000`, radio port **0** |

The bridge starts in receive-only mode. To initiate an RF connection, tune to the packet station, configure your callsign in the client, and restart the bridge with `--allow-tx`. For a configured BLE PIN, add `--radio-pin` to enter the existing PIN at a hidden prompt. Stop a connected KISS TCP session before opening an AGWPE radio connection.

For Pat, install and configure your callsign and Winlink credentials. Stop any earlier bridge, run `pat env`, and use the reported `PAT_CONFIG_PATH`.

```sh
python run_pat.py --device "DEVICE_ID" --pat-config "/path/to/config.json" --gateway GATEWAY-10 --open-browser --allow-tx
```

For USB, replace `--device "DEVICE_ID"` with `--usb-port COM4`. In Pat, choose **Connect** and select the **H9** entry for your gateway. A manually started Pat can use the same AGWPE address and `ax25+agwpe:///GATEWAY-10`. The launcher uses your normal mailbox. A connection can send messages in the Outbox. Use `--mbox PATH` to select a separate mailbox. [Pat setup details](../../firmware-research/kiss-tnc/host/README.md#start-the-bridge-and-pat-together)

## Transport and packet limits

Count the AX.25 addresses, control field, and any protocol and information fields in the raw frame size. The radio handles the FCS. A KISS escape adds one byte for each raw `0xC0` or `0xDB`.

| Limit | RC11 native BLE and USB KISS | Older AF00 |
| --- | --- | --- |
| Raw AX.25 transmit body | 15–329 bytes. A maximum-size frame can contain eight digipeaters and 256 information bytes. | Up to 246 unescaped bytes, subject to the single-write limit. |
| Radio-to-modem transmit burst | 511 bytes including nine modem framing bytes and all escapes. A 329-byte body can have at most 173 escaped bytes. The equivalent complete host KISS frame is at most 505 bytes. | 255 bytes including nine modem framing bytes and all escapes. At most 249 complete host KISS bytes before the BLE write limit. |
| RF receive forwarded to the host | Up to 329 raw bytes, including frames with more escapes than the transmit burst can hold. | AF02 returns raw AX.25 for the bridge to reframe. |
| Transport chunks | RC11 BLE output uses 20-byte notification chunks. The bridge splits BLE writes to fit the link and uses USB serial reads/writes of up to 256 bytes per chunk. The radio can assemble a frame across chunks. | One encoded frame must fit the BLE write. |

The bridge's built-in connected AX.25 engine for AGWPE uses up to **80 information bytes per frame**. This is the engine's setting for clients such as Pat and Paracon. The native KISS limit applies to the complete packet on the radio. [Framing and modem bounds](../../firmware-research/module-loader/ble-kiss/stream.h) · [Bridge implementation](../../firmware-research/kiss-tnc/host/bridge.py) · [Connected AX.25 engine](../../firmware-research/kiss-tnc/host/ax25_link.py)

## Common issues

- **Radio visible but the client cannot find the service.** Close other radio connections. Confirm the installed firmware and choose native BLE KISS for RC11 or AF00 for an older bridge session. If you had USB KISS on, switch it off before using BLE.
- **Receive works but the bridge will not transmit.** Check `--allow-tx`, any BLE PIN, the APRS enable setting, and the TX route. A locked routing choice requires that VFO to be selected. An auto choice can borrow the configured VFO. The firmware guards transmit while the radio is busy, including when there is a received carrier or the radio is in its menu.
- **USB KISS says UNAVAILABLE.** Open the normal serial port with a KISS client or bridge before switching modes and close other USB programming tools. Use normal power-on for serial KISS.
- **Local port 8000 is busy.** Stop the previous bridge or packet server. Use `--agwpe-port 0` if you only need KISS TCP.
- **Small packets work but a larger one fails.** Check the raw size, digipeater path and escape count. Reduce the information length until the complete frame fits. The legacy BLE write can be the binding limit even when the modem would accept the frame.

## Recover the APRS modem

If the keypad updater reports **NO BLOCK ACK** or **NO EXIT ACK**, or **APRS Info** stays on **Querying…** after a normal restart, use the hardware-verified Windows APRS recovery procedure. With USB connected, power on with **PTT + 7** and leave the radio on the stock **APRS Update** screen. Restore the verified stock APRS v1.0.15 image using the linked 38400-baud procedure and check **APRS Info** after a normal power cycle. **PTT + 2** and browser recovery restore the main firmware. The separate modem keeps its existing image during a main firmware rollback. [Windows modem recovery procedure](../../firmware-research/kiss-tnc/README.md#aprs-modem) · [Backup and recovery](Backup-and-Recovery.md)

The keypad modem update was verified on a bench radio, and the earlier AF00 path completed a Winlink upload. The modern BLE and USB paths have host tests for framing, authorization, and transport behavior. The transport release notes list physical BLE, USB, and RF checks as pending.

## Related guides and references

- [Wiki home](../Home.md)
- [Radio controls](Radio-Controls.md)
- [App Manager](App-Manager.md)
- [APRS app](../apps/aprs.md)
- [Packet firmware and transport notes](../../firmware-research/kiss-tnc/README.md)
- [Research and validation log](../../firmware-research/resource-flash-log.md)
