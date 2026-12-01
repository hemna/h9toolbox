# Robot 36

Robot 36 decodes Robot 36 SSTV from an FM signal and draws a 160 × 120 color image on the TD-H9. The radio uses its receiver and audio input directly, so a computer is unnecessary during capture.

## Install and receive

1. Use H9 Toolbox Firmware with Robot 36 audio support and add **Robot 36** from the matching App Manager catalog. Choose **Write to radio** after selecting it. To use automatic ISS Doppler handoff, install or update **FM Satellite Passes** from the same catalog. [App Manager guide](../guide/App-Manager.md)
2. Turn off **Menu → Radio Settings → Bluetooth → Bluetooth extended mode**. Tune the announced FM downlink on the channel screen, then open **Menu → Apps → Robot 36**.
3. Press **Up/Down** to choose **Direct Audio Input** or **Speaker to Mic**. For Speaker to Mic, use the radio's regular speaker volume.
4. Press **1 Test Audio** to check the selected input. The test uses a local 1200 Hz tone and shows the measured frequency and peak level when samples arrive.
5. Press **Menu** to listen. Start before the SSTV header if you can. The decoder looks for the mode header and draws rows as they arrive. Press **Back** to stop. After a complete image or a reported capture result, press **Menu** to capture again or **Back** to return to input selection.

## Receive from the ISS

In **Menu → Radio Tools → SAT PASS**, select the **ISS-TV** pass, advance from **List** to **Plot** to **Track** with **Menu**, then press **5** to open Robot 36 with the pass's Doppler plan. Press **Menu** to listen. Update the orbital data and check the event's mode and downlink first. [FM Satellite Passes](sat_pass.md)

While waiting for a header, the radio retunes to the predicted frequency near the midpoint of a frame. Once it begins decoding the header or image, it holds that frequency so retunes do not break the incoming signal. On a fast overhead pass, a wider FM filter may help tolerate the remaining drift.

## Saved images

On builds with gallery support, the setup screen shows **2 Images**. Press **2** to open the gallery, **Up/Down** to browse, and **Back** to return.

- The app saves complete images automatically when storage is available. Back during reception can save the rows received so far. The gallery marks those captures **Partial** and leaves missing rows blank.
- The storage area holds six images, including partials. The app preserves saved images when the slots fill and can still show new captures during reception.
- After a sudden power loss, the gallery can recover verified rows. A row still waiting to be written may be lost.

## Troubleshooting and validation

| Message or symptom | What to check |
| --- | --- |
| **UPDATE H9 FIRMWARE** | The installed firmware lacks the receiver service required by this app. Install the matching firmware and app. |
| **SELECT AN FM CHANNEL** | Return to the channel screen and select a supported FM downlink, or start from the matching ISS-TV Track screen. |
| **BT EXTENDED MODE ON** or **ADC BUSY** | Set Bluetooth extended mode to Off and retry **1 Test Audio**. The receiver and audio capture need to be available. |
| **NO ADC SAMPLES**, **AUDIO LEVEL TOO LOW**, or **1200 HZ TONE NOT FOUND** | Try the other audio input and rerun the tone test. For Speaker to Mic, check speaker volume. |
| **SIGNAL LOST** or a partial image | Try listening before the next header and check the announced Robot 36 mode, FM frequency, and signal quality. |
| **IMAGE NOT SAVED** | Check for gallery support and available reserved storage. A decoded image can appear on-screen even if the save fails. |

The host decoder tests cover Robot 36 audio and rendering. The current release documentation records complete on-air capture and RF verification on the physical TD-H9 as pending. The direct audio path is a candidate input, so use the local tone test to check your individual radio.

## References

- [Apps overview](../Apps.md)
- [Robot 36 bench guide](../../firmware-research/module-loader/modules/robot36/README.md)
- [Audio input and capture evidence](../../firmware-research/module-loader/modules/robot36/AUDIO.md)
- [Radio-side app, controls, and error messages](../../firmware-research/module-loader/modules/robot36/robot36_app.c)
