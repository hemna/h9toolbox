# GPS Info

GPS Info shows the data the TD-H9's GNSS receiver reports. The four pages cover position, satellite geometry, signal levels, and time. Use it to check your Maidenhead grid or confirm that the radio is receiving GNSS data before starting APRS beaconing or satellite tracking.

## Install and open

Add **GPS Info** in App Manager and choose **Write to radio**. On current unified firmware, enable **Menu → Radio Settings → GNSS → GNSS** and open **Menu → Radio Tools → GPS**. Give the receiver a clear view of the sky while it acquires a fix. [App Manager guide](../guide/App-Manager.md)

Press **Menu** or **Down** to advance, **Up** to go back one page, and **Back** to return to Toolbox.

On firmware v0.1.10-rc.12, open **Menu → Radio Settings → GNSS → Speed unit**, press **Menu**, select **MPH** with **Up** or **Down**, and press **Menu** to save. Reopen **Radio Tools → GPS** with GPS Info v0.4-dev to see speed in miles per hour. **Distance unit** offers kilometers, nautical miles, and statute miles. The fixed-position editor lists latitude and its north/south direction first, followed by longitude and its east/west direction.

## Pages and readouts

| Page | What to look for |
| --- | --- |
| **Position** | Latitude and longitude, Maidenhead grid, altitude, speed, course, satellites used and in view, horizontal dilution of precision (HDOP), and fix quality. Course comes from the GNSS data and is useful while moving. |
| **Sky** | Satellites in view plotted by azimuth and elevation. North is at the top and overhead is in the center. Color indicates the signal strength reported by the receiver. |
| **Signals** | One bar per satellite, colored by constellation. The key identifies GPS, GLONASS, Galileo, and BeiDou. |
| **Info** | UTC time and date, local time using the radio's **Time zone** setting, last saved position if available, counts for RMC, GGA and GSV sentences, and the age of the most recent RMC sentence. |

## Check a missing fix

- **NO POSITION YET** with rising sentence counts means the receiver is reporting data. Wait for a valid fix and look at **Sky** or **Signals** to see how many satellites are visible.
- A **SAVED** location is the last fix recorded in radio storage. The Position page shows a fix seen by this session. Use the saved location as a reference when the current position is unavailable.
- If local time is off by whole hours, check **Menu → Radio Settings → GNSS → Time zone**. The Info page also shows UTC for comparison.

GPS Info is read-only. The firmware records a last fix in the background when that service is available. The research log records an on-radio check in which GPS Info and SAT PASS obtained a fix. The GPS parser also has host tests.

## Related guides and references

- [APRS](aprs.md)
- [FM Satellite Passes](sat_pass.md)
- [Apps overview](../Apps.md)
- [GPS Info source and readouts](../../firmware-research/module-loader/modules/gps/gps.c)
- [Receiver and validation research log](../../firmware-research/resource-flash-log.md)
