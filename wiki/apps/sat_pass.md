# FM Satellite Passes

**SAT PASS** predicts up to five FM satellite passes from your location, plots their paths across the sky, and can tune the TD-H9 for Doppler shift. It uses stored orbital elements and the radio's GNSS data.

## Install and refresh satellite data

1. Add **FM Satellite Passes** in App Manager. Use **Write to radio** to install the full app, including its satellite data. [App Manager guide](../guide/App-Manager.md)
2. To choose satellites or refresh data, open **Info → Satellite settings** from the app card. Tick the satellites you want, choose **Update data and stage** or **Add app with fresh data**, then use **Write to radio**. App Manager fetches the orbital elements from CelesTrak in your browser.
3. Refresh the elements about every week or two. Check the installed data date in App Manager or the **TLE** date on the radio. For an ISS SSTV event, check the announced mode and downlink as well as the orbit data.
4. Enable GNSS on the radio and open **Menu → Radio Tools → SAT PASS**. It needs fresh GPS time and a location. A saved fix can supply the location while the radio obtains time. [GPS Info](gps.md)

## Find and inspect a pass

| Page | Controls and readouts |
| --- | --- |
| **List** | **Up/Down** selects a pass, **Menu** opens the plot, and **Back** leaves. Look for the rise time (**AOS**), maximum elevation, and duration. |
| **Plot** | **Up/Down** changes the pass, **Menu** opens Track, and **Back** returns to List. The plot shows where to point your antenna over the course of the pass. |
| **Track** | **Up/Down** changes the pass, **Menu** opens tracking setup, and **Back** returns to List. The screen shows azimuth, elevation, range, and Doppler-adjusted **LISTEN** and, where applicable, **SEND** frequencies. |

**AOS** is when the satellite rises into view. **LOS** is when it sets. The radio uses its **Time zone** setting for pass times.

## Follow a pass on the radio

From **Track**, press **Menu** to open setup. Press **Down** to swap the listening VFO, **2** to toggle opening squelch during the pass, and **3** to choose whether to track only this pass. Where the satellite has an uplink, **Up** toggles uplink setup and **4** toggles use of the PF1 button as PTT2. Confirm the displayed VFO roles before starting.

Press **Menu** to start tracking from the normal channel screen or **Back** to cancel. **1 Test Now** applies the selected setup immediately at the predicted rise frequencies. During tracking, the status bar shows time to **AOS** or **LOS**. Hold **Back** on the channel screen to end tracking and restore the original VFO, tone, squelch, and PF1 settings.

## Track ISS SSTV

The **ISS-TV** preset uses a receive-only downlink and defaults to VFO A. On firmware and app versions that support the decoder handoff, select **ISS-TV** in List, press **Menu** for Plot, press **Menu** again for Track, and press **5**. If Robot 36 is installed, it opens with the pass's Doppler plan. Press **Menu** in Robot 36 to receive. [Robot 36](robot_36.md)

Support for handing off to an installed on-radio decoder began with v0.1.10-rc.2. Earlier v0.1.9 firmware can follow the ISS-TV downlink for a separate decoder. Use the published preset when its downlink matches the event. You can also tune a different announced downlink directly and open Robot 36 from the radio's Apps menu.

## Troubleshooting and verification

- **WAITING FOR GPS**. Check GNSS, move where the radio has a clear sky view, and open GPS Info to confirm it is reporting time and position.
- **NO PASSES IN 36H**. Check the location, selected satellites, and freshness of the elements. **REINSTALL SAT PASS** indicates unavailable satellite data. Reinstall the full app from App Manager and write it to the radio.
- If power is lost mid-pass, the last tracked frequencies can remain visible. Return to Toolbox after restarting so the available recovery path can restore the original values.
- Host tests compared the orbit and Doppler calculations with a reference propagator. Earlier radio checks exercised the resident tracker's VFO changes. ISS decoder capture and RF validation are documented separately.

## References

- [Apps overview](../Apps.md)
- [Satellite Settings implementation](../../dist/apps/info.mjs)
- [SAT PASS and Doppler tracking source](../../firmware-research/module-loader/modules/satpass/)
- [Release changelog](../../CHANGELOG.md)
- [Satellite availability reports](https://www.amsat.org/status/)
