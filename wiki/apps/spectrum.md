# Toolbox Spectrum

Toolbox Spectrum sweeps around a center frequency you enter on the keypad. The graph shows the center, peak and actual sweep limits to five decimal places.

## Install and open

1. With H9 Toolbox Firmware v0.1.10-rc.12 on the radio, connect from the matching [App Manager](https://dev.h9toolbox.com/apps/).
2. Under **Utilities**, find **Toolbox Spectrum**, select **Add**, then **Write to radio**. Wait for **Upload verified**.
3. From the radio's channel screen, press **Menu → Radio Tools → Spectrum**. Holding **7** on the channel screen opens [Factory Spectrum](factory_spectrum.md).

## Sweep and tune

| Action | Control |
| --- | --- |
| Use a new center | Enter three MHz digits and up to five fractional digits, then press **Menu**. For example, enter **14652** for 146.52000 MHz. |
| Cancel a frequency entry | **Back** while entering digits |
| Change the displayed span | **Up** or **Down** while sweeping |
| Listen at the detected peak | **Menu** while sweeping |
| Return to the menu | **Back** while sweeping |

The graph shows the center, first and last sampled frequencies, and peak. The range labels show five decimal places and reflect any clamp at a receive-band edge. A busy radio or invalid receive frequency can prevent the sweep from starting.

Host tests cover keypad entry, sweep bounds, graph labels and radio state restoration. Physical-radio verification is pending. [Issue #14](https://github.com/melidosian/h9toolbox/issues/14)
