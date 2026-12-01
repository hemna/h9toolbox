# Storage and privacy

## Where radio data lives

| Area | Examples | Access and recovery |
| --- | --- | --- |
| Main CPU flash | Protected boot, main radio firmware, settings VM, far Toolbox code | The installer verifies and changes managed firmware sectors. Exact `.h9hid` export covers the managed regions. |
| Radio configuration | 199 memory slots and mapped settings in the clone image | The Programmer reads and writes channel/settings data with a verified baseline. |
| 16 MiB resource flash | Voice and fonts, app modules, boot logo, Toolbox saved data, channel long-name storage | App Manager, Boot Logo and on-radio tools use guarded locations. |
| Separate APRS modem | Factory modem firmware or V1.0.15X | The optional APRS updater and the modem recovery procedure operate on this component. |

The app bundle has 124 KiB of flash storage and apps run one at a time in an 8 KiB RAM slot. The resource flash also contains separately managed areas for such features as Robot 36 images, waypoints, the last GPS fix, and Doom assets. Consult the handbook before writing to a resource area in a development build. [TD-H9 handbook](../../firmware-research/TD-H9-HANDBOOK.md) · [Architecture](../development/Architecture.md)

## What to keep private

Keep radio backups and probe captures outside Git. A Programmer `.img` or lossless archive can contain your original channels, location-related settings, callsign, or relay information. A config JSON can contain personal settings including callsigns and relay passwords. App data and screen captures can reveal station or waypoint information. The handbook uses the ignored `private/downloads/` area for local files.

- Use [Channel files and sharing](../guide/Channel-Files-and-Sharing.md) for a channel-only exchange. Anyone with the complete link can view the included channels.
- Keep exact firmware archives grouped by radio and date so you can choose the correct restore point. The browser supports compatible main-only and main/far formats. [Backup and recovery](../guide/Backup-and-Recovery.md)
- Save a lossless programmer archive if you need long names. The stock `.img` format carries the short names and clone bytes. [Channel programmer](../guide/Channel-Programmer.md)

## Website and optional service

The Programmer works on local browser data. The production website tag enables Google Analytics page views and interaction events on `h9toolbox.com`. The Programmer's channel-share page suppresses that tag. The source uses no radio fingerprint or firmware-version census. [Analytics source](../../dist/analytics.js) · [Programmer privacy help](../../dist/programmer/index.html)

Self-contained share links encode the channel list into their URL fragment. Optional short links use AES-GCM in the browser. The configured Worker receives ciphertext and retains it for 30 days. The URL fragment carries the key, so forwarding the whole URL shares access. See the service's configuration and retention details before operating your own endpoint. [Channel share service](../../services/channel-share/README.md)

[Backup and recovery](../guide/Backup-and-Recovery.md) · [Wiki home](../Home.md)
