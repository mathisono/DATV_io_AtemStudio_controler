# LattePanda 3 Delta / Linux Mint

This is a second deployment target. The original ESP32 sources, board profiles,
PlatformIO environments and switching behavior remain supported. Both hosts use
the **same** C++ arbitration, Program coordinator and ATEM session engine in `lib/`.
Linux wraps that code in a small shared library and uses Python's standard library
for USB serial, UDP sockets, configuration and HTTP. Linux Mint with Python 3.10+ and a C++17 compiler is the
deployment target; the automated Linux checks do not certify a particular Mint
kernel, USB installation or physical switcher firmware.

## What runs where

The default receiver interface is the onboard Arduino. For [ESP32-S3 USB inputs](esp32-s3.md), skip the Arduino upload,
set `serialDevice` to the S3 and add `--esp32-s3-usb`. Keep other controllers
disarmed while testing Mint.

**Upgrading a previous FT232H installation:** Stop the service and remove
`DATV_FT232H`, `DATV_FT232H_CHANNELS` and `DATV_PTT_WATCHDOG` from its
environment. Remove the corresponding command-line flags. Startup rejects
obsolete settings so a rack cannot silently change input readers. Configure
the new USB device, check all six routes in monitor-only mode, and re-enable
any previously unwired receivers only after verifying their contacts.
Mint does not drive PTT. See [standalone Waveshare PTT](w6cx.md). The independent Arduino
watchdog sketch is for isolated bench work, not receiver input.

| Component | Responsibility |
| --- | --- |
| Onboard ATmega32U4 / LattePanda Leonardo | Six inputs, 20 ms glitch filter, full input snapshots over internal USB CDC |
| Mint service | Input polarity and qualification, routing policies, ATEM control, dashboard, saved settings and logs |
| Mint Network Manager | Ethernet, Wi-Fi, DHCP/static addressing and hostname |
| Existing ESP32 targets | Standalone alternative; do not run two armed controllers against one ATEM |

The Arduino does **not** control ATEM by itself. Automatic switching requires the
Linux process and a working ATEM connection. It does not carry or convert video.
SNMP/XML polling, traps and live modulation reporting are still pending the
ProView firmware/MIB collection described in [the receiver checklist](receivers/proview-next-steps.md).

The existing three routing policies remain rotation, priority and a designated
source after continuous concurrent lock. The five-minute interval defaults to
300 seconds. **This commit does not add a rolling history of separate lock events.**
See [behavior](behavior.md) for exact timer semantics.

## Input firmware and wiring

Use the [ProView 7000 commissioning procedure](receivers/proview-7000-commissioning.md)
for the receiver pinout, contact tests and **Setup → GPIO diagnostics**. The linked
[detailed reference](receivers/proview-7000-reference.md) contains the standalone
`linux/gpio_probe.py` serial test and firmware-specific SNMP capture commands.
The dashboard's QUALIFIED state means qualified GPI, not independently verified video.

The **ATEM 1 M/E Production Studio 4K** uses HDMI input 1 for the Raspberry Pi.
Select HDMI for input 1 in ATEM Software Control. The Pi uses no Arduino pin.

| Receiver alarm | Arduino digital pin | Snapshot bit | Default ATEM SDI |
| --- | --- | --- | --- |
| 1 | D4 | 0 | 2 |
| 2 | D5 | 1 | 3 |
| 3 | D6 | 2 | 4 |
| 4 | D7 | 3 | 5 |
| 5 | D8 | 4 | 6 |
| 6 | D9 | 5 | 7 |

All six pins use `INPUT_PULLUP`. The default application polarity is **LOW =
asserted**, suitable for a verified dry-contact or isolated open-collector
interface pulling the controller pin toward controller ground. Changing logical
polarity in the dashboard does not change the electrical pull-up. Use an
appropriate isolated sensing interface for the ProView relay contacts; verify
the board pin labels, receiver connector revision, contact ratings and complete
healthy/fault/power-off/unplugged truth table before connecting equipment.
Do not assume a closed NC contact proves healthy decoded video. Do not attach a
powered receiver alarm directly to these pins or reuse ESP32 voltage assumptions.

