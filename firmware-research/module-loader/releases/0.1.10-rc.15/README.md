# H9 Toolbox Firmware v0.1.10-rc.15

After sending a packet over Bluetooth LE or USB KISS, RC15 gives the modem up to two seconds to hear the reply on the configured APRS receive channel. During that window the receiver stays awake and the speaker continues to follow the user's squelch setting. All eight installer profiles include this behavior. To check your installed options, update **About** to v1.5 through the matching App Manager.

Issue [#22](https://github.com/melidosian/h9toolbox/issues/22) tracks missed replies after transmit. To check the change on a TD-H9, compare RC14 and RC15 with the same modem firmware, radio settings and reply source. Try squelch 4, then repeat with squelch open as a control. Record whether the first reply reaches the KISS client and whether the speaker stays quiet between packets. Reception and battery impact still need on-radio measurements.

Follow the [rebuild instructions](../0.1.10-rc.11/README.md#rebuild-the-firmware-pairs) with `release=0.1.10-rc.15`. The package hashes for all eight pairs are in [builds.json](builds.json).
