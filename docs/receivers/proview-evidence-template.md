# ProView commissioning evidence — RX___

Copy this template to `commissioning.local/<receiver-session>/report.md` before
filling it in. Start with [the short checklist](proview-7000-commissioning.md); use this worksheet
with [the detailed reference](proview-7000-reference.md). Do not commit
credentials, serial numbers, license keys, unsanitized captures or vendor MIBs.
Blank/PENDING fields mean unverified, not a passing result.

## Identity and provenance

| Field | Recorded value / evidence filename |
| --- | --- |
| Test date/time/timezone, operator | PENDING |
| Receiver model / internal asset ID | PENDING |
| Exact running firmware string (front panel) | PENDING |
| SNMP sysDescr / sysObjectID | PENDING |
| Front-end card part/revision / demod firmware | PENDING |
| Decoder card part/revision / decoder firmware | PENDING |
| Installed relevant features/licenses (no keys) | PENDING |
| Manual title/revision matched to installed unit | PENDING |
| MIB package source / documented firmware range | PENDING |
| MIB module names, revisions, dependency hashes | PENDING |
| Controller target and commit / probe version | PENDING |
| ATEM model / installed firmware / production standard | PENDING |
| Input 1 set to HDMI / Raspberry Pi picture confirmed | PENDING |
| OS / Net-SNMP tool versions | PENDING |
| Receiver address alias / bench host alias | PENDING |
| SNMP version/security mode / read access verified (no secrets) | PENDING |
| Existing/temporary trap destination record (private) | PENDING |

## Signal path and applied settings

| RF port | Logical TS | Service ID/name | Decoder | SDI output/format | GPI relay/pins | Controller GPIO | ATEM input |
| --- | --- | --- | --- | --- | --- | --- | --- |
| PENDING | PENDING | PENDING | PENDING | PENDING | PENDING | PENDING | PENDING |

- GPI automatic mode and exact selected alarm text: PENDING
- Original settings / final restored settings: PENDING
- Connector orientation verified against molded numbers: PENDING
- Contact/interface ratings and source document: PENDING
- Interface type, supply, external bias, inversion: PENDING
- Saved activeHigh / enabled / acquireMs / releaseMs: PENDING
- Manual relay On/Off continuity results: PENDING

## GPIO and video truth table

| Condition/time | Picture/GUI | COM–NO | GPIO HIGH/LOW/UNKNOWN | Asserted | Qualification after delay | Evidence / pass/fail |
| --- | --- | --- | --- | --- | --- | --- |
| Healthy | | | | | | |
| RF loss | | | | | | |
| RF locked, selected service fails | | | | | | |
| Receiver boot | | | | | | |
| Receiver power off | | | | | | |
| Alarm cable removed | | | | | | |
| Arduino USB/host loss, if applicable | | | | | | |
| Recovery / explicit rearm | | | | | | |

## Firmware-specific polling map

Do not interpret values until their type/enum and instance path are established.
Use extra rows for additional required fields. Distinguish configured from actual
received modulation. Capture sequence/timestamps must correlate to the tests above.

| Field | Numeric instance OID | Module::object / index meaning | Type, enum, units/scale | Healthy / fault / unknown values | Firmware/MIB evidence | Verified? |
| --- | --- | --- | --- | --- | --- | --- |
| RF/carrier/demod lock | | | | | | No |
| Selected TS/service health | | | | | | No |
| Decoder/video health | | | | | | No |
| Actual received modulation/FEC | | | | | | No |
| Quality measurement | | | | | | No |

## Notification map

For v1 include enterprise + generic/specific numbers; for v2 include notification
OID. For either, retain every varbind's numeric OID, instance, type and value.

| Condition/time | Version / source alias | Notification identity | Relevant varbinds / index | Assert / clear / repeat meaning | Correlated poll / GPIO / picture | Evidence |
| --- | --- | --- | --- | --- | --- | --- |
| | | | | | | |

## Findings and acceptance

- Missing objects / unsupported features / partial or timed-out captures: PENDING
- Timeout, restart, freshness and alarm-clear observations: PENDING
- Any healthy/fault/power-off/cable-open ambiguity: PENDING
- Actual ATEM mapping and 1080i59.94 picture verified: PENDING
- Temporary destinations/settings removed/restored: PENDING
- GPIO commissioning: NOT ACCEPTED / accepted by ___ on ___
- SNMP profile: UNVERIFIED / verified for exact firmware ___ and hardware ___
- SNMP routing in current controller: **Not implemented**
- Next action / owner: PENDING
