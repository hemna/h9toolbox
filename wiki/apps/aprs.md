# APRS

Use the TD-H9 keypad to browse stations, plot their positions, and exchange short APRS messages. The app also displays beacon scheduler status. This guide covers the APRS app in the matching H9 Toolbox Firmware v0.1.10-rc.11 catalog.

## Install and configure

1. In App Manager, read the apps from your radio. Select **Add** or **Update** on the **APRS** card and choose **Write to radio**. The card installs the related screens and mailbox worker together. [App Manager guide](../guide/App-Manager.md)
2. On the channel screen, tune or select your local APRS frequency on the VFO you intend to use.
3. Open **Menu → APRS → APRS Settings**. For transmit, enable **APRS** and enter your callsign and SSID. Tune for the packet activity in your area and use the appropriate amateur operating mode and privileges.
4. Set **APRS RX channel** and **APRS TX channel** under **Menu → APRS → APRS relay & routing**. In the app, **A** or **B** selects that receive side and **Off** leaves the current side selected. The TX setting offers **A locked**, **B locked**, **A auto**, **B auto**, and **A + B**. Check the actual TX channel in Send before transmitting, especially when A and B are on different frequencies.

## Stations, map, and navigation

Open **Menu → APRS → Stations & Status → Stations**. The app opens the receiver's audio path to the modem and mutes the speaker while listening. The page tabs use **1** for List, **2** for Map, **3** for Messages, **4** for Send, and **5** for Beacon Status.

- In **List**, press **Up/Down** to select a station and **Menu** to view its details. From **Station Info**, press **Menu** to compose to that station.
- In **Map**, use **Up/Down** to change zoom and **Menu** to select the next station with a position. Press **4** to address a message to the selected station.
- With Tracker installed, press **6 NAV** in **Station Info** or **Map** for a station with a known position. This opens Tracker's radar for that station. Press **Back** to reach Tracker's menu, then **Back** again to return to APRS.
- **RX** counts packets seen by the app. **GPS OK**, **NO FIX**, and **NO GPS** distinguish whether the app has a fix and whether it has seen GPS data. Stations can be heard without GPS. Position-based distance, bearing, and mapping depend on having the relevant positions.

## Send, read, and reply

Open **Menu → APRS → Messages → New Message** or press **4** from the station list. **Inbox**, **Sent**, and **Drafts** are also available under **Messages**.

1. Select **TO** and enter the recipient's callsign and optional SSID. Select **MSG** to enter the message.
2. Tap a number repeatedly to cycle its letters, as on older phone keypads. **0** includes a space. **Back** deletes a character while editing and **Menu** leaves the field.
3. Select **Review Send**. Check the recipient, text, and the **TX** line, then press **Menu** to request transmission. RC11 displays the transmit channel name and frequency, scrolls longer names, and resolves the route again before sending. If the route changes, review it again.
4. In **Inbox** or **Sent**, select a message with **Up/Down** and press **Menu** to read it. On the detail page, **Menu** opens a reply with the other station filled in.

**TX REQUESTED** and **SENT** show that the app handed the request to the radio. **ACK** or **REJ** appears only after the corresponding reply is heard. The mailbox retains up to six recent messages and reply states across power cycles when storage is available. A draft survives switching between APRS screens during the same power session.

## Beaconing

In **Menu → APRS → APRS Beacon → Beacon Type**, choose **Off**, **Timed**, **PTT**, or **Smart**. **Timed** and **PTT** use the radio's native triggers. **Smart** uses the resident scheduler and adapts to movement. Set the interval and symbol as appropriate, return to the normal channel screen, and allow time for a fresh GPS fix. **Beacon Status** shows the configured transmit VFO and the number of packets submitted to the modem. Set the type to **Off** when you want to stop automatic beacons. **APRS Mute** is in **APRS Settings**.

## Troubleshooting

- **NO STATIONS HEARD YET**. Check the receive frequency and selected APRS RX side. [APRS Monitor](aprs_monitor.md) can show whether decoded packets are reaching the radio's software.
- **APRS TX ROUTE UNREADY** or **TX ROUTE CHANGED**. Check the APRS TX channel setting and the selected VFO or memory. Open **Review Send** again and confirm the resulting frequency.
- **MAILBOX USED BY GAME** or **MAILBOX NOT SAVED**. The matching firmware and free reserved storage are required for persistence. Record the message elsewhere if the screen reports unavailable storage.
- RC11 permits built-in messages and beacons beyond 2 m when the radio's stock transmit checks allow the selected frequency. Host tests exercised 70 cm routing. The release notes record on-air verification as pending.

## References

- [Apps overview](../Apps.md)
- [APRS module source](../../firmware-research/module-loader/modules/aprs/)
- [On-radio menu and APRS setting details](../../firmware-research/module-loader/menu-replacement/README.md)
- [RC11 release and verification notes](../../firmware-research/module-loader/releases/0.1.10-rc.11/README.md)
