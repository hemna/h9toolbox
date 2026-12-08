# Bootscreen

Bootscreen shows the startup image already saved on your radio. It is a quick way to check how a new logo looks on the display while leaving the radio powered on. [App source](../../firmware-research/module-loader/modules/bootscreen/bootscreen.c)

## Open the preview

1. In [App Manager](../guide/App-Manager.md), select **Bootscreen** and write the app bundle to the radio.
2. From the channel screen, press **Menu** and open **Radio Tools → Bootscreen** on the grouped Toolbox menu.
3. Press any keypad key to return to Toolbox.

The app shows the saved 160 × 128 bitmap at its original size. Its **ANY KEY: EXIT** hint overlays the lower edge of the preview. The startup image stays as it was. [App source](../../firmware-research/module-loader/modules/bootscreen/bootscreen.c)

## Change or restore the logo

Use the separate browser [Boot Logo tool](../guide/Boot-Logo.md) to save the original logo, fit a new image, or write a saved logo back. If Bootscreen still shows the previous image after an attempted change, reconnect the web tool and check that its write and read-back completed. [Boot Logo tool](https://h9toolbox.com/boot-logo/)

For a gallery of saved Robot 36 images and compatible legacy image packs, see [DKXCEPIC](picture_viewer.md).

[App library](../Apps.md) · [Upstream TDH9Apps project](https://github.com/dkxce/TDH9Apps)
