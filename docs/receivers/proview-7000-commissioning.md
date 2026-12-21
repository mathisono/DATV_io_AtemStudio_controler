# ProView 7000: short bench checklist

**First get one receiver switching the ATEM through GPIO. Investigate SNMP after
recording its firmware version.** Use one input reader: the onboard Arduino, FT232H or ESP32. No SNMP setup is needed for the current GPIO controller.

## 1. Identify the receiver

Take three photos/screenshots:

- Model label and rear GPI connector.
- **Unit → SW Version**: the complete running firmware version.
- **Unit → GPI**: relay mode and selected alarms.

These menu names come from the supplied v2.6 manual. If yours differs, capture the
actual screen. The manual’s version does not tell us what firmware is installed.

## 2. Check one relay

Use a bench/test feed and select **Pause auto** in the controller dashboard.
The **7000’s 9-pin GPI connector** has these documented contact pairs:

| Relay | COM | Normally open |
| --- | --- | --- |
| 1 | Pin **6** | Pin **2** |
| 2 | Pin **4** | Pin **5** |

Check the connector’s molded pin numbers; the solder-side view is mirrored.
Leave pins **1 and 9 unused**: the manual labels them N.U., not NC.

With controller wiring removed, verify no external voltage is present on the
isolated contact pair before checking continuity. Exercise the receiver’s manual
relay **On/Off** modes and confirm the contact changes. Restore automatic alarm
mode afterward. Manual relay operation does not establish video health.

Use a verified contact-sensing interface with suitable ratings for the selected
controller. The relay supplies no logic voltage. Detailed electrical checks are
in [the reference](proview-7000-reference.md#2-verify-the-receiver-contacts-before-connecting-the-controller).

## 3. Watch the GPIO

Open **Setup → GPIO diagnostics**. For receiver 1, the onboard Arduino input is
**D4**; inputs 2–6 use **D5–D9**. The [Waveshare S3](../esp32-s3.md)
uses **IN1–IN6** in both roles. For a direct USB probe add `--esp32-s3-usb`.
Classic ESP32 pin assignments are in the reference.

| Display | What it means |
| --- | --- |
| Level: HIGH / LOW | Electrical input level reported by the controller |
| Asserted: YES / NO | Level matches your saved polarity setting |
| QUALIFIED | Enabled input has passed the configured timing delay |
| UNKNOWN | No current input reading; check USB/service connectivity |

Exercise the relay and confirm the expected row changes. Set **GPIO HIGH means
asserted** to match the measured healthy condition; leave it unchecked when LOW
means healthy. Save, then wait for the acquire/release delay. Keep Auto paused.

If nothing changes, check the selected relay, COM/NO wiring and sensing interface.
For UNKNOWN on LattePanda, check the selected USB device and service. The reference
includes the standalone probe command for deeper troubleshooting.

## 4. Prove that “qualified” means usable video

Fill in this small table for the same receiver and selected service:

| Test | Contact open/closed | GPIO HIGH/LOW | Required result after delay |
| --- | --- | --- | --- |
| Good picture/audio | | | QUALIFIED |
| RF signal lost | | | INACTIVE |
| RF locked but selected video fails | | | INACTIVE |
| Receiver starting or powered off | | | Not qualified |
| Alarm cable unplugged | | | INACTIVE |

**If receiver-off or cable-open looks healthy, stop here.** Polarity alone cannot
fix indistinguishable states; we need a different verified alarm/interface or an
additional health check.

On the **ATEM 1 M/E Production Studio 4K**, set **input 1 to HDMI** for the
Raspberry Pi. Use **SDI 2–7** for receivers **1–6** in order. With Auto paused,
preview each feed at **1080i59.94**. Then test Auto off air: receiver 1 alone
should put input 2 on Program, receiver 6 alone should put input 7 there.
Verify all six against the [input map](../../README.md#atem-input-map).

## 5. Collect SNMP information separately

For now, we need the **exact firmware version**, a screenshot of the receiver’s
SNMP settings with credentials hidden, and the **matching Harmonic MIB package**.
The MIB is the dictionary that explains its SNMP object numbers and values.

Polling reads current receiver status; traps announce events. We must compare both
with real signal-loss/recovery tests before trusting them. The current controller
does not use SNMP for switching, and no firmware-specific OIDs have been verified.

When ready, follow [SNMP access and capture steps](proview-7000-reference.md#5-establish-snmp-access-for-this-firmware).
Use the [detailed evidence worksheet](proview-evidence-template.md) for that stage.
Keep passwords, communities and raw captures out of the public repo.

Source: supplied Harmonic *ProView 7000/7100 v2.6 User Guide, Rev. E*, pp. 55–56,
160, 165–166 and 186. Full references and troubleshooting commands are retained in
[the detailed reference](proview-7000-reference.md).
