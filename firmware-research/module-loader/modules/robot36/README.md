# Robot 36 on the TD-H9

Robot 36 reads the stock audio ADC at 16 kHz, validates the Robot 36 VIS
header, and draws a 160 × 120 color image directly on the H9 display.
The radio owns the receiver while the app is listening. Back stops capture
and restores the radio.

## Bench use

1. Load the matching firmware and far image together. In App Manager,
   use **Read from radio**, then **Add from file** for `robot_36.h9mod`.
   To add the ISS handoff to an installed SAT PASS, also add
   `sat_track.h9mod`. A matching whole bundle is available for an empty
   app slot.
2. Set **Radio Settings → Bluetooth → Bluetooth extended mode** to
   **Off**. Tune an FM downlink and open
   **Robot 36**. For ISS Doppler tracking, select the **ISS-TV** pass
   in SAT PASS, open **TRACK**, and press **5**. Refresh the orbital
   elements and use the downlink announced for the current event.
3. Press **1** to check the selected audio input with a receive-only
   1200 Hz tone from the radio's RF chip. **Up/Down** switches between
   direct line input and the radio's **Speaker to mic** path. Use the
   normal speaker volume for the latter. The test reports ADC startup or
   sampling failures separately. When it measures PCM, it shows the
   estimated frequency and peak sample level.
4. Press **Menu** to listen. Present a Robot 36 FM transmission and
   watch the image fill in. After the image finishes, **Menu** starts
   another capture and **Back** returns to input selection.
5. The app automatically saves full frames and the decoded rows of an
   interrupted frame. **Back** during reception stops and saves those rows.
   From input selection, press **2** to view saved images, **Up/Down** to
   browse them, and **Back** to return. The gallery labels interrupted
   captures **Partial** and leaves the missing rows blank.

The factory retune briefly interrupts receiver audio. The ISS handoff
tunes to the predicted midpoint of an upcoming frame and holds that
frequency during the VIS header and image. Near overhead, a wider FM
filter may tolerate drift better.

The storage reservation holds six 160 × 120 RGB565 images, including
partial captures. Captures use erased slots and preserve saved images
when the slots fill up. After sudden power loss, the gallery recovers
complete rows from the last consecutive verified pages. A row waiting
in RAM at power loss may be lost.

The first physical-radio check should verify the on-device tone test,
complete and interrupted images from RF, that both reopen after a power
cycle, and ordinary receive after exit. See [audio capture evidence](AUDIO.md)
for the pinned stock routines and input candidates.
