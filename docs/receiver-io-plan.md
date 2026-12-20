# W6CX receiver I/O and PTT plan

**Proposed board revision, not a wiring release.** The current Mint driver reads
the onboard Arduino. The ESP32 builds read their own GPIO. Neither firmware
keys the transmitter. The FT232H driver and PTT interlock are future work.

## Receiver inputs

Use one input path at a time. Keep the Pi on HDMI 1. Each receiver needs
a separate contact for the decoded service on its SDI input.

| Receiver | ATEM SDI | Mint + Arduino today | Olimex ESP32 GPIO today | Proposed FT232H |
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

## Bench order

1. **Inputs first.** Leave EXT PTT disconnected. Test the Arduino path in [monitor only](lattepanda.md#debug-with-atem-software-control)
   with Blackmagic controlling the switcher. Repeat after adding the FT232H
   driver. It must identify each physical pin, preserve per-input polarity and
   filtering, and report stale USB data as unknown.
   Verify every contact against its SDI picture. Unplug USB:
   routing must pause without a fallback take and require explicit rearming.
2. **PTT separately.** Treat C0 as a request only. Add a normally open hardware
   permit in series with K1, supervised by separate onboard Arduino firmware.
   Require a fresh host heartbeat, an explicit transmit request and a local
   maximum key time. No permit on boot, reset, monitor only or loss of host.
   A stuck C0 must not hold PTT on. Test with a meter or dummy load, including
   a frozen process and both USB connections removed individually. Require
   a fresh arm after a fault. Leave PTT disabled on the ESP32 until it has
   an equivalent independent cutoff.