The firmware never configures the six pins as outputs. D0/D1 are not used: the
host connection is the **internal USB serial link**, not the external UART.

Build the ATmega32U4/16 MHz firmware independently of the ESP32 project:

```sh
sudo apt install python3-venv
python3 -m venv .venv
.venv/bin/python -m pip install platformio==6.1.19
.venv/bin/python -m platformio run -d firmware/lattepanda-inputs
```

The PlatformIO environment is a standard Leonardo **compile profile**, pinned to
Atmel AVR 5.1.0. LattePanda documents a vendor-specific Leonardo board definition
and USB identity. For first installation, use the manufacturer's
[LattePanda Leonardo configuration and upload instructions](https://docs.lattepanda.com/content/3rd_delta_edition/drivers_and_software/).
In Arduino IDE, install/select **LattePanda AVR Boards → LattePanda Leonardo**,
create a sketch named `datv_inputs`, and copy the contents of
`firmware/lattepanda-inputs/src/main.cpp` into `datv_inputs.ino`. Copy `include/UsbContacts.h` into the same sketch folder. Select the onboard
USB serial port, compile and upload. A compile check using standard Leonardo is
not a claim that automatic PlatformIO port discovery/upload has been verified
against the factory LattePanda bootloader. Do not change bootloaders or fuses.

Stop the Linux service and close serial monitors before uploading. The firmware
does not wait for a serial monitor at boot. After uploading, identify the
application-mode device again because its USB name may differ from the factory
firmware or bootloader:

```sh
ls -l /dev/serial/by-id/ /dev/serial/by-path/
```

Prefer the unique application-mode `/dev/serial/by-id/...` link; use the observed
internal USB `/dev/serial/by-path/...` link if no unique serial ID is exposed.
Do not assume `/dev/ttyACM0` stays assigned to the onboard controller. Both names
can change when different board definitions/USB descriptors are flashed.

## Run on Mint

From the repository root:

```sh
sudo apt update
sudo apt install build-essential python3
sudo usermod -aG dialout "$USER"
python3 linux/build.py
python3 linux/controller.py --init --config config.local.json
```

Log out and back in after adding your account to `dialout`. Initialization prints
the generated password and creates a mode-0600 config file; it refuses to overwrite
an existing file. Set `serialDevice` in that file to the observed stable link.
Never commit local configuration or credentials. Start:

```sh
python3 linux/controller.py --config config.local.json
```

Open **http://127.0.0.1:8080/** and sign in as `admin` with the generated password.
For Ethernet, enter the ATEM address. For [direct RS-422](serial-control.md),
add `--atem-serial /dev/serial/by-id/REPLACE_WITH_RS422_ADAPTER`; keep the
onboard Arduino on its own port. An ATEM IP is optional for DSK 2. While paused, check the [input map and upgrade notes](../README.md#atem-input-map).
Preview the Pi and each receiver at **1080i59.94**. Verify polarity and actual
Program feedback off air before resuming Auto.
The service defaults to localhost. For a trusted, isolated control LAN, explicitly
bind the LAN address with `--bind <LattePanda-control-LAN-IP>`. HTTP Basic
credentials are not encrypted; use an HTTPS reverse proxy or an SSH tunnel when
accessing across an untrusted network. Do not expose the HTTP service publicly.

The shared dashboard hides ESP32 Wi-Fi/hostname/reboot controls on Linux. Use Mint
to configure networking. Switching settings and password changes apply immediately;
they do not reboot Linux. Restart the service with `systemctl` when required.

## Debug with ATEM Software Control

Use a small Ethernet switch on the bench. Connect all three devices to it
so the laptop and LattePanda each talk directly to the ATEM. No router or
RS-422 cable is needed. Example static addresses on an isolated network:

| Device | Address (mask 255.255.255.0) | Role |
| --- | --- | --- |
| LattePanda / Mint | `192.168.50.1` | Receiver inputs and dashboard |
| ATEM 1 M/E Production Studio 4K | `192.168.50.2` | Switcher Control Ethernet port |
| Windows PC or Mac | `192.168.50.3` | ATEM Setup and ATEM Software Control |

1. Use **ATEM Setup** over USB from the laptop to check the switcher's existing
   IP. Keep it if suitable and adapt the example addresses to match. See the
   [Blackmagic network setup guide](https://documents.blackmagicdesign.com/UserManuals/ATEM_Production_Studio_Switchers_Manual.pdf?_v=1733817610000#page=22).
2. Connect **ATEM Software Control** to the switcher IP. Confirm normal control
   with the LattePanda service stopped. Select HDMI for input 1 and verify the
   Pi and SDI 2–7 in multiview. Keep Program off air during testing.
3. After the Mint build and configuration above, start **one** controller using
   the Ethernet default. Leave `DATV_ATEM_SERIAL` unset. If already installed
   as a service, use the service option below instead of a second process.

```sh
python3 linux/controller.py --config config.local.json --monitor-only --bind 192.168.50.1
```

For the installed service, put `DATV_MONITOR_ONLY=1` and `DATV_BIND=192.168.50.1`
on separate lines in `/etc/default/datv-atem` and run `sudo systemctl restart datv-atem`.
Use this bind address only on the isolated control LAN. To view the dashboard
on Mint alone, omit the bind setting and use `http://127.0.0.1:8080/`.

4. On the laptop, open **http://192.168.50.1:8080/** beside ATEM Software
   Control. Check **MONITOR ONLY**. In **Setup**, enter the same **switcher IP**
   (`192.168.50.2`) and save. Confirm the ATEM link shows Connected.
5. From Blackmagic, select Preview 2, mix from the Pi to 2, then operate DSK 1
   and DSK 2 separately. Compare both buses and key tallies on the dashboard
   against the panel. Check each receiver under **Setup → GPIO diagnostics**.
   A lock should update the dashboard without taking Program.
6. Unplug only the LattePanda's Ethernet cable. The laptop should still control
   the ATEM. Reconnect and verify fresh feedback and **MONITOR ONLY**.

Monitor mode allows local Setup changes and ATEM session acknowledgments.
It blocks switcher commands and arming at the server, even after a settings save
or reconnection. Ordinary **Pause auto** still permits manual switching.

To test our controls, restart without `--monitor-only` or remove
`DATV_MONITOR_ONLY` and restart the service. Confirm **PAUSED**. Test Preview
first and verify it in Blackmagic. Leave **Pause automatic routing when another
controller changes Program** enabled. That option detects unexpected Program
changes, not Preview or keyer operations. Explicitly pause Auto before taking
over from the laptop. Use **Resume auto** only after testing the alarm mapping.

## Start as a service

Build the shared library first, then perform this initial installation from the
repository root (create the `datv` account only if it does not already exist):

```sh
sudo useradd --system --user-group --home-dir /var/lib/datv-atem --no-create-home --groups dialout datv
sudo install -d /opt/datv-atem/build
sudo cp -a linux web /opt/datv-atem/
sudo install -m 0644 build/libdatv.so /opt/datv-atem/build/libdatv.so
sudo install -d -o datv -g datv -m 0700 /var/lib/datv-atem
sudo -u datv python3 /opt/datv-atem/linux/controller.py --init --config /var/lib/datv-atem/config.json
sudoedit /var/lib/datv-atem/config.json
sudo install -m 0644 linux/datv-atem.service /etc/systemd/system/datv-atem.service
sudo systemctl daemon-reload
sudo systemctl enable --now datv-atem
sudo journalctl -u datv-atem -f
```

Set `serialDevice` during the `sudoedit` step. The service runs as the unprivileged
`datv` user with `dialout` access, restarts after process failure and starts without
a desktop login. It starts **paused after every process restart**. For LAN access,
place `DATV_BIND=<control-LAN-IP>` and optionally `DATV_PORT=8080` in
`/etc/default/datv-atem`, then `sudo systemctl restart datv-atem`. No GPIO/serial
permissions need to be made world-writable. Do not enable `PrivateDevices` in the
unit because it would hide the onboard USB device.

For updates, stop the service, replace `linux/`, `web/` and the freshly built
library, then restart. Keep `/var/lib/datv-atem/config.json` to retain settings.
The systemd unit does not configure BIOS auto-power-on or a hardware watchdog;
those remain machine commissioning tasks.

## Arduino snapshot protocol and failure behavior

Both the default Arduino input sketch and ESP32-S3 USB mode use `UsbContacts.h`.

- USB CDC is opened at 115200, with DTR asserted. No 1200-baud reset is issued.
- The host sends `Q1 <eight-lowercase-hex-digit-token>\n`, normally every 50 ms.
- The USB device replies `S1 <same-token> <decimal-mask-0-through-63>\r\n`.
- Bit 0 corresponds to D4 / IN1, bit 5 to D9 / IN6; **1 means electrical HIGH**, not lock.
- Every reply contains all six filtered levels. There is no dependence on an
  edge occurring after startup, and no ATEM or GPIO-write command in this protocol.
- Only a reply to the outstanding token received within 250 ms is accepted.
  Duplicate, malformed, oversized, unsolicited and old-session responses do not
  refresh the input timestamp. This is freshness correlation, not authentication.
- After one second without a valid snapshot, a disconnect, or a host scheduling
  stall beyond the deadline, all inputs become **unknown**, automation pauses,
  and qualified lock history is cleared. An unresolved automatic command is
  abandoned by resetting its ATEM session before further retries.
- Unknown input state never requests the no-lock fallback. The service leaves
  the ATEM alone; it cannot undo a packet already sent or a change already applied.
- Serial reconnection retries automatically. Current snapshots requalify the
  inputs; an operator must explicitly resume Auto. Manual ATEM controls remain
  available whenever ATEM feedback is synchronized, even without the Arduino.
- Acquisition/loss timing runs on Linux using the existing state machine, on top
  of the Arduino's 20 ms filter. Sampling and scheduling add latency; this is not
  a hard real-time failover system.

## Verification and commissioning

```sh
python3 linux/build.py
python3 -m unittest discover -s test/linux -v
python3 scripts/test_native.py
npm ci --ignore-scripts
npm test
.venv/bin/python -m platformio run -d firmware/lattepanda-inputs
.venv/bin/python -m platformio run -e esp32-poe-iso -e esp32dev_wifi -e esp32-s3-w5500
```

Host tests exercise the compiled shared core, pseudo-terminal serial, loopback UDP
and HTTP authentication/CSRF/settings persistence. They cover stale and partial
frames, late/duplicate replies, reconnection, paused startup, actual feedback,
external takeover, cancellation of pending commands, and unknown input display.

No physical LattePanda, ProView or ATEM was available for these tests. Before
deployment, validate all six inputs, application/bootloader USB identity, service
permissions, live ATEM firmware interoperability, source video formats, unplugged
serial, a stopped Arduino, host suspend/resume, power restoration and extended
operation. Keep automation paused until the contact wiring and mappings are proven.

Hardware references:
[internal USB / Arduino interface](https://docs.lattepanda.com/content/3rd_delta_edition/io_playability_Internal/),
[pinout](https://docs.lattepanda.com/content/3rd_delta_edition/io_playability/),
[board specifications](https://docs.lattepanda.com/content/3rd_delta_edition/specification/).
