# Factory Spectrum

Factory Spectrum shows relative signal level over a swept frequency range on the TD-H9. The unified menu restores access to the factory sweep and connects its **Back** action to the radio's channel screen. This feature is part of the main firmware. [Radio menu notes](../../firmware-research/module-loader/menu-replacement/README.md) · [Factory Spectrum integration](../../firmware-research/module-loader/menu-replacement/radio_menu_patch.py)

## Open and read the sweep

1. Return to the unlocked radio home screen.
2. Hold **7** until the Spectrum opens. This is the **7** key on the radio screen, outside Quick Change.
3. Read the swept range from the lower-left and lower-right frequency labels and watch for peaks. The factory range labels show three decimal places. Try a different starting frequency if the signal is outside the displayed range.
4. Press **Back** to exit to the channel screen.

If holding **7** opens a menu instead, check the firmware build and update to a release with the restored factory shortcut. Use the [Firmware compatibility guide](../reference/Firmware-Compatibility.md) to identify your release. The factory function can open without an App Manager bundle.

The [Toolbox Spectrum test module](spectrum.md) has an alternate UI with explicit five-decimal sweep bounds and editable center frequency.

[Radio controls](../guide/Radio-Controls.md) · [App library](../Apps.md)
