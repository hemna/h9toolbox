# Boot Logo

Change the image your TD-H9 displays at startup. The tool converts the image on your computer and shows a preview sized for the radio’s 160 × 128 display.

## Connect the radio

Use desktop Chrome or Edge with H9 Toolbox Firmware installed on the radio. Start the radio normally before connecting.

- **Boot Logo page.** Turn on the radio’s Bluetooth programming mode, select **Connect Bluetooth**, and choose your TD-H9. The page reads the current logo when it connects. [Open Boot Logo](https://h9toolbox.com/boot-logo/)
- **App Manager.** Select **Connect Bluetooth**, or use **Connect USB-C** with a data cable while the radio shows its normal channel screen. USB-C support is experimental. In the **Boot logo** panel, select **Read current logo**. [Open App Manager](https://h9toolbox.com/apps/) · [App Manager guide](App-Manager.md)

## Choose and write an image

1. Select **Save current logo (.bin)** and keep the downloaded file. It contains the exact image currently stored on the radio.
2. In the image picker, choose a PNG, JPG, or a saved logo `.bin`. Review **New logo** before writing. For a picture file, adjust the fit and conversion settings if needed.
3. Select **Write logo to radio** in the logo panel. The tool checks and rewrites the logo sectors that differ, then reads back the full logo to verify it.
4. After verification, turn the radio off and back on to see the new startup image.

| Setting | Effect |
| --- | --- |
| **Whole image, bars around it** | Fits the entire picture while keeping its proportions. This is the default. |
| **Fill the screen, crop edges** | Keeps the picture’s proportions and crops any parts outside the screen. |
| **Stretch to fill** | Fills the screen by scaling the width and height independently. |
| **Background** | Sets the color behind the picture and in the bars. The default is black. |
| **Smooth gradients** | Dithers colors to reduce visible bands in photos and gradients. |
| **Sharp pixels** | Uses crisp scaling for pixel art. |

## Restore or finish a logo write

To restore a previous logo, connect, read and save the current logo, choose the earlier `.bin`, and select **Write logo to radio**. A logo backup is 40,960 bytes and preserves the original pixel colors. Keep the original backup when you save later versions.

**Stop after this sector** finishes the current sector before stopping. The startup image may then contain parts of both pictures. Select **Write logo to radio** again to finish, or choose your saved `.bin` to restore. After a disconnect or error, reconnect and **Read current logo** before trying again.

The logo is stored in its own area of the radio’s resource flash. Firmware updates and a return to stock keep the logo. Restore the saved image while H9 Toolbox Firmware is still running if you want the old picture before returning to stock. On a radio with the optional **Bootscreen** app installed, open **Menu → Radio Tools → Bootscreen** to preview the stored picture, then press any key to leave.

[Back to Apps](../Apps.md) · [Boot logo tool source](https://github.com/melidosian/h9toolbox/blob/c65557410233b227a31057808365328e227c3274/dist/boot-logo/logo-tool.mjs)
