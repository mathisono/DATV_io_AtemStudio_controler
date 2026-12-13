# ProView 7000: detailed GPIO and SNMP reference

Start with the [short bench checklist](proview-7000-commissioning.md). Use this
reference when you need detailed wiring checks, serial diagnostics or SNMP commands.

Use this procedure for W6CX receiver inputs on either the LattePanda 3 Delta's
onboard Arduino or the maintained ESP32 controller. Start with one receiver on a
bench/test output, then repeat for every different hardware/firmware combination.

**Current evidence:** the supplied Harmonic *ProView 7000/7100 v2.6 User Guide,
Rev. E*, May 2012 (`proview_7000.pdf`) documents the 7000 pinout below. **The installed
firmware version, matching MIB package, and receiver-specific SNMP values have not
yet been collected.** A manual's version is not proof of a receiver's version.
This guide does not invent a Harmonic OID, enum, alarm name or supported SNMP version.

The controller currently routes from GPIO only. Its web diagnostics and Arduino
probe work without SNMP. It does not yet poll receiver SNMP, listen for traps,
report modulation, or control PTT. The supplied FT232H/FFmpeg archive has not been
integrated. Video goes directly from receiver SDI to ATEM.

## 1. Prepare and record the installed receiver

1. In the controller dashboard, select **Pause auto** and confirm **PAUSED**.
   Keep other automatic controllers disconnected from this ATEM. Do not perform
   loss-of-signal tests on an on-air feed without arranging a test interval.
2. Photograph the receiver model label and rear connectors. This procedure's
   9-pin table is for **7000**, not the 7100's 15-pin GPI connector.
3. Record the complete running software string. In the supplied v2.6 guide,
   **Root → Unit → SW Version** displays it (section 4.6.2, p. 55).
   Do not select **Set Active Version**, reset, upgrade, or modify licenses to
   collect information. If menu labels differ, photograph the actual screen.
4. Record **Root → Unit → HW Inventory**: platform part number, front-end card
   revision, and bottom/top decoder card details, including decoder software.
   Record installed features under **Unit → License** or the EMS Device Properties
   **License** tab (pp. 55–56, 164). Keep serial numbers and license keys private.
5. Record the active RF port, transport stream, selected service, decoder, SDI
   output, controller input and ATEM input. All these indexes can differ.
6. Record GPI mode/trigger selections and existing SNMP settings before changes.
   On v2.6, front-panel **Unit → GPI** has **On**, **Off**, and **Alarms** modes;
   EMS calls the automatic mode **Alarm Triggered** (pp. 56, 165–166).

Create a private working copy of the [evidence worksheet](proview-evidence-template.md).
Run these commands from the repository root. `commissioning.local/` is ignored by
Git, but that is not an access-control boundary; do not force-add captures.

```sh
umask 077
CAPTURE="$PWD/commissioning.local/RX1"
mkdir -p "$CAPTURE/private" "$CAPTURE/mibs"
cp -n docs/receivers/proview-evidence-template.md "$CAPTURE/report.md"
git rev-parse HEAD > "$CAPTURE/controller-commit.txt"
date -Is > "$CAPTURE/session-start.txt"
```

Use a new receiver/session directory for another run to avoid overwriting evidence.
Only sanitized results should enter a future public receiver profile.

## 2. Verify the receiver contacts before connecting the controller

The supplied guide, section B.3, p. 186, specifies:

| ProView 7000 DE-9 pin | Documented signal | Use in this project |
| --- | --- | --- |
| 1 | N.U. 1 | Leave unused; NC is not established |
| 2 | NO 1 | Relay 1 normally open contact |
| 3 | Blank | Leave unused |
| 4 | COM 2 | Relay 2 common |
| 5 | NO 2 | Relay 2 normally open contact |
| 6 | COM 1 | Relay 1 common |
| 7, 8 | Blank | Leave unused |
| 9 | N.U. 2 | Leave unused; NC is not established |

**Use pairs 6–2 for relay 1 or 4–5 for relay 2.** COM is a relay common, not a
documented chassis-ground pin. Connector shell grounding does not replace COM.
Identify molded pin numbers on the actual connector: a solder-side view is
mirrored relative to a mating-face view. Do not wire from left/right position alone.

