# TD-H9 Robot 36 audio capture

The capture backend targets Type-C stock v1.0.38. Its reference
`app.bin` has SHA-256
`11a07bc0b7f23ba809451256004f26e31547f1c251bbbc5f02ef905c968f9cd3`.
Stock CPU addresses are used in the table.

The BR23 audio ADC is separate from the slower SAR ADC used for the
keypad and battery. Its driver at RAM `0x12358` is initialized by
`0x01E44E10`. The stock audio interrupt at `0x01E4388E` checks the
ADC pending and enable flags and calls `0x01E454E0`, which delivers
samples to the driver callbacks as a context pointer, signed 16-bit PCM
pointer and byte count. The rate lookup at `0x01E42B6E` accepts 16 kHz,
as well as 12 kHz and 8 kHz.

| Operation | Line input | Microphone |
| --- | --- | --- |
| Open | `0x01E45218` with mask 8 for PA1 | `0x01E44F54`, stock PC6 microphone pad |
| Set rate | `0x01E4543C` | `0x01E4505E` |
| Set gain | `0x01E45442` | `0x01E44F3A` |
| Set DMA | `0x01E45492` | `0x01E45062` |
| Start | `0x01E454CC` | `0x01E45202` |
| Stop | `0x01E44D42` stops DMA and releases the line reference | `0x01E44D18` stops DMA |

The stock driver inserts and unlinks the interrupt callback through
`0x01E45078` and `0x01E44D5E`. The latter excludes the audio ISR during
removal. The app reserves 8 bytes of runtime state at RAM `0x2B818`.
The stock heap holds two 128-sample DMA buffers and a 1,024-sample ring.
Callbacks copy complete batches and the decoder reads them in the app
task. A dropped batch is reported to the decoder as a discontinuity.

Capture requires Bluetooth off, the audio ADC unclaimed and the selected
pin configured as an input. The microphone option also excludes the
stock capless calibration path. The pinned stock descriptor at RAM
`0x6748` has the capless byte clear. Stop removes the callback, stops DMA and
restores the audio ADC configuration, affected analog bits and selected
GPIO pin controls before releasing the buffers.

PA1 is a candidate direct input. The stock driver configures the PA1
audio channel, but the board trace from the BK4819 AF DAC to that pin is
unverified. PA0 is an output in the hardware log. PB7–PB10 are assigned
to the resource flash. Capture selects only PA1 or the microphone. The alternative uses
the H9's speaker and its stock microphone ADC on the same radio.

The separate APRS controller's PA1 is a different pin on a different
processor. It samples receive audio at about 9,524 samples/s. The
running main-to-modem UART is 115,200 baud, which could carry 8-bit PCM at
that rate. The modem firmware currently sends decoded packets and
provides no PCM stream to this backend.

## Bench verification

- Press 1 in the Robot 36 input picker to route the BK4819's internal
  1200 Hz oscillator to the AF DAC. In direct mode the speaker is
  muted. A measured 1200 Hz tone confirms that the ADC sees the
  chip's AF output. Confirm the result with an on-air Robot 36 frame.
- With direct input unavailable, select microphone and compare a
  known received signal with the radio's internal speaker open.
- Decode one complete image, then exit and confirm normal receive,
  speaker audio, Bluetooth pairing and USB recovery. These tests still
  need a physical H9.

Register names and driver layouts were cross-checked against the
[AC6951C SDK mirror](https://github.com/qqq5127/AC6951/tree/AC6951C).
The stock addresses above came from the TD-H9 image.
