# H9 Toolbox Firmware v0.1.10-rc.2

The installer pairs the main firmware with its matching far image. The
App Manager catalog includes **Robot 36** and the SAT PASS update.

- Use **Robot 36** to decode an FM SSTV downlink on the H9 display.
- In **SAT PASS**, select an **ISS-TV** pass and press **5** on the
  **Track** screen to open Robot 36 with Doppler tracking.
- Use the **1** tone test to check the selected audio input. The
  PA1 direct audio connection needs verification on a physical radio.
  The **Speaker to mic** option uses the H9 speaker and microphone.
- See the [Robot 36 operating instructions](../../modules/robot36/README.md)
  for setup and controls.

The decoder passed offline sample and display-row tests. Live RF image
capture and normal receive after closing the app still need testing on
a physical H9.

Run `sha256sum -c SHA256SUMS` to verify these files.