The generic relay drawing on p. 188 includes NC, but the 7000 pin table says
**N.U.**, not NC. The uploaded breakout labels pins 1/9 as NC and offers NC/NO
jumpers; those assumptions are not verified. Use the documented NO path and
confirm adapter continuity end-to-end. Do not treat that schematic as a validated
Arduino input board; it depicts FT232H-style pins and an unverified PTT driver.

With the controller and sensing supply disconnected:

1. Verify there is no external voltage on the selected isolated contact pair
   before using a continuity/ohms meter. Never use resistance mode on a powered
   signal circuit. Receiver power may be needed to actuate its isolated relay.
2. Use the receiver's **On** and **Off** relay modes to exercise the selected pair.
   Record actual open/closed results; do not infer "healthy video" from either
   manual mode. Restore the original mode after this test.
3. Select the verified automatic alarm configuration for the intended decoded feed.
   Record exact menu text and selected alarms. A general unit alarm or RF lock is
   not automatically proof that this service has decodable video.
4. Obtain contact voltage/current ratings and minimum sensing/wetting requirements
   for the installed unit/interface before choosing final pull-up, LED or optocoupler
   values. The pin table alone does not establish those ratings.
5. Record the following results. If power-off or cable-open looks identical to
   healthy video, changing software polarity cannot resolve that ambiguity.
   Do not arm that channel until another verified health condition resolves it.

| Condition | COM–NO contact | GPIO level | Asserted | Qualified after delay | Required outcome |
| --- | --- | --- | --- | --- | --- |
| Selected service has good picture/audio | Measure | Measure | Measure | Measure | Eligible |
| RF lost | Measure | Measure | Measure | Measure | Ineligible |
| RF locked, selected service/video fails | Measure | Measure | Measure | Measure | Ineligible |
| Receiver starting | Measure | Measure | Measure | Measure | Ineligible |
| Receiver powered off | Measure | Measure | Measure | Measure | Ineligible |
| Alarm cable removed | Open at controller | Measure | Measure | Measure | Ineligible |

## 3. Prove the controller input separately

Use the installed board profile, not a generic pin-number assumption:

| Receiver | Default ATEM SDI | LattePanda Arduino | ESP32-POE-ISO WROOM | ESP32 Wi-Fi bench |
| --- | --- | --- | --- | --- |
| 1 | 2 | D4 / bit 0 | GPIO4 | GPIO16 |
| 2 | 3 | D5 / bit 1 | GPIO13 | GPIO17 |
| 3 | 4 | D6 / bit 2 | GPIO14 | GPIO18 |
| 4 | 5 | D7 / bit 3 | GPIO32 | GPIO19 |
| 5 | 6 | D8 / bit 4 | GPIO33 | GPIO21 |
| 6 | 7 | D9 / bit 5 | GPIO36 | GPIO22 |

Input 1 is HDMI for the Raspberry Pi. Setup permits SDI mappings 2–10. These are six receiver channels, not six
relays on one 7000. Each 7000 has the two documented relay pairs above.

### LattePanda onboard Arduino

The input sketch uses `INPUT_PULLUP` on D4–D9. With receiver/interface wiring
removed, an open pin should report HIGH. For a local bench check, connect only the
verified Arduino input to Arduino GND through a suitable test resistor (for example
1 kΩ); it should report LOW. Remove the resistor and confirm HIGH again. Do not
apply an external voltage for this test. Confirm the intended input-only sketch
is installed before touching pins. Repeat one channel at a time.

The sketch applies a 20 ms stability filter, so `rawHigh` in the host API is the
**reported electrical level after that filter**, before application polarity and
qualification. It is not an oscilloscope reading of every contact bounce.

Normally use **Setup → GPIO diagnostics** with the service running. If the host
service cannot read the Arduino, use the independent probe:

```sh
sudo systemctl stop datv-atem
ls -l /dev/serial/by-id/ /dev/serial/by-path/
ARDUINO_DEVICE='/dev/serial/by-id/REPLACE_WITH_OBSERVED_DEVICE'
python3 linux/gpio_probe.py --device "$ARDUINO_DEVICE" --seconds 30
```

