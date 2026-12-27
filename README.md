# W6CX Revision N

For the Waveshare ESP32-S3-POE-ETH-8DI-8DO station with RX1 and PC1 start, use the [Revision N project](station/rev-n/README.md) and [commissioning instructions](station/rev-n/TCP_SETUP.md). Run `pio run -e esp32-s3-w5500` from `station/rev-n`. The root project and original documentation below are retained for existing installations.

Revision N uses the maintained IN8 switch and the web desk for Auto and Manual. Boot requests Auto video with OUT1 disarmed. PC1 uses a Pi relay on IN1. PC2 uses [Diablo LockAlert](https://github.com/mathisono/Diablo-DATV-Studio/tree/feature/ptt-lockalert) on Ethernet. Multi View returns to ATEM SDI 7. Keep the transmitter disconnected while checking OUT1 and the independent cutoff.

---

# DATV receiver lock → ATEM controller

Two maintained deployment targets watch six DVB-S2 receiver lock/alarm inputs and
switch Program on **M/E 1 of the Blackmagic ATEM 1 M/E Production Studio 4K**:

- **LattePanda 3 Delta / Linux Mint**, using Arduino or ESP32-S3 USB contacts.
  Start with the [LattePanda deployment guide](docs/lattepanda.md). For initial
  setup, [run alongside ATEM Software Control](docs/lattepanda.md#debug-with-atem-software-control)
  with `--monitor-only` to watch GPIO and switcher feedback without taking control.
- **ESP32**, using [Waveshare ESP32-S3 with W5500](docs/esp32-s3.md), Olimex
  Ethernet or generic Wi-Fi. The S3 can also serve as the Mint USB input board.

Both use the same arbitration, Program coordinator, ATEM protocol code and local
web dashboard. The dashboard provides manual switching, actual Program/Preview
feedback, live alarm status and persistent configuration.

On Ethernet, open **Production** for AUX 1–3, color generators, multiview,
transition rates and effects, USK 1–4, DSK 1–2, media players, macros and audio.
[Production controls, command table and checkout](docs/production.md).
Each Apply pauses automatic routing. Check feedback before resuming Auto.

The current wiring procedure targets **Harmonic ProView 7000** receivers; the earlier
**7100** compatibility review is retained for installations using that model. Their GPI
outputs are configurable **dry relay contacts**, so the input interface must sense
contacts using its own supply. Start with the [ProView 7000 GPIO and firmware-specific
SNMP procedure](docs/receivers/proview-7000-commissioning.md) before wiring or arming
automation. The 7000's 9-pin and 7100's 15-pin GPI connectors are not interchangeable.

The configured receiver alarm must represent valid decoded video. Video connects
directly from each receiver to the ATEM. Control uses Ethernet (UDP **9910**) by
default. The [standalone Waveshare RS-422 profile](docs/s3-rs422.md) uses
the IO1/RXD pads and an isolated converter for direct ATEM control.
On Linux Mint, [direct RS-422 control](docs/serial-control.md) connects
a separate USB RS-422 adapter to the switcher's **REMOTE** port in GVG mode.
With the default input driver, the onboard Arduino reads all six contacts.

The standalone ESP32 deployment is shown below; the LattePanda replaces it with
a USB input reader plus a Linux host service.

```mermaid
flowchart TD
    PI["Raspberry Pi"] -->|"HDMI 1"| ATEM["ATEM 1 M/E Production Studio 4K"]
    RX["Six ProView receivers"] -->|"SDI 2–7"| ATEM
    RX -->|"Six relay contacts"| DI["Contact-sensing interface"]
    DI -->|"3.3 V GPIO levels"| MCU["ESP32 controller"]
    WEB["Operator browser"] <-->|"Local web page"| MCU
    MCU -->|"Ethernet control · UDP 9910"| ATEM
```

**Status: initial implementation, compiled and tested in software. Physical
LattePanda/ESP32/receiver/ATEM commissioning is still required.** See
[deployment](docs/deployment.md) and [validation](docs/validation.md).
Receiver SNMP/XML polling and trap reception are **not implemented** in this
version; the current lock indications come from qualified GPIO inputs.

## ATEM input map

| ATEM input | Connect | Controller |
| --- | --- | --- |
| 1 | Raspberry Pi via HDMI | Manual source; optional fallback or conflict source. No receiver alarm. |
| 2–7 | ProView 1–6 via SDI, in order | Receiver 1 → input 2 through receiver 6 → input 7 |
| 8–9 | Spare SDI | Manual sources or alternative receiver mappings |
| 10 | ATEM SDI Multi View Out loopback | Manual monitoring. Keep input 10 audio off. |

**[W6CX first take, idle ID and OUT1 watchdog](docs/w6cx.md)** is the default
for fresh configurations. Existing setups: select W6CX under Setup → Multiple-lock
policy. All hosts can run the Ethernet video sequence. Only the standalone
Waveshare can arm OUT1, separately from video-only automation.

In ATEM Software Control, select **Settings → Sources → Input 1 → HDMI**.
Input 1 shares its HDMI and SDI connectors. Set every feed, including the Pi,
to **1080i59.94** and [verify the pictures](#video-compatibility) before arming.
Use **M/E 1 source** on the dashboard to Preview or Take any input or Black.
The default no-lock and conflict outputs remain Black.

**Upgrading:** stored version 1 routes move from 1–6 to 2–7 on load. Each
non-Black source increases by one, including custom receiver, fallback and
conflict routes. Priorities, pins, labels and credentials stay the same. Check
**Setup → Receiver mapping** against the cables while paused. The next settings
save writes version 2. Setup always uses the actual ATEM input numbers.

## Direct RS-422 control

**Standalone Waveshare S3** · Select **Setup → ATEM control → Direct RS-422 · GVG100**
after checking the [pin-to-pin wiring and commissioning guide](docs/s3-rs422.md).
The S3 drives M/E 1 Program, Preview and DSK 1 using the Waveshare TTL TO RS422 (B).
W6CX uses DSK 1 for the opening and idle IDs over the selected picture.
The LAN serves the dashboard. Serial supports Black and inputs 1–8.

### Linux Mint serial option

The [setup and command guide](docs/serial-control.md) covers Program, Preview,
Mix to source and DSK 1 on the LattePanda. The serial profile supports Black
and inputs 1–8. DSK 2 requires the optional Ethernet connection. Direct serial
control still needs an off-air test with the installed firmware. Check the
[DE-9 cable reference](docs/serial-control.md#de-9-cable-reference) before wiring:
Blackmagic labels the published pinout for PTZ.

## Included

- Six named alarm channels mapped to distinct SDI inputs 2–9 in W6CX or 2–10 in other policies.
- Separate acquisition and loss qualification timers to filter alarm chatter.
- Four multiple-lock policies: W6CX first qualified lock, rotation, priority,
  or a designated source after a continuous multiple-lock delay.
- Configurable no-lock fallback: ATEM Black or any input 1–10, including the Pi.
- Program/Preview selection, Cut, Auto transition, and Fade to black from the web
  page. Automatic source selection uses a direct Program cut.
- Actual ATEM feedback drives tallies; accepting a command does not assert that
  it has reached Program.
- Pause/resume automation, optional pause on external Program changes, event
  history, network/ATEM status, and saved settings.
- Device-specific web credentials, authenticated JSON control requests, setup
  Wi-Fi, and a locally embedded dashboard with no external web dependencies.
- Session handshake, ACKs, retries, duplicate handling, sequence rollover,
  feedback resynchronization, and reconnect handling for ATEM control.

## Default switching behavior

**Every boot starts with automation paused.** Settings persist; arming does not.
Inspect receiver indications and ATEM feedback before enabling automation.
New installations use **W6CX**. Saved configurations retain their policy.
Start off air with [the W6CX bench log and checkout](docs/w6cx.md#record-an-off-air-run).
Choosing **Video auto only** or **Resume auto** leaves PTT disarmed.

| W6CX condition | Result on M/E 1 |
| --- | --- |
| No qualified receiver at startup | Take fallback, initially Black. No idle timer starts. |
| First qualified lock | Fade DSK 1 on, wait for feedback, then take the current route. Fade the ID off five seconds after Program confirmation. |
| One qualified receiver | Take its mapped input. |
| Two or more qualified receivers | Stay on the first qualified receiver. On qualified loss, take the longest-waiting qualified receiver without restarting the ID or PTT timer. |
| Last qualified lock drops | Hold for 10 seconds, then take fallback. At 1:10 fade DSK 1 over fallback on S3 RS-422. Over Ethernet, cue MP2 and take its fill after playback confirmation. |
| A lock returns during idle | Cancel idle. After the ten-second hold, start a fresh ID. |
| Idle reaches 4:10 | Return to fallback and disarm standalone OUT1. Video Auto can continue. |
| Manual on-air action, settings save or lost switcher feedback | Pause W6CX and cancel any OUT1 request. External Program changes also pause by default. |

For the W6CX station, use the Pi or Black for fallback. When contacts arrive in the same poll, the lower IN number wins. A receiver that loses qualification rejoins at the end.

Lock acquisition defaults to **1,000 ms** and release to **2,000 ms**. The idle
clock starts after release qualification. A manual Preview does not pause Auto.

### Other multiple-lock policies

Choose rotation, priority or selected source after delay for the original
behavior. These policies take fallback directly on loss of the last lock.
The rotation interval defaults to 300 seconds.
The rotation timer begins when multiple qualified receivers first compete.
Additional receivers joining do not continually restart that timer. All six
inputs participate in physical alarm-channel order. Priority determines the
initial choice and is the whole selection rule in priority mode.

The alternative **Selected source after delay** policy takes a chosen input
after two or more receivers remain locked for the configured interval. That
designated source is selected even without its own alarm lock. This is a
continuous-overlap timer, not a rolling history of receiver events. See the
[complete behavior description](docs/behavior.md).

## Hardware targets

On the **LattePanda 3 Delta running Linux Mint**, choose one receiver interface:

- **Arduino USB (default):** the original sketch reads D4–D9.
- **[ESP32-S3 USB](docs/esp32-s3.md):** IN1–IN6 over native USB CDC. Leave IN7
  and IN8 open at reset. Set `serialDevice` and pass `--esp32-s3-usb`.

Mint serves the dashboard and controls ATEM over Ethernet or RS-422. Receiver
interface loss pauses Auto and marks inputs unknown until fresh feedback;
explicitly rearm after recovery. [Mint installation](docs/lattepanda.md) ·
[Receiver I/O and pin mapping](docs/receiver-io-plan.md)

### Standalone ESP32 option

For W5500 Ethernet, follow the [ESP32-S3 build and boot selector guide](docs/esp32-s3.md).
For the classic ESP32, use the **Olimex ESP32-POE-ISO, standard ESP32-WROOM variant**, an appropriately
conditioned six-channel contact-sensing interface, and wired Ethernet. The board has
PoE and a USB programmer. Its PoE isolation does **not** isolate alarm GPIOs.

| Build target | Board | Alarm GPIOs | Default asserted level at ESP32 |
| --- | --- | --- | --- |
| `esp32-poe-iso` | Olimex ESP32-POE-ISO, WROOM | 4, 13, 14, 32, 33, 36 | LOW; configure polarity to match the verified contact/interface behavior |
| `esp32-s3-w5500` | Waveshare ESP32-S3-POE-ETH-8DI-8DO | IN1–6 → GPIO4–9 | LOW; verify the isolated field inputs. IN7 open and IN8 asserted at reset select standalone. |
| `esp32dev_wifi` | Generic ESP32-WROOM development board | 16, 17, 18, 19, 21, 22 | HIGH, for known 3.3 V bench logic |

The original powered **HIGH = video lock** assumption is superseded by the
identified ProView's relay interface. A contact can pull a controller-side input
LOW when closed, but the relay's healthy, fault and power-off behavior must be
measured before choosing the firmware's per-channel polarity. An NC contact is
not automatically a power-loss-safe indication of healthy video.

**Do not connect an unknown, 5 V, 12 V, or 24 V alarm directly to ESP32 GPIO.**
The ProView contact supplies no alarm voltage. Verify the actual connector
revision, relay/contact specifications and complete fault behavior to finish the
input circuit. GPIO13 and GPIO36 also have existing pull-ups on the Olimex board.
Read the [pin table and wiring guide](docs/hardware.md).

## ESP32 build and install

Install [PlatformIO](https://docs.platformio.org/en/latest/core/installation/index.html),
open this directory, and build the intended board:

```sh
pio run -e esp32-poe-iso
pio run -e esp32-poe-iso -t upload
pio device monitor -b 115200
```

Use `esp32dev_wifi` instead for the Wi-Fi bench target. These two classic targets use
Espressif32 **6.9.0**, Arduino ESP32 **2.0.17**, and ArduinoJson **6.21.5**.
For `esp32-s3-w5500` use PlatformIO Core 6.1.19 with the pinned pioarduino
platform (Arduino ESP32 3.3.9); use `?` on USB serial in standalone mode for the IP and password.
The web assets are compressed and embedded during the build; no separate
filesystem upload is needed. Updates use USB; web OTA is not implemented.

1. Read the generated password and network address from the serial monitor.
   Web username: **admin**.
2. Connect the controller and ATEM to the same reachable control network. The
   controller uses DHCP. Open `http://<controller-ip>/`.
3. With no network uplink, the Olimex starts a password-protected setup AP after
   15 seconds. A Wi-Fi bench board with no SSID starts its AP immediately. The AP
   password is the generated device password; its address is printed on serial.
4. Set the ATEM IPv4 address, alarm mappings, GPIO polarity, and switching policy.
   ATEM address starts blank. Network changes require **Restart controller**.
5. Confirm manual control and actual video first. Verify each alarm and its
   associated source, then explicitly **Resume Auto**.

Detailed instructions and acceptance checks are in
[docs/deployment.md](docs/deployment.md).

## Video compatibility

Select the same production standard on the ATEM and every source. A Pi sending
1080p60 does not match 1080i59.94. Check the actual HDMI picture; use a standards
converter if the Pi cannot produce the selected format. The six receivers connect
directly by decoded SDI, not ASI. A qualified alarm does not prove a valid picture.

The controller operates M/E 1 over Ethernet or the S3 or Mint RS-422 driver. Set the connector and video standard
in ATEM Software Control. See the [Blackmagic ATEM Production Studio Switchers
manual](https://documents.blackmagicdesign.com/UserManuals/ATEM_Production_Studio_Switchers_Manual.pdf?_v=1733817610000#page=9)
and [Blackmagic ATEM developer resources](https://www.blackmagicdesign.com/developer/products/atem/resources).

## Development and tests

```sh
python scripts/test_native.py
python3 linux/build.py
python3 -m unittest discover -s test/linux -v
python3 -m platformio run -d firmware/lattepanda-inputs
python3 -m platformio run -d firmware/lattepanda-watchdog
npm ci --ignore-scripts
npm test
pio run -e esp32-poe-iso -e esp32dev_wifi -e esp32-s3-w5500
```

Native tests require a C++17 compiler and Python 3. Dashboard tests use Node.js
and development-only jsdom; neither is needed on the ESP32. GitHub Actions runs
these checks, all three ESP32 firmware builds and both Arduino compile checks. See [test scope](docs/validation.md).

## Documentation and code

| Area | Location |
| --- | --- |
| LattePanda / Mint deployment and internal USB firmware | [docs/lattepanda.md](docs/lattepanda.md) |
| Linux service and shared-core bridge | [linux](linux) |
| Independent Arduino permit (bench firmware only; no host PTT) | [Watchdog sketch](firmware/lattepanda-watchdog) |
| Onboard Arduino input firmware | [firmware/lattepanda-inputs](firmware/lattepanda-inputs) |
| Field wiring and board selection | [docs/hardware.md](docs/hardware.md) |
| ProView 7100 contacts, video/RF compatibility and proposed network monitoring | [docs/receivers/harmonic-proview-7100.md](docs/receivers/harmonic-proview-7100.md) |
| Start here: ProView 7000 short bench checklist | [docs/receivers/proview-7000-commissioning.md](docs/receivers/proview-7000-commissioning.md) |
| Detailed electrical checks, Arduino probe and firmware-specific SNMP commands | [docs/receivers/proview-7000-reference.md](docs/receivers/proview-7000-reference.md) |
| Per-receiver GPIO truth table and firmware-specific SNMP evidence worksheet | [docs/receivers/proview-evidence-template.md](docs/receivers/proview-evidence-template.md) |
| ProView firmware collection and ordered implementation checklist | [docs/receivers/proview-next-steps.md](docs/receivers/proview-next-steps.md) |
| Build, network setup, commissioning | [docs/deployment.md](docs/deployment.md) |
| Timer and selection semantics | [docs/behavior.md](docs/behavior.md) |
| HTTP control API | [docs/api.md](docs/api.md) |
| Validation and remaining hardware checks | [docs/validation.md](docs/validation.md) |
| Input qualification and arbitration | [lib/Arbitration](lib/Arbitration) |
| Program confirmation and operator takeover | [lib/ProgramCoordinator](lib/ProgramCoordinator) |
| ATEM transport and protocol references | [lib/AtemClient](lib/AtemClient) |
| Firmware integration and saved settings | [src](src) |
| Embedded dashboard | [web](web) |

ATEM protocol work references the MIT-licensed Sofie project; its notice is
retained in [THIRD_PARTY_NOTICES.md](lib/AtemClient/THIRD_PARTY_NOTICES.md).
Dependencies retain their respective licenses. Product names belong to their
respective owners. This project is not affiliated with Blackmagic Design.
