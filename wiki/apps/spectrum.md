# Toolbox Spectrum

This is the optional local test module for the two Spectrum enhancements tracked in [issue #14](https://github.com/melidosian/h9toolbox/issues/14). The RC11 catalog described in the [app library](../Apps.md) does not distribute it. [Factory Spectrum](factory_spectrum.md) is available on the unified firmware by holding **7** from the channel screen.

## Load a matching test module

Use the Spectrum `.h9mod` built from the issue #14 source with a compatible Toolbox firmware. In App Manager, open **Advanced: install list and files → Add from file…**, choose the module, then select **Write to radio**. After verification, open **Menu → Radio Tools → Spectrum** on the radio. [App Manager](../guide/App-Manager.md)

## Sweep and tune

| Action | Control |
| --- | --- |
| Use a new center | Enter three MHz digits and up to five fractional digits, then press **Menu**. For example, enter **14652** for 146.52000 MHz. |
| Cancel a frequency entry | **Back** while entering digits |
| Change the displayed span | **Up** or **Down** while sweeping |
| Listen at the detected peak | **Menu** while sweeping |
| Return to the menu | **Back** while sweeping |

The graph shows the center, first and last sampled frequencies, and peak. The range labels show five decimal places and reflect any clamp at a receive-band edge. A busy radio or invalid receive frequency can prevent the sweep from starting.

This page describes local test commit `57baef1`. Host tests covered keypad entry, bounds, label fitting, and scan behavior. Physical-radio verification remains pending. [App library](../Apps.md)
