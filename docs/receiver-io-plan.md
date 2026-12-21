# W6CX receiver I/O and PTT plan

**Bench software available; board revision still needs verification.** Mint
can use [ESP32-S3 USB](esp32-s3.md), the original Arduino input sketch or [FT232H with optional Arduino PTT
watchdog](ft232h.md). The ESP32 builds read their own GPIO. No build automatically
keys a transmitter.

## Receiver inputs

Use one input path at a time. Keep the Pi on HDMI 1. Each receiver needs
a separate contact for the decoded service on its SDI input.

| Receiver | ATEM SDI | Mint + Arduino | Olimex ESP32 GPIO | FT232H option |
| --- | --- | --- | --- | --- |
| 1 | 2 | D4 | 4 | C1 |
| 2 | 3 | D5 | 13 | C2 |
| 3 | 4 | D6 | 14 | C3 |
| 4 | 5 | D7 | 32 | C4 |
| 5 | 6 | D8 | 33 | C5 if independent |
| 6 | 7 | D9 | 36 | C6 if independent |

- **Mint with Trevor's board:** read contacts over USB using an FT232H GPIO
  driver instead of the Arduino serial protocol. Mint retains ATEM control,
  the dashboard and routing decisions. Keep the existing Arduino input firmware
  as an alternative for racks without the board.
- **Standalone ESP32:** keep direct, protected 3.3 V inputs and Ethernet control.
  Use a separate dry-contact harness or isolated outputs. Do not tie the
  board's 5 V sensing circuit to ESP32 GPIO or parallel two sensing supplies.
  See [Olimex wiring](hardware.md) and the [Wi-Fi bench pin map](../README.md#standalone-esp32-option).
- **Four versus six:** the PDF shows only J1–J4. The PCB legend also lists four
  multichannel alarms. Confirm that two can monitor receivers 5 and 6 independently,
  or add two contact inputs. A shared fault relay cannot identify two feeds.
  Until verified, disable unmapped routes. Reserve C7 and FT232H D4 for expansion.

## Changes to check with Trevor before fabrication

1. Compare the current KiCad schematic, PCB and BOM. Move multichannel alarm 4
   from C8 to **FT232H D4** if free. C8/C9 are not general software GPIO.
   Correct the C4 legend (receiver 4) and verify continuity to J4.
   [Adafruit pin functions](https://learn.adafruit.com/adafruit-ft232h-breakout?view=all)
   · [Available GPIO](https://learn.adafruit.com/circuitpython-on-any-computer-with-ft232h/pinouts)
2. Verify the receiver model before making cables. On the [7000 DE-9](receivers/proview-7000-commissioning.md),
   use relay 1 COM 6 / NO 2; the guide marks 1 and 9 unused. Do not rely
   on the NC jumper position. The [7100 HD-15](receivers/harmonic-proview-7100.md)
   uses COM 1 / NO 11 for relay 1. Check alarm polarity under lock, signal loss,
   receiver power loss and cable removal. Contact closure alone does not prove video.
3. Rework Q1 as a [low-side switch](https://www.ti.com/lit/an/slpa021/slpa021.pdf#page=7)
   specified for 3.3 V gate drive and the K1 coil current. For a verified 5 V coil,
   connect the coil to +5 V and the drain, ground the source, retain the gate
   pulldown and place D10 across the coil with cathode at +5 V. Check D9/R11
   polarity and current. Resolve the 5 A PCB vs 10 A drawing against K1, J6
   and the copper before marking a rating.

## ESP32-S3 and custom boards

The [dual-role S3 firmware and wiring guide](esp32-s3.md) targets Waveshare
ESP32-S3-POE-ETH-8DI-8DO. IN1–IN6 map to receivers 1–6 in either role. A
compatible custom board must preserve the pin assignments and input bias.

**For a new PCB use an ESP32-S3 module with native USB CDC and a W5500 SPI
Ethernet controller. Omit the FT232H.** The existing Olimex and Wi-Fi builds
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
  maintain both request and permit. PTT stays disabled on the current ESP32
  builds. Verify any custom hardware against the S3 commissioning steps.

For Trevor's existing board follow the [contact and permit tests](ft232h.md).
