# Sea Fight

Find and sink the opposing fleet on a 10 × 10 grid. Play against the radio or use Radio Link to play against another TD-H9.

## Open the game

In App Manager, add **Sea Fight** from **Games** and select **Write to radio**. On the radio, press **Menu** from the channel screen and open **Games → SEAFIGHT**. [App Manager guide](../guide/App-Manager.md)

## Play a game

1. Press **1** or **Menu** for **PLAY VS CPU**, or **2** for **RADIO LINK**. Local play starts with a generated fleet and needs no APRS setup.
2. **HOME FLEET** on the left shows your ships. Aim on the right grid with **2**, **4**, **6**, and **8**. **5** also moves the cursor down. Before any shot, press **#** to rearrange your fleet.
3. Press **0** to fire. A hit lets you shoot again. A miss hands the turn over. The first player to hit every opposing ship square wins.
4. Press **Back** to leave, including on the result screen.

## Radio Link

1. Install **Sea Fight** on both radios. In **Menu → APRS → APRS Settings**, set a valid, distinct station ID on each radio using your licensed callsign and, where needed, different SSIDs.
2. Tune both radios to the same suitable amateur simplex frequency, with no repeater offset. Under **Menu → APRS → APRS relay & routing**, ensure both **APRS RX channel** and **APRS TX channel** use that frequency. If you tune it on side **A**, choose **A** for RX and **A locked** for TX.
3. Open **RADIO LINK** on both radios. Press **Up** to host on one and **Down** to join on the other. Enter the same two-digit room number on both.
4. Press **Menu** to review. Verify the APRS station ID and transmit frequency, then press **Menu** to begin. The host shoots first. If **NO REPLY! 0:RETRY** appears, press **0** to resend the pending shot.

Radio Link sends direct APRS packets over RF. Use a frequency you are authorized to transmit on. If setup reports **CHECK APRS CALL/RX/TX** or **TX UNAVAILABLE**, press **Back** and check the APRS station ID, channel selections, and transmit route. The link has passed offline protocol checks. Two-radio validation is pending.

[Back to Apps](../Apps.md) · [Game source](https://github.com/melidosian/h9toolbox/tree/c65557410233b227a31057808365328e227c3274/firmware-research/module-loader/modules/sea_fight)