Replace the path with the real application-mode link. Close Arduino IDE serial
monitors and any manually started controller process first. The probe shares the
service's exclusive advisory lock; other serial programs may ignore that lock.
It sends only `Q1` snapshot queries and never contacts ATEM or writes GPIO outputs.
It needs no compiled shared library or third-party Python packages.

Each JSON line reports `known`, snapshot age, decimal `mask`, D4–D9 HIGH/LOW levels
and any USB error. All inputs open should yield **63**. Only D4 pulled LOW yields
**62**; only D5 pulled LOW yields **61**. These masks describe levels, not video lock.
Unknown readings have a null mask and UNKNOWN levels, never a fabricated zero mask.
Reports appear on changes and approximately every 0.5 s; brief changes between
reports may not be visible. Observe each test state for several seconds.

Exit code **0** means at least one fresh snapshot was received, freshness was not
subsequently lost, and the final reading was fresh. **1** means missing/lost
freshness; **2** means invalid CLI arguments; **130** means interrupted. A zero
exit code proves communication for that run, not correct receiver wiring.

After closing the probe, start the service and verify it is still paused:

```sh
sudo systemctl start datv-atem
sudo journalctl -u datv-atem -n 80 --no-pager
```

Do not restart the service if a controlled test requires it to remain stopped.
For permission errors, confirm the service/user's `dialout` membership, log in
again after membership changes, and check the device link. Do not solve this by
making the serial device world-writable. Upload instructions and stable USB paths
are in the [LattePanda guide](../lattepanda.md).

### ESP32

