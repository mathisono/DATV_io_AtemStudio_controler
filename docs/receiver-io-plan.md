# W6CX receiver I/O plan

Use the **Waveshare ESP32-S3-POE-ETH-8DI-8DO** as a standalone controller
or as a USB input board for the LattePanda. The onboard Arduino is the
alternative USB reader. Use one controller for automatic routing.

## Receiver inputs

Use one input path at a time. Keep the Pi on HDMI 1. Each receiver needs
a separate contact for the decoded service on its SDI input.

| Receiver | ATEM SDI | Mint + Arduino | Olimex ESP32 GPIO | Waveshare (either role) |
| --- | --- | --- | --- | --- |
| 1 | 2 | D4 | 4 | IN1 |
| 2 | 3 | D5 | 13 | IN2 |
| 3 | 4 | D6 | 14 | IN3 |
| 4 | 5 | D7 | 32 | IN4 |
| 5 | 6 | D8 | 33 | IN5 |
| 6 | 7 | D9 | 36 | IN6 |

- **Mint:** choose the [Arduino input sketch](lattepanda.md) or use the
  [ESP32-S3 USB role](esp32-s3.md). In both cases the six contact states
  reach Mint over USB. Mint hosts the dashboard and talks to the switcher.
- **Standalone ESP32:** keep direct, protected 3.3 V inputs and Ethernet control.
  Use a separate dry-contact harness or isolated outputs. Do not tie the
  board's 5 V sensing circuit to ESP32 GPIO or parallel two sensing supplies.
  See [Olimex wiring](hardware.md) and the [Wi-Fi bench pin map](../README.md#standalone-esp32-option).

For the [7000 DE-9](receivers/proview-7000-commissioning.md), verify relay 1
COM 6 / NO 2. Do not infer an NC contact from a breakout label. The
[7100 HD-15](receivers/harmonic-proview-7100.md) uses COM 1 / NO 11 for
relay 1. Test lock, signal loss, power loss and cable removal separately.
Check the actual picture on Preview before arming.

The [Arduino permit firmware](../firmware/lattepanda-watchdog) is an
independent bench target. It does not read receiver contacts. Only the standalone
Waveshare implements [the W6CX OUT1 watchdog](w6cx.md).

## ESP32-S3 and custom boards

The [dual-role S3 firmware and wiring guide](esp32-s3.md) targets Waveshare
ESP32-S3-POE-ETH-8DI-8DO. IN1–IN6 map to receivers 1–6 in either role. A
compatible custom board must preserve the pin assignments and input bias.

**For a new PCB use an ESP32-S3 module with native USB CDC and a W5500 SPI
Ethernet controller.** The existing Olimex and Wi-Fi builds
are for classic ESP32 boards. They are not S3 firmware images.
[Espressif USB CDC](https://docs.espressif.com/projects/esp-idf/en/v5.0/esp32s3/api-reference/peripherals/usb_device.html)
· [W5500 support](https://docs.espressif.com/projects/esp-idf/en/v5.5.5/esp32s3/api-reference/kconfig-reference.html#config-eth-spi-ethernet-w5500)

- Fit six protected 3.3 V contact inputs plus two selector inputs, buffered indicators
  and USB-C data to the native USB peripheral. Reserve Ethernet SPI, IRQ and
  reset pins. Verify boot states and avoid backfeeding USB from station power.
- Use a physical mode selector sampled at boot. **Standalone:** ESP32 owns
  ATEM control over wired Ethernet, serves the dashboard and reads contacts.
  **USB:** Mint owns ATEM control; ESP32 only answers [Q1/S1 snapshot requests](lattepanda.md#arduino-snapshot-protocol-and-failure-behavior).
  Never take over automatically on USB disconnect.
- Keep an independent, normally off hardware cutoff. A stalled ESP32 must not
  maintain both request and permit. OUT1 is a request, not a separate physical cutoff. Verify any custom hardware against the S3 commissioning steps.
