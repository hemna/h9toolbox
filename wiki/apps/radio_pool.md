# APRS Pool

Clear a shared pool table and sink the black 8-ball last. Play solo on the TD-H9 or alternate shots with a second radio using Radio Link.

## Open the game

In App Manager, add **APRS Pool** from **Games** and select **Write to radio**. On the radio, press **Menu** from the channel screen and open **Games → APRSPOOL**. [App Manager guide](../guide/App-Manager.md)

## Play a game

Press **1** or **Menu** to play locally, or **2** for **RADIO LINK**. Local play needs no APRS setup. Follow the dotted aim line and adjust the power bar before each shot. Pocket all eight colored balls before the black 8-ball. An early 8-ball is a foul. If you scratch, the game returns the cue ball after the other balls stop.

| Key | Action |
| --- | --- |
| **4** and **6** | Turn the aim by five degrees. |
| **1** and **3** | Adjust the aim by one degree. |
| **2** and **8** | Increase or decrease power. |
| **0** | Shoot in either mode. **5** also shoots in local play. |
| **\*** | Pause or resume local play. |
| **Menu** | Rack again after a local result. |
| **#** | Resend your last table update while waiting in Radio Link. |
| **Back** | Leave the game. |

## Radio Link

1. Install **APRS Pool** on both radios. In **Menu → APRS → APRS Settings**, set a valid, distinct station ID on each radio using your licensed callsign and, where needed, different SSIDs.
2. Tune both radios to the same suitable amateur simplex frequency, with no repeater offset. Under **Menu → APRS → APRS relay & routing**, ensure both **APRS RX channel** and **APRS TX channel** use that frequency. If you tune it on side **A**, choose **A** for RX and **A locked** for TX.
3. Open **RADIO LINK** on both radios. Press **Up** to host on one and **Down** to join on the other. Enter the same two-digit room number on both.
4. Press **Menu** to review the APRS station ID and transmit frequency, then press **Menu** to begin. The host shoots first. Each radio sends the new table when its shot ends. When the display says **SHOOT**, it is your turn. If the other radio stays on **WAIT** after your shot, press **#** on your radio to resend the table.

Radio Link sends direct APRS packets over RF. Use a frequency you are authorized to transmit on. If setup reports **CHECK APRS CALL/RX/TX** or **TX UNAVAILABLE**, press **Back** and check the APRS station ID, channel selections, and transmit route. Both radios show the same result when the table is cleared or the 8-ball is pocketed early. The link has passed offline protocol checks. Two-radio validation is pending.

[Back to Apps](../Apps.md) · [Game source](https://github.com/melidosian/h9toolbox/tree/c65557410233b227a31057808365328e227c3274/firmware-research/module-loader/modules/radio_pool)
