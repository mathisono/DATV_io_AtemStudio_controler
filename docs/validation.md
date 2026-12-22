# Validation scope

This initial version is software-tested and cross-compiled. No physical LattePanda, ESP32,
DVB-S2 demodulator or ATEM 1 M/E Production Studio 4K was available during
implementation. Treat the first installation as commissioning, not as a previously
proven field deployment.

## Repeatable checks

```sh
python scripts/test_native.py
python3 linux/build.py
python3 -m unittest discover -s test/linux -v
npm ci --ignore-scripts
npm test
pio run -e esp32-poe-iso -e esp32dev_wifi -e esp32-s3-w5500
pio run -d firmware/lattepanda-inputs
pio run -d firmware/lattepanda-watchdog
```

The native runner builds the real hardware-independent C++ modules with C++17,
`-Wall -Wextra -Werror -pedantic`, then runs their scenario tests. It does not send
network traffic to a real ATEM. The 30 control scenario groups are supplemented by USB and PTT tests.

| Area | Checked behavior |
| --- | --- |
| Waveshare OUT1 | The real output task runs against a simulated clock and TCA9554. Tests cover missed startup release, both polarities, latch preload, preservation of P1–P7, cancellation during I²C, readback mismatch, bus loss, recovery, unexpected reset, heartbeat and the idle deadline. |
| Direct S3 GVG100 | A simulated peer checks read and write frames, stale or mismatched replies, transition and tie blocks, unconfirmed writes and no replay. Station tests exercise both IDs, return during an idle fade and the 4:10 release. Verify UART waveforms, DE-9 pins and key behavior on hardware. |
| W6CX first lock | Tests cover ordered handoffs, same-poll ties, lock chatter, reacquisition, pause, six simultaneous inputs, rollover, DSK timing and UDP commands. |
| W6CX bench log | Dashboard tests check arming guidance, release and fault states, loss of connection and CSV column values. Unknown readings stay blank, and the log uses no control requests. |
| S3 boot and USB | Stable selector vs open, ambiguous or bouncing inputs; contact filtering across timer wrap, malformed and fragmented Q1 frames, recovery and mask order. Mint tests cover IN2 → SDI 3 and stale USB disarming. See [hardware checks](esp32-s3.md). |
| Alarm arbitration | Eight scenario groups: acquisition/release filtering, five-minute rotation, all six channels, source loss, priority/mapping, fixed conflict output, manual/reconfigure behavior, electrical inversion/disabled inputs, and wrapping timers |
| ATEM UDP session | Thirteen scenario groups: masked production packets, signed DVE and key values, multiview versions, media and macro restrictions, MIX retries, DSK state and version-dependent AUTO, initialization gating, actual feedback, command encoding, ACK loss, retransmission, duplicate suppression, receive reordering, session/packet validation, abandoned commands, timeout/reconnect, and sequence/time rollover |
| Program coordination | Nine scenario groups: pending automatic requests versus external takeover, own feedback before ACK, feedback gaps, obsolete target cancellation, confirmation timeout, reconnect retry budget, and wrapping request timers |
| Protocol sequence limit | 32,769 real command/ACK cycles within the native simulator exercise the outgoing 15-bit sequence rollover |
| Production | Linux loopback checks AUX bytes, interlocks, automation pause and separate ACK/feedback. The dashboard test checks pending edits, signed masks, gain, macro lists and disconnects. See [off-air checkout](production.md#off-air-checkout). |
| Web behavior | Actual dashboard assets under jsdom: HDMI Pi and spare SDI selection, mapped Take, actual-feedback-only Program tally, CSRF token refresh, safe text rendering, preserved unsaved edits, validation, Wi-Fi credential clearing, stale/disconnected state and password reauthentication |
| Firmware | PlatformIO builds for Olimex `esp32-poe-iso`, generic WROOM `esp32dev_wifi` and Waveshare `esp32-s3-w5500`, including the embedded compressed web assets |

The protocol engine and Program coordinator additionally passed AddressSanitizer and UndefinedBehaviorSanitizer
checks. In the restricted implementation environment, LeakSanitizer was disabled
because it could not inspect `/proc`. Dashboard tests validate DOM interactions. Check the Production tab visually
at desktop and phone widths when changing its layout.

GitHub Actions repeats the native/dashboard tests, Linux integration tests, three
ESP32 builds and both onboard Arduino compile checks. The
workflow neither flashes hardware nor controls an on-air switcher.

## LattePanda / Linux addition

- The shared Linux library builds with C++17 and warnings treated as errors.
- Host integration tests run against the real shared core, pseudo-terminal
  USB serial simulation, loopback UDP and a local HTTP server. They verify
  freshness, bounded serial parsing, stale/duplicate replies, startup/reconnect,
  automatic-command cancellation, actual Program feedback, operator takeover,
  source 10 commands and feedback, reservation of HDMI 1, migration of v1
  routes, authentication, CSRF, input validation and private atomic settings persistence.
- Dashboard checks cover unknown Arduino inputs, arming restrictions, manual
  control without input telemetry and platform-specific setup fields. Existing
  ESP32 dashboard cases still pass.
- The ATmega32U4 firmware compiles with the pinned Leonardo profile. This is a
  compile check; the vendor board package/bootloader upload and physical internal
  USB link have not been exercised. See [LattePanda deployment](lattepanda.md).
- The systemd unit passes `systemd-analyze verify`; actual service installation,
  serial permissions, Linux Mint hardware support and power recovery need bench
  verification. No receiver firmware/MIB values are fabricated.

## Direct REMOTE serial control

A Linux pseudo-terminal simulates GVG100 selection, Program/Preview reads and
writes, MIX preparation, DSK 1, rejected writes, lost feedback, unconfirmed
Preview and DSK 2 over an explicitly enabled IP link. This checks the driver
against the documented framing assumptions. It does not test BREAK timing,
electrical levels, cable pinout or switcher firmware. Run the
[direct RS-422 checkout](serial-control.md) on the actual ATEM.

## ProView 7100 documentation review

The [receiver compatibility review](receivers/harmonic-proview-7100.md) identifies
dry-contact alarm wiring, shared video modes and documented receiver monitoring
interfaces. This is a review of manufacturer and integration documentation, not
a successful hardware interoperability test. **SNMP/XML polling, trap reception,
live modulation reporting and a network-polled receiver-status freshness gate are not implemented
in the current firmware.** Matching receiver firmware/MIB/API information and
observed responses are required before those features can be implemented and
validated. The existing GPIO `locked` status only reports qualified input state.

## What requires hardware

The following remain to be established on the delivered equipment:

1. ProView GPI pinout/revision, contact ratings, configured relay alarm assignments,
   and whether the chosen condition represents the active decoded service.
2. Input conditioning, polarity, disconnected-cable, receiver boot/power-off and
   decoder-failure states, isolation and noise behavior on all six installed channels.
3. The actual board revision, Ethernet PHY initialization, DHCP, interface changes,
   packet loss recovery, and recovery after a power interruption.
4. ATEM handshake/command interoperability with the switcher's installed
   firmware and actual Program output for each requested source.
5. Pi HDMI picture on input 1, ProView SDI pictures on 2–7 at 1080i59.94,
   and manual selection of spare inputs 8–9 and the ATEM Multi View loopback on 10.
6. Manual takeover under packet loss, including an unacknowledged automatic command,
   concurrent control from Blackmagic Software Control, and reconnection.
7. Display layout and operation in the actual desktop/mobile browsers used by the
   operator, followed by a sustained network/hardware soak test.
8. Use the [W6CX off-air worksheet](w6cx.md#record-an-off-air-run) to verify
   the actual OUT1 load, idle sequence, interlocks and independent cutoff.

Use the ordered acceptance procedure in [deployment.md](deployment.md). Record
board/receiver/ATEM models and firmware, the code commit, network addresses,
timing configuration and observed results before using the controller on air.
