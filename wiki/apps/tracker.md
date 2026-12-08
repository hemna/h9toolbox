# Tracker

Tracker shows your position, distance and bearing to a target, and a map of the
GPS points you record on the radio. Install **Tracker** from the compatible
catalog in [App Manager](../guide/App-Manager.md), then press **Menu** from
the channel screen and open **Apps → Tracker** on the RC11 unified menu.
[App library](../Apps.md)

## Navigate to a position

1. Open **NAVTO → FIXED**. Edit **LAT** and **LON** as decimal degrees.
   In either editor, type the digits, use **Up** or **Down** to move the
   cursor, and press a digit on the hemisphere letter to flip it. Press
   **Menu** to accept each coordinate.
2. Return to TRACKER and open **RADAR**. The north-up dial shows an arrow
   to the target. In split view, **DST** is the distance in kilometers,
   **BRG** is the target bearing, and **HDG** is your GPS course. The two
   arrows represent different measurements. With the 2 km/h heading
   filter on, the course arrow appears when you are moving fast enough.
3. To keep your current position as the target instead, use
   **NAVTO → CURRENT** while you have a live GPS fix. **COPIED** means
   the position became the target for this session. To keep it after a
   restart, name it in [Tracker Saver](waypoints.md).

The matching [APRS](aprs.md) app also hands a station's coordinates to
Tracker. Open a station's **Info** or select a positioned station on the
APRS map, then press **6 NAV**. To navigate to a recorded point, choose it
in Tracker's **POINTS** list and select **NAVIGATE**.
[Tracker target handling](../../firmware-research/module-loader/modules/tracker/tracker.c)
· [Coordinate editor](../../firmware-research/module-loader/modules/tracker/fixed.c)

## Record a track

Start with **NAVTO → START**, or press **Menu** when Radar or Map is idle.
If a previous track is still in memory, starting replaces that track.
Recording needs a fresh GPS fix and runs while the Tracker screens are
open. Press **Menu** in Radar or Map to pause or resume. For a separate
stop action, back out to **NAVTO** and choose **STOP**. The current points
remain available until replaced or cleared. The track is held in RAM and
can be lost when another app runs or the radio restarts. Save positions
you want to keep with [Tracker Saver](waypoints.md).
[Recorder logic](../../firmware-research/module-loader/modules/tracker/trk_core.c)

In **SETTINGS**, **STORE PTS** sets the window to 40, 80, or 100 recent
points. Tracker drops the oldest points when the window fills and keeps
the starting coordinate separately. **STEP MODE DIST** stores a point
after the selected movement threshold, with at least 15 seconds between
points. **STEP MODE TIME** uses the **STEP TIME** interval, 15–3,600
seconds. The distance choices are 10, 25, 50, 100, 200, 300, 400, 500,
1,000, 2,500, and 5,000 meters. **CLEAR LOG** clears the in-memory log.
[Tracker settings](../../firmware-research/module-loader/modules/tracker/setup.c)

## Controls

| Key | Radar and Map |
| --- | --- |
| **Up** or **Down** | Switch between Radar and Map. |
| **5** | Open Points. Select a point with **Menu** to see elapsed time, recorded distance and estimated distance from your position. **SHOW** centers Map on a recorded point. |
| **0** | Toggle full view and a split view with readings. |
| **Menu** | Start, pause, or resume recording. |
| **Back** | Return to the Tracker menu. |
| **`*`** in Radar | Cycle the dial labels between compass, clock, and bearing markings. |
| **`*`** and **`#`** in Map | Change scale. |
| **2**, **4**, **6**, **8** in Map | Pan up, left, right, and down. |

**NO FIX** on **CURRENT** means the app has no fresh position to copy.
Enable the radio's GNSS, move to a location with a clear view of the sky,
and check fix and satellite status in [GPS Info](gps.md). In Radar, gray
coordinates indicate a retained fix and a red target arrow indicates
navigation from a position that is no longer live. The Map plots the track
and targets against a grid.
[Radar](../../firmware-research/module-loader/modules/tracker/radar.c)
· [Map](../../firmware-research/module-loader/modules/tracker/map.c)
· [Points](../../firmware-research/module-loader/modules/tracker/points.c)

Tracker is adapted from dkxce's MIT-licensed TDH9Apps.
[Credits and license](../../THIRD_PARTY_NOTICES.md)
