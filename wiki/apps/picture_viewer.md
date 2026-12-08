# DKXCEPIC

DKXCEPIC is a read-only gallery for images already on the radio. It can show compatible older `DKXCEPI` image packs, captures saved by Robot 36, and the current boot logo. Older catalog listings may call it **Picture Viewer**. [App catalog](../../firmware-research/module-loader/modules/catalog.json)

## Open and browse

1. Install **DKXCEPIC** with the matching [App Manager](../guide/App-Manager.md) catalog.
2. Press **Menu** on the channel screen and open **Radio Tools → DKXCEPIC**.
3. Use **Up** and **Down** to browse. **Back** returns to Toolbox.

The viewer starts at the first available image and wraps around. It shows compatible pack images first, then saved Robot 36 slots in slot order, then the boot logo. If the logo is the only available image, the direction keys have no other image to show. [App source](../../firmware-research/module-loader/modules/picture_viewer/picture_viewer.c)

## Image sources and status

| Source | What you see |
| --- | --- |
| Robot 36 | A 160 × 120 capture and a status line with its slot number. **PARTIAL SSTV** means the viewer reached the end of the saved rows before the frame was complete. |
| Compatible DKXCEPI pack | Full-screen 160 × 128 images. The app checks the pack header and the flash allocation before opening it. |
| Boot logo | The startup bitmap at 160 × 128, without the Bootscreen exit overlay. |

**READ FAILED** means the reader could not read the next Robot 36 row. The previously displayed rows remain visible. Use **Up** or **Down** to try another image. If there are no Robot 36 entries, verify that the capture app has a saved slot and that the installed firmware exposes its image-storage service. [Viewer source](../../firmware-research/module-loader/modules/picture_viewer/picture_viewer.c) · [Robot 36 storage interface](../../firmware-research/module-loader/resident-service/sstv_store.h)

The app hides a legacy pack when its flash range overlaps a game allocation or when it cannot verify that directory. This can include an unfinished game upload. Legacy packs are browsed in place. [Pack checks](../../firmware-research/module-loader/modules/picture_viewer/picture_viewer.c)

[App library](../Apps.md) · [Robot 36](robot_36.md) · [Bootscreen](bootscreen.md) · [Upstream TDH9Apps project](https://github.com/dkxce/TDH9Apps)
