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
2. Turn Bluetooth off in Radio Settings. Tune an FM downlink and open
   **Robot 36**. For ISS Doppler tracking, select the **ISS-TV** pass
   in SAT PASS, open **TRACK**, and press **5**. Refresh the orbital
   elements and use the downlink announced for the current event.
3. Press **1** to check the selected audio input with a receive-only
   1200 Hz tone from the radio's RF chip. **Up/Down** switches between
   direct line input and the radio's **Speaker to mic** path. Use the
   normal speaker volume for the latter.
4. Press **Menu** to listen. Present a Robot 36 FM transmission and
   watch the image fill in. After the image finishes, **Menu** starts
   another capture and **Back** returns to input selection.

The factory retune briefly interrupts receiver audio. The ISS handoff
tunes to the predicted midpoint of an upcoming frame and holds that
frequency during the VIS header and image. Near overhead, a wider FM
filter may tolerate drift better. The decoder does not write images or
channel settings to flash.

The first physical-radio check should verify the on-device tone test,
one complete image from RF, and ordinary receive after exit. The source
and Pi32 firmware build are available for this check. See [audio capture
evidence](AUDIO.md) for the pinned stock routines and input candidates.
