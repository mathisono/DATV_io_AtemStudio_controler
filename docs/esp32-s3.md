# W6CX ESP32-S3 / W5500 setup

Use **Waveshare ESP32-S3-POE-ETH-8DI-8DO** (WROOM-1U-N16R8) with
`esp32-s3-w5500`. One image does either job. No USB-to-UART adapter
or onboard Arduino sketch is needed for this path. Check the exact model:
the small ESP32-S3-ETH and the relay variants are not this pin profile.

| Boot selection | Who controls the ATEM? | Where is the dashboard? |
| --- | --- | --- |
| Leave IN7 and IN8 open (default) | Mint; the S3 only answers USB input queries | Mint, port 8080 |
| Leave IN7 open and assert IN8 before reset | S3 over UDP 9910 or [UART2 GVG100](s3-rs422.md) | S3 Ethernet address, port 80 |

Use a maintained switch on **field input IN8**, not a short across bare GPIO.
The selector expects IN7 HIGH and IN8 LOW **at the MCU** after 100 ms settling
and throughout 20 samples at 5 ms intervals. Any other reading selects USB.
Leave IN7 unused as the open reference. Verify the selector on the bench;
a stuck active input can select standalone at reset. Settings and credentials
are separate on each host. Stop Mint before switching to standalone. Changing
the switch or disconnecting USB does not change roles while powered; **reset
or power-up samples again**. Both controllers start with Auto paused.

Select **Setup → ATEM control** for Ethernet or [direct RS-422](s3-rs422.md).
The same build supports both. Direct uses IO1 TX and RXD GPIO44 RX with
an isolated 3.3 V converter. The LAN still serves the dashboard.

## Power and contacts

- [Waveshare specifications](https://www.waveshare.com/product/arduino/boards-kits/esp32-s3-poe-eth-8di-8do.htm)
  and [board pin map](https://docs.waveshare.com/ESP32-S3-POE-ETH-8DI-8DO):
  USB-C takes **5 V / 1 A**; the supply screw terminal takes **7–36 V**.
  PoE is another option. Check the host port's power budget and use a data
  cable. Keep the [USB-OTG power-output jumper](https://docs.waveshare.com/ESP32-S3-POE-ETH-8DI-8DO/Instructions-For-Use)
  **off** when connected to a computer.
- **5–36 V applies to the eight isolated digital input terminals.** This
  is not a 5 V logic threshold guarantee for arbitrary TTL signals. Check
  voltage under load and available drive current. Raw S3 GPIO is 3.3 V
  logic ([Espressif: 3.6 V limit, section 5.3.4](https://docs.espressif.com/projects/esp-faq/en/latest/esp-faq-en-master.pdf)).
  Never apply 5 V to raw GPIO or the native USB data pins.
- The [ProView 7000 relay](receivers/proview-7000-commissioning.md) is a dry
  contact. Follow the board revision's passive input diagram for IN and common;
  for a powered loop use the matching active input diagram and one field
  supply. USB power alone does not establish a field voltage across a contact.
  Do not parallel sensing supplies. Measure lock, loss, receiver off
  and cable removal separately. LOW is the initial asserted setting; change
  each receiver's polarity only after observing the actual truth table.
- Keep transmitter PTT disconnected through [OUT1 bench checks](w6cx.md).
  Standalone W6CX can use OUT1. USB mode releases P0 on boot and cannot arm
  it. OUT2–8 are not assigned by the controller.

| Signal | Terminal / chip signal | S3 GPIO |
| --- | --- | --- |
| Receivers 1–6 → SDI 2–7, in order | IN1–IN6 | 4, 5, 6, 7, 8, 9 |
| Open guard / standalone selector | IN7 / IN8 | 10 / 11 |
| W5500 interrupt, MOSI, MISO, clock, CS, reset | INT, MOSI, MISO, SCLK, CS, RST | 12, 13, 14, 15, 16, 39 |
| Native USB Serial/JTAG | D− / D+ | 19 / 20 |

For a custom carrier, reproduce this map with protected, active-low inputs
and idle-high bias on the MCU side. Keep GPIO19/20 for USB. HDMI 1 stays
with the Raspberry Pi. Inputs 8–9 are spare. Reserve SDI 10 for the ATEM’s manual SDI Multi View loopback.

## Flash once

From the repo root with Python 3.12 in a virtual environment:

```sh
python -m pip install platformio==6.1.19
pio run -e esp32-s3-w5500
pio run -e esp32-s3-w5500 -t upload --upload-port /dev/ttyACM0
```

Substitute the observed port. If necessary, hold BOOT, tap RESET, release
BOOT, then upload. Reset again after upload. The pinned pioarduino platform
provides Arduino ESP32 3.3.9 and the [W5500 SPI Ethernet driver](https://github.com/espressif/arduino-esp32/tree/3.3.9/libraries/Ethernet/examples/ETH_W5500_Arduino_SPI).
The USB CDC device may re-enumerate. Close serial monitors before testing Mint.

## Test USB input mode first

1. Open IN7 and IN8, reset, and identify the S3 by unplug/replug using
   `ls -l /dev/serial/by-id/` (or `by-path`). Distinguish it from the onboard
   Leonardo and any ATEM RS-422 adapter. Stop the Mint service before probing.
2. With the switcher off air, test each contact one at a time. Example:

```sh
python3 linux/gpio_probe.py --esp32-s3-usb --device /dev/ttyACM0 --seconds 30
```

   Only the corresponding IN label should change. With all six HIGH expect
   mask 63; pulling IN1 LOW gives 62, IN2 alone gives 61, IN6 alone gives 31.
   The S3 returns [Q1/S1 snapshots](lattepanda.md#arduino-snapshot-protocol-and-failure-behavior)
   after a 20 ms change filter. It starts no networking or switcher session.
3. Follow [Mint setup](lattepanda.md) to build the Linux core and initialize
   a configuration. Set `serialDevice` to the stable S3 link and `atemIp` to
   the switcher. Run alongside Blackmagic ATEM Software Control:

```sh
python3 linux/controller.py --config config.local.json --esp32-s3-usb --monitor-only
```

   Check GPIO diagnostics, Program, Preview and DSK feedback at
   `http://127.0.0.1:8080/`. Verify USB loss marks inputs unknown and prevents
   Auto. With independent power the S3 must remain in USB mode. Reconnect,
   confirm fresh readings and remove `--monitor-only` only when ready for
   off-air control tests. For systemd use `DATV_ESP32_S3_USB=1` in
   `/etc/default/datv-atem`.

## Test standalone mode

1. Stop Mint control. Connect W5500 and ATEM to the control LAN with DHCP
   available to the S3. Assert IN8 only, then reset. No Wi-Fi fallback.
2. Open the USB serial monitor at 115200 and send `?` for the Ethernet
   address and local admin password. If the IP is `0.0.0.0` check link and
   DHCP, then send `?` again. No computer is needed after setup.
3. Open `http://<S3-IP>/`, sign in as `admin` and enter the ATEM IPv4
   address. Check each receiver indication and actual picture. Test manual
   Program, MIX, DSK 1 and DSK 2, then link loss/recovery and power cycling.
   Confirm a restart is paused before explicitly choosing **Resume Auto**.

Hardware commissioning is still required. Simulated tests do not establish
field polarity, USB power margin, physical link reliability or video lock.
