# Tracker Saver

Tracker Saver keeps up to 254 named GPS locations on the radio. It is
listed as **Tracker Saver** in [App Manager](../guide/App-Manager.md) and
appears under **Apps → TRACKSVR** on the RC11 unified menu. You can also
open **Tracker Saver** from Tracker's menu. Install [Tracker](tracker.md)
as well if you want to open Radar with a saved location as its target. [App library](../Apps.md)

## Save a point

Choose a source with **Up** or **Down** and **Menu**.

| Source | Coordinate used |
| --- | --- |
| **Save Track Start** | The first fix in the current Tracker recording. |
| **Save Last Track Fix** | The last position Tracker decoded in this session. |
| **Save Nav Target** | Tracker's current target, such as a point selected in APRS. |
| **Save GPS / Last Fix** | The radio's live GPS fix when valid, otherwise its stored last GPS fix. |
| **Enter Coordinates** | A new point with fields you can fill in manually. |

**POSITION UNAVAILABLE** means the selected source has no usable coordinates.
For a current location, acquire a new fix and check it in [GPS Info](gps.md)
before saving. **Save GPS / Last Fix** can give you the location of a
previous fix if GNSS has lost reception.

On **Edit Waypoint**, open **Name**, **Lat**, or **Lon** with **Menu**.
For the eight-character name, tap a number repeatedly to cycle its letters
and use **`*`** or **`#`** to move between characters. For coordinates, use
**Up** and **Down** to move the cursor and type digits. On the hemisphere
letter, pressing any digit switches between N/S or E/W. Press **Menu** to
accept a field or **Back** to cancel it. Highlight **Save Point** and
press **Menu** to write the waypoint. **POINT SAVED** confirms the write.
[Source selection](../../firmware-research/module-loader/modules/waypoints/waypoints.c)
· [Editor](../../firmware-research/module-loader/modules/waypoints/waypoint_editor.c)

## Browse, edit, and navigate

Open **Saved Points**, choose an entry, and press **Menu** to view it.
From the point detail, **Menu** opens the editor, **5** opens Tracker Radar,
**0** asks you to confirm deletion, and **Back** returns to the list.
**Clear Saved Points** in the main menu clears the new list after you
confirm with **Menu**. A full list shows **WAYPOINT LIST IS FULL** when
you try to add another point. Delete a point you no longer need before
retrying. [Waypoint menus](../../firmware-research/module-loader/modules/waypoints/waypoints.c)

If you previously used the original Tracker Saver, **Original Points**
appears when the app finds usable locations in the original sector.
Open a point and press **Menu** to copy it into the new editor, then choose
**Save Point**. You can browse all 255 original slots and copy chosen
points. Copying leaves the original sector intact, and the new list has
its own 254-point capacity. [RC11 release notes](../../firmware-research/module-loader/releases/0.1.10-rc.11/README.md)

## Persistence and recovery

Saved points survive radio restarts. Tracker Saver writes them to two
dedicated resource-flash sectors, separate from the app bundle and the
old Tracker Saver list. A commit record and CRC distinguish a completed
save. If prompted with **Recover Partial Save?**, **Menu** retries recovery
and **Back** leaves the store alone. **STORAGE IS READ ONLY** can indicate
an older firmware without the required storage guard or a sector that
cannot be claimed. Update the matching firmware and app first. Preserve
the existing storage if the warning persists.
[Waypoint journal](../../firmware-research/module-loader/modules/waypoints/waypoint_store.c)
· [Firmware write guard](../../firmware-research/module-loader/modules/waypoints/waypoint_radio.h)

Tracker Saver is adapted from dkxce's MIT-licensed TDH9Apps.
[Credits and license](../../THIRD_PARTY_NOTICES.md)