Use **Setup → GPIO diagnostics** on the ESP32 dashboard. The Arduino probe is not
an ESP32 protocol. ESP32 input setup uses plain `INPUT`; provide the verified
external bias/interface. In particular, the POE-ISO profile uses GPIO36, which
requires external bias. Follow the [ESP32 wiring guidance](../../README.md#standalone-esp32-option).
Do not transfer Arduino pull-up/voltage assumptions to ESP32. Test the isolated
interface output at controller-compatible levels with the receiver disconnected.

## 4. Interpret the diagnostic display and configure polarity

| Stage | Meaning | What it does not establish |
| --- | --- | --- |
| Level / `rawHigh` | Reported HIGH or LOW at controller input | Receiver alarm meaning |
| Active level / `activeHigh` | Saved polarity setting | Electrical pull-up configuration |
| Asserted / `asserted` | Known level equals active level, even when channel disabled | Timing qualification or valid video |
| Qualification / legacy `locked` field | Enabled input has met acquire/release timing | Independent SNMP or decoded-video confirmation |
| ATEM Program feedback | Switcher reports its current source | Receiver/video health |

1. Keep Auto paused. Watch the diagnostic row while exercising contact open/closed.
2. Compare the measured level with the row's HIGH/LOW. A mismatch is wiring,
   channel selection or interface behavior; do not compensate by changing polarity.
3. Set **GPIO HIGH means asserted** according to the measured healthy condition.
   Unchecked means LOW is asserted. Saving pauses Auto and clears qualification.
4. Confirm asserted changes in the expected direction for every condition in the
   table in section 2. The diagnostic table uses **saved settings**, not unsaved
   edits. A disabled input can read Asserted YES while remaining DISABLED.
5. Wait for the configured acquire/release delays. Arduino adds its 20 ms filter
   plus serial polling/scheduling. Releasing retains qualification until the release
   delay expires. Preserve operational timing settings unless intentionally testing
   different values, and record any temporary change.
6. Check the SDI picture on the **ATEM 1 M/E Production Studio 4K**. Set
   input 1 to HDMI for the Raspberry Pi and verify the Pi and SDI receivers
   separately in Preview. Match the production standard exactly: **1080i59.94**.
   The 7000 needs the decoder hardware/HD feature; see supplied guide pp. 14–15,
   41–42, 180. Use SDI OUT, not the similarly shaped ASI OUT connector.

On Linux, loss of Arduino freshness marks all inputs UNKNOWN, pauses automation,
and requires explicit rearming after recovery. Browser connection loss also marks
displayed GPIO unknown. On ESP32, a fresh GPIO sample cannot detect an open cable
or an unpowered receiver by itself; the measured contact circuit determines that.

| Symptom | Check next |
| --- | --- |
| Contact changes, GPIO does not | Connector face/pin numbers, COM return, selected relay, NC/NO jumper, interface supply and channel mapping |
| GPIO changes, asserted is inverted | Saved `activeHigh`; a sensing interface may invert the contact state |
| Asserted YES, not qualified | Enabled checkbox, acquire timer, repeated bounce; verify saved settings |
| Qualified persists after loss | Release timer first; then contact/alarm assignment and power-off truth table |
| All Arduino inputs UNKNOWN | USB path, permissions, competing serial reader, installed sketch, snapshot age/error and service log |
| GPIO looks healthy with receiver unplugged | Ambiguous/open-circuit truth table; do not arm on polarity alone |
| Qualified, ATEM does not switch | Auto paused, ATEM connection, route, priority/conflict policy, external takeover and Program confirmation |
| ATEM selects source but picture is black | Receiver decoding/HD license, correct SDI connector/cable, exact video standard and FTB |

## 5. Establish SNMP access for this firmware

SNMP **polling** asks the receiver for current state, normally at UDP 161. **Traps**
are event notifications sent by the receiver to a configured listener, normally
UDP 162. Working traps do not prove polling access, and silence does not prove
healthy video. Trap destinations have a community setting; do not assume it is
also the read community or that it establishes the supported protocol version.

Request from the receiver's owner/vendor the MIB/agent package matching the
**recorded running firmware**, including imported MIB dependencies and release
notes. Record package source, supported firmware range and SHA-256. A 7100/newer
firmware MIB is not automatically valid for a 7000. RF/decoder card software can
also affect exposed objects. The supplied user guide does not provide the needed
firmware-specific numeric OIDs, enum definitions or alarm notification schema.

Install diagnostic tools on the Mint bench host:

```sh
sudo apt update
sudo apt install snmp snmptrapd tcpdump
snmpget --version
snmptrapd --version
```

Record versions in the worksheet. Check for an existing listener with
`ss -lunp`; package installation/service defaults vary. Use a private unprivileged
test listener as below rather than replacing an existing monitoring service.

Set `RX` to the actual management IP. Create/edit a private client configuration;
do not put communities or passwords in shell arguments, captures for sharing, or Git.

```sh
RX='REPLACE_WITH_RECEIVER_MANAGEMENT_IP'
touch "$CAPTURE/private/snmp.conf"
chmod 600 "$CAPTURE/private/snmp.conf"
nano "$CAPTURE/private/snmp.conf"
export SNMPCONFPATH="$CAPTURE/private"
```

For a receiver **confirmed to use v2c**, the file contains these two directives,
with the actual read community substituted in the editor:

```text
defVersion 2c
defCommunity REPLACE_WITH_READ_COMMUNITY
```

Use `defVersion 1` only if that is the documented/observed version. For confirmed
SNMPv3 support, use the matching user/security level and authentication/privacy
configuration described by the firmware and Net-SNMP; do not fall back to guessed
communities or weaker settings. SNMPv1/v2c communities are unencrypted on the wire;
perform collection on the controlled management LAN.

### First read: standard identity, no vendor MIB required

```sh
snmpget -m '' -On -t 2 -r 1 "$RX" \
  .1.3.6.1.2.1.1.1.0 .1.3.6.1.2.1.1.2.0 .1.3.6.1.2.1.1.3.0 \
  > "$CAPTURE/identity-numeric.txt" 2> "$CAPTURE/identity-errors.txt"
```

These are standard **sysDescr.0**, **sysObjectID.0**, and **sysUpTime.0**, respectively
([RFC 3418](https://www.rfc-editor.org/rfc/rfc3418.html)). Preserve the whole response.
Compare `sysDescr` with the front-panel version; it may be less specific. `sysObjectID`
identifies the agent/product object, not the video-lock OID or necessarily the root
to walk. Uptime is management-subsystem uptime, not a guarantee of receiver health.

If a v1 agent rejects the combined request, retry the three OIDs individually and
record which fail. A timeout can mean routing, ACL, version, community or agent
configuration; ping alone does not test UDP 161. An Unknown Object Identifier
message before a packet is sent usually indicates local MIB-name resolution, not
receiver failure. `-m ''` and numeric OIDs isolate that problem.

### Load and inspect the matching MIB before interpreting values

Place the vendor package and its dependencies in `$CAPTURE/mibs`. Keep originals
private unless redistribution is authorized. Record hashes and imports:

```sh
find "$CAPTURE/mibs" -type f -exec sha256sum {} + > "$CAPTURE/mib-sha256.txt"
rg -n 'DEFINITIONS|IMPORTS|MODULE-IDENTITY|LAST-UPDATED|REVISION|OBJECT-TYPE|NOTIFICATION-TYPE|TRAP-TYPE' "$CAPTURE/mibs"
```

Install `ripgrep` or use a text editor if `rg` is unavailable. Choose the actual
module name from its `DEFINITIONS ::= BEGIN` header, not its filename. Set these
variables from the supplied MIB; the strings below are placeholders, not Harmonic
object names:

```sh
MIB_MODULE='REPLACE_WITH_VERIFIED_MODULE_NAME'
OBJECT='REPLACE_WITH_VERIFIED_MODULE::OBJECT_NAME'
snmptranslate -M +"$CAPTURE/mibs" -m "$MIB_MODULE" -Tp > "$CAPTURE/mib-tree.txt"
snmptranslate -M +"$CAPTURE/mibs" -m "$MIB_MODULE" -Td "$OBJECT"
snmptranslate -M +"$CAPTURE/mibs" -m "$MIB_MODULE" -On "$OBJECT"
```

Resolve missing imports before using symbolic results. Record SYNTAX, enumerated
values, units, description, access and table INDEX/AUGMENTS. A scalar instance
usually adds `.0`; a table object requires its actual row index, which may encode
several numbers. Do not append `.0` to every object or assume RX1 uses index 1.

Walk only a documented relevant subtree first, with a bounded run:

```sh
SUBTREE='REPLACE_WITH_DOCUMENTED_NUMERIC_SUBTREE'
timeout 30s snmpwalk -m '' -On -t 2 -r 1 "$RX" "$SUBTREE" \
  > "$CAPTURE/subtree-numeric.txt" 2> "$CAPTURE/subtree-errors.txt"
```

Record the exit status immediately (`echo $?`). Status 124 means the outer timeout
cut the walk short; do not label a partial capture complete. Avoid an unrestricted
walk of the entire agent. Once the required instances are known, use small GET
requests for RF lock, selected-service health, decoder state and available quality
measurements. Use actual received modulation/FEC objects where available; configured
settings are a different observation.

## 6. Capture and interpret notifications

On v2.6, EMS **Device Properties → Communications → Traps Destination** configures
destination IP, UDP port, description and community, with up to five destinations
(p. 160). Save the current list. Add an unused temporary bench destination rather
than replacing existing monitoring. Use equivalent screens on other firmware.

For a receiver confirmed to send SNMPv1/v2c notifications, edit
`$CAPTURE/private/snmptrapd.conf` with one rule, substituting both placeholders:

```text
authCommunity log REPLACE_WITH_TRAP_COMMUNITY REPLACE_WITH_RECEIVER_IP
```

Use mode 0600. Authorize logging only, with the receiver's observed source address;
do not use `disableAuthorization yes` or enable executable trap handlers. SNMPv3
notifications require the corresponding `authUser`/USM configuration instead.

Point the temporary receiver destination at the bench host's management-LAN IP
and **UDP 1162**, then start this foreground listener in a separate terminal with
the same `CAPTURE` variable set:

```sh
LISTEN_IP='REPLACE_WITH_BENCH_HOST_MANAGEMENT_IP'
snmptrapd -f -Lo -n -C -c "$CAPTURE/private/snmptrapd.conf" \
  -m '' -On "udp:$LISTEN_IP:1162" 2>&1 | tee "$CAPTURE/traps-numeric.log"
```

Allow the test port only from the receiver on the management interface if the
host firewall requires it. Do not globally disable the firewall. If the actual
firmware cannot use a custom destination port, arrange access to the existing
UDP 162 listener; do not start a conflicting daemon.

If no events appear, capture a bounded packet sample during an agreed test:

```sh
MGMT_IF='REPLACE_WITH_INTERFACE_NAME'
sudo timeout 30s tcpdump -ni "$MGMT_IF" -s 0 -w "$CAPTURE/snmp-private.pcap" \
  "host $RX and (udp port 161 or udp port 162 or udp port 1162)"
```

PCAPs can expose communities and identifying data; keep them private. Packets
arriving without accepted log entries suggest listener authorization/version/MIB
issues. No packets suggests destination, interface, routing, firewall or event
configuration. Correct those before concluding the receiver has no SNMP support.

For v2 notifications record `snmpTrapOID.0`, uptime and every varbind including
indexes and values. For v1 record enterprise OID, generic/specific trap numbers,
agent address, uptime and varbinds; use the matching MIB's TRAP-TYPE definition.
Translate the recorded numeric OIDs with `snmptranslate` and preserve the originals.
Do not infer an alarm's meaning from its numeric value or varbind position alone.

Repeat healthy → RF loss → recovery, healthy → selected-service failure → recovery,
and a controlled reboot/power test. For each event, correlate wall-clock time,
receiver GUI, decoded picture, contact/GPIO state, polling result and notification.
Record whether the same event object uses assert/clear values or separate OIDs,
whether repeated alarms occur, and whether startup reports active alarms. A powered-off
receiver may send no final trap. Lost/out-of-order notifications require polling
and freshness rules in any future monitoring implementation.

After collection, stop the bench listener, remove only the temporary destination,
restore any changed GPI/test settings and record their final values. Leave Auto
paused until the acceptance checks below pass.

## 7. Evidence required before SNMP can affect routing

Complete the worksheet with a versioned mapping for each required field: numeric
OID instance, symbolic object, type/enum/scale, RF/TS/service/decoder index, observed
healthy/fault/unknown values, trap assertion/clear behavior and supporting captures.
One successful uptime GET does not validate a decoder-health mapping. If an object
is absent, record **unsupported/unverified**, not a guessed replacement.

An eventual integration should first display monitoring alongside GPIO, without
changing switching authority. Only after the exact profile passes the condition
matrix should fresh network health optionally qualify selection. Firmware changes
require profile revalidation. A stale or unreachable agent must be unknown, not
last-known-good indefinitely. This commit deliberately adds no guessed SNMP routing.

## 8. Acceptance and handoff

- [ ] Receiver model, complete running firmware and card/decoder versions recorded.
- [ ] Connector numbering, COM/NO pair, interface rating and measured truth table recorded.
- [ ] Every enabled input passes independent input test, polarity, timing and routing checks.
- [ ] Receiver-off and cable-open cannot qualify a source as healthy by accident.
- [ ] USB/host loss and recovery tested on LattePanda; Auto remains paused after recovery.
- [ ] Matching SDI format/picture and actual ATEM Program feedback checked separately.
- [ ] SNMP package provenance, module/dependency hashes, version/access and object map recorded.
- [ ] Polls and traps correlated with real transitions; missing/unsupported fields identified.
- [ ] Original monitoring destinations restored; private credentials/captures excluded from Git.

Hand off the sanitized worksheet, rear-panel/GPI/version screenshots and minimal
numeric polling/trap excerpts. Share raw MIBs/PCAPs through an appropriate private
channel. Record the deployed controller commit. GPIO commissioning can finish
before SNMP research; SNMP routing remains disabled until its own evidence exists.

## References

- Supplied Harmonic *ProView 7000/7100 v2.6 User Guide, Rev. E*, May 2012:
  pp. 14–15, 41–42, 55–56, 160, 164–166, 180, 186–188. Not redistributed here.
- [Existing 7100 review](harmonic-proview-7100.md): different connector and firmware references.
- Net-SNMP primary documentation: [client configuration](https://www.net-snmp.org/docs/man/snmp.conf.html),
  [configuration search path](https://www.net-snmp.org/docs/man/snmp_config.html),
  [command options](https://www.net-snmp.org/docs/man/snmpcmd.html),
  [GET](https://www.net-snmp.org/docs/man/snmpget.html),
  [walk](https://www.net-snmp.org/docs/man/snmpwalk.html),
  [MIB translation](https://www.net-snmp.org/docs/man/snmptranslate.html),
  [trap listener](https://www.net-snmp.org/docs/man/snmptrapd.html),
  [listener authorization](https://www.net-snmp.org/docs/man/snmptrapd.conf.html).
