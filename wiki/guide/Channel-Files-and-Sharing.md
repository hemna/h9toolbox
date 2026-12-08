# Channel files and sharing

Use channel files to move channel lists between radios or edit them in a spreadsheet. Choose settings exports when you also need named radio preferences. Start with a read or saved image in the destination radio's operating mode.

## Choose an export

| Format | Contents | How to open it |
| --- | --- | --- |
| Original or working `.img` | Stock-format channel and settings bytes. The working download includes edits. | **Read & back up → Open .img or JSON** |
| Config JSON | Named populated channels and mapped settings, including supported long names | Read the destination or load its `.img`, then open the JSON |
| Lossless JSON | Raw image bytes and supported metadata, including long names where present | Open the archive directly |
| Channel CSV | Populated channels and their editable options, optionally long names | **Channels → Import channels CSV** |
| Share link | Populated channels, their options, and radio mode | Open in the Programmer for preview and optional import |

Config and lossless JSON can contain APRS callsigns and relay passwords. Choose CSV or a share link to send only channels. [Storage and privacy](../reference/Storage-and-Privacy.md)

## Import or edit a CSV

1. Read a radio or open an image. In **Channels**, choose **Export channels CSV** for a working example.
2. Keep the header and edit rows. Set `radio_mode` to the image's **Normal**, **HAM**, or **GMRS** mode and `channel` to the destination slot. Use one row per slot. Save as comma-separated text.
3. Choose **Import channels CSV** and review the counts. Imported rows merge by slot. Select **Replace all channels** only when you want the import to also clear occupied slots omitted from the file.
4. Confirm replacement or removal when prompted, check RX/TX frequency and tone columns on the resulting list, then continue to **Write changes**.

Use `action=set` for a channel or `action=clear` to remove a specific slot. Frequencies use MHz. Boolean values accept `true/false`, `yes/no`, `on/off`, or `1/0`. Tone types are `off`, `ctcss`, `dcs`, and `raw`. Raw tones represent existing values and can only be preserved on their original channel. Separate columns store DCS polarity. Export adds an apostrophe before spreadsheet formula-like channel names and import reverses that escaping. Older channel-only JSON lists can also be imported. [CSV schema and validation](../../dist/channels-csv.mjs)

For repeater listings, copy values into the exported CSV's columns and fill in the destination slots, RX and TX, mode, and tones before importing. The current Programmer accepts its CSV format and older Toolbox channel lists.

## Share a channel list

1. Open or read the working image and go to **Channels → Share channels**.
2. Use **Copy link** and send the entire URL. It carries the currently populated working channels, including long names where present.
3. The recipient can preview before connecting. To import, they open a working image in the same mode, choose **Import shared channels**, and confirm any occupied slots to replace. Changes reach the radio only in **Write changes**.

Self-contained links use `/programmer/?share=1#c=…`. The fragment carries the encoded channels and works on either compatible host with no backend. A configured short-link service uses `/programmer/?share=1#id=…`, with the ID and decryption key separated by a dot. It requires a shared Worker configuration and namespace to work across hosts. The Worker stores ciphertext for 30 days. If the configured service cannot create a short link, the Programmer falls back to a self-contained link. Both forms are readable by anyone with the full link. [Link implementation](../../dist/channel-share.mjs) · [Optional service](../../services/channel-share/README.md)

## Load the U.S. GMRS preset

Open the [GMRS preset](https://h9toolbox.com/programmer/?preset=gmrs) and preview the 30 rows. Connect a radio or open a working image in GMRS mode. Choose **Import shared channels**, review conflicts, and write the changes as usual.

- Slots 1–22 hold the standard simplex channels, including slots 8–14 with equal RX and TX.
- Slots 23–30 use the channel 15–22 outputs with a +5 MHz transmit offset.
- The initial rows use narrow FM and have tones off. Set the repeater's required tone when you know it. Follow the rules that apply to your radio and use.

The preset link is built into the Programmer and requires no short-link service. [Preset source](../../dist/gmrs-preset.mjs) · [U.S. GMRS channels](https://www.ecfr.gov/current/title-47/chapter-I/subchapter-D/part-95/subpart-E/section-95.1763)

[Channel programmer](Channel-Programmer.md) · [Wiki home](../Home.md)
