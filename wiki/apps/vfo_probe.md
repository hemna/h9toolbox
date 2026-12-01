# VFO Probe

VFO Probe is a read-only research tool for inspecting TD-H9 tuning fields and the SAT PASS tracker. It shows raw frequencies, candidate RAM locations, and tracker state for use in a report or firmware diagnosis.

## Install and open

In App Manager, add **VFO Probe (research)** and choose **Write to radio**. On current unified firmware, open **Menu → Diagnostics → VFO Probe**. Press **Menu** to cycle through all three pages and **Back** to exit. On **Hits**, press **Up/Down** to move through the results. [App Manager guide](../guide/App-Manager.md)

## Pages

| Page | What it shows |
| --- | --- |
| **Fields** | Live tuning fields from the radio, including the working frequency, other nearby frequency words, and several control bytes. The first green frequency is the working receive frequency. The final line shows the radio's cached GPS fix fields. |
| **Hits** | A scan for aligned RAM words that could be frequencies from 136–174 MHz or 400–520 MHz. The left column is the hexadecimal address and the right column is the interpretation in MHz. The scan stops at 96 hits and shows a plus sign when the limit is reached. |
| **Tracker** | Whether the resident SAT PASS tracker has been armed since power-on. When valid, it shows calls, flags, reported frequencies, and restore counts. The lower lines show live receive/transmit register, squelch, and PF1 fields. |

## Compare VFO A and B

1. Before opening the probe, set VFO A and B to different values, such as **145.800 MHz** and **435.000 MHz**.
2. Select A, open the probe, and write down the working frequency on **Fields**. Press **Menu** to see the matching words on **Hits**.
3. Back out, select B, and repeat. The working value should follow the selected side. Multiple matches are expected because the firmware keeps working copies and other data in RAM.

For a tracking report, record the tracker state, selected VFO, and whether tracking had been started since power-on. **NEVER ARMED SINCE POWER-ON** means no valid tracker state was recorded in this power session. A hit alone does not establish what a memory word controls. The cached GPS fields can also differ from [GPS Info](gps.md), which parses receiver data as it arrives.

The A/B example was exercised on a physical TD-H9. The probe's displayed raw fields are useful for comparing states, and the tool leaves tuning and settings unchanged.

## References

- [Apps overview](../Apps.md)
- [VFO Probe source and register labels](../../firmware-research/module-loader/modules/vfo_probe/vfo_probe.c)
- [Hardware VFO and tracker observations](../../firmware-research/resource-flash-log.md)
- [FM Satellite Passes](sat_pass.md)
