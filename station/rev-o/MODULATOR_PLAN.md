# Remote modulator support plan

W6CX DATV · Revision O · 28 December 2026 · Drawing sheets 22–27

**Scope** — Diablo DATV Studio at the sending station. This is a design and qualification plan. It does not install a driver or authorize transmission. The repeater controller gets ready contacts from its local receivers. Neither the remote host nor a modulator can assert the repeater's PC2 ready endpoint.

## 1. Start with the installed software

1. Record the deployed Diablo commit, service account, running processes, local changes and installed patches. Back up the checkout, runtime configuration and launch state privately. Confirm one writer and an independent local inhibit. Do not reset a working installation to match the repository.
2. Compare the installed ASI monitor with the station’s PSM v3 kit, including the read-only diagnostic, the RMCP client and the A/B commissioning script. Keep firmware-specific assumptions out of shared UI code. Reuse framing, checksum and reply validation, allowlisted reads and redacted event logging where they pass tests.
3. Review the [Diablo feature branch](https://github.com/mathisono/Diablo-DATV-Studio/tree/feature/ptt-lockalert), including `doc/asi-output.md`, `www/index.html`, `www/app.js`, `www/style.css` and `control/ucode/daemon.uc`. These files provide ASI playout and PTT integration points. No live dual-model driver or tested write mapping was established from the branch review. Confirm any deployed additions independently.
4. Base the implementation on a separate Diablo feature branch. Keep this controller branch documentation-only. Preserve existing source previews, ASI generation, peer behavior and GPIO handling. Simulate both devices before deploying even a read-only change.

## 2. Select one station profile

| Build | Physical signal | Control plan | What qualifies it |
|---|---|---|---|
| A | Diablo on LattePanda through a verified DekTec ASI output to PSM IN A. IN B open for baseline. | RMCP v2 over TCP. Reconfirm port 5933 and address 100 locally. | Identify firmware, check real data-in and recovered service. Require reliable mode and selector reads before A/B actions. |
| B1 | Move the same ASI lead to Ellipse ASI IN with RF inhibited. | Ellipse MNG Ethernet, Web Manager reference and matching SNMP MIB. | Check Cascading permission, activation and rate. Prove that only the desired external service reaches the test receiver. |
| B2 | Local 1080i59.94 HD-SDI with embedded audio directly to Ellipse SDI IN. | Use the native Web Manager or panel. Keep the current Diablo ASI panel hidden outside ASI. | Verify HD AVC permission, input lock, audio, H.264 encoding and decoded program. No DekTec ASI card required. |

These are alternative installations. No RF combiner or automatic PSM/Ellipse failover is implied. The repeater transmitter and remote modulator are different equipment.

## 3. Shared configuration and feedback

In **Output settings**, expose None, PSM-3600 and Ellipse 2000 for saved DekTec ASI only. Require both `modeoutput=DEKTEC_ASI` and `modulation=ASI` in the service. Store the operator-approved endpoint, model, transport, port, identity reference and secret reference per local instance. Migrate existing `psm_host` and `psm_port` without enabling writes. Clear host to disable monitoring while known off. Keep secrets and raw station identity out of exports, logs and source control.

Place the live panel under **Transmitter**. The existing start-TS and PTT actions retain their meanings. No start, stop, disarm, save, page load, device change, reconnect or preset action sends an implicit RF ON. Keep the original emergency-off path available during recovery.

| Field | Enter or select | Read back from device | Independent proof |
|---|---|---|---|
| Connection | Model and local saved endpoint | Model, firmware, identity match, driver and last good read age | Compare with physical inventory and native management screen. |
| Input | PSM manual/automatic and configured A/B, or licensed Ellipse ASI cascading | Mode, selector, data present, measured rate, input fault and active port only when reported | Receiver service ID, moving picture and audio. Input lock alone does not identify A or B. |
| Frequency | Output frequency in MHz | Exact output Hz, unit step and native output path | Calibrated measurement at the attenuated test point. Keep RF, L-band, IF and LO distinct. |
| Symbol rate | ksym/s | Symbols/s, transport bit rate, frame length, pilots and roll-off | Receiver-reported symbol rate and error-free TS. |
| Standard and FEC | DVB-S or S2, constellation and permitted FEC | Native scheme, MODCOD, actual FEC and coupled rate | Decoder lock and demodulator parameters. |
| Level | dBm | Applied level setpoint and power mode, normal/reduced where supported | Calibrated meter with cable and attenuator losses recorded. |
| TX | Deliberate ON or priority OFF | Requested state, enable, operational state, carrier and modulation individually | RF detector or meter. Show Unknown if power is not measured. |
| Alarms | No automatic clear | Current faults separate from event history, sample source and UTC timestamp | Confirm the alarm transition on the native panel. |

Use exact integer base units or decimal arithmetic. Format MHz, ksym/s and dBm only at the boundary. Reject out-of-step and invalid combinations. Do not use a fixed RF frequency, symbol rate, output level or FEC as a default for both units. Select the uplink plan independently of the repeater downlink. Record the physical output, permitted uplink channel and receiver expectations privately.

## 4. Driver contracts

### PSM-3600

- Identify the fitted family and software with the installed device definitions and documented identity queries. The supplied RMCP code uses binary framing, unicast address, XOR, deadlines, ACK/NAK validation and fresh TCP sessions. Keep reads read-only. Store NAKs, protocol errors and timeouts as distinct results.
- Prior evidence includes rejected `TIm?`, `ERT?` and `TRr?` reads (Err023 or Err110). No universal A/B enums or write syntax are assumed. Verify selection against the panel, and verify the meaning and units of `DIR?`, `din?`, `CAs?`, `TTm?` and `txs?` before enabling each field. Never infer a command by changing punctuation.
- Fix commissioning recovery before reusing the old test. A prerequisite failure means zero writes. Journal each attempted change before sending it. After an uncertain result, read state before any recovery action. Never send blanket force-A or force-manual commands against an unknown state.
- With A fed and output confirmed off, snapshot the mode and A twice. If supported, request manual and confirm. Select B once, read twice, select A once, read twice, restore the initial mode and read both fields twice. Expect a data loss with an empty B. This qualifies configured selection only. Repeat separately with distinct marked sources to qualify the active path. Leave B open for the single-feed build.

### Ellipse 2000

- Use **Unit → Permissions**, **Inputs → ASI Input**, **Video Input**, **H.264**, **Transport**, **DSNG** and **Status** as reference displays. Confirm model, firmware, fitted output, DVB-S2 permissions, scheme and maximum permitted rate. Check Cascading and HD AVC separately.
- Obtain the vendor Ellipse MIB and MIB User Guide for that exact release. Record version, scalar or table index, object name, OID, access, type, scale, valid range, error behavior, persistence and verified read/write semantics. Begin with individual documented GETs. Do not guess OIDs, replay Web Manager requests or assume RMCP compatibility. Treat traps as a prompt to poll again.
- Isolate the output before power-up. Confirm no RF path to the PA. The manual lists default carrier Operational and remote power enabled. Check Carrier Off, Modulation Off, Remote Power 24 VDC Off and in-band 10 MHz Off locally. Verify zero DC before connecting test equipment. Confirm manual restore behavior after changes and check power-cycle behavior separately. Reduced still means carrier enabled.
- **B1** requires external-only service verification. If internal services cannot be excluded, hold B1 unavailable and retain A or verified B2. ASI loop-through does not establish routing to the modulator. **B2** transmits video from the local SDI input through the internal HD encoder. Any future standalone Diablo control of this non-ASI route needs a separate visibility decision.
- Map actual output frequency and calculated RF independently from converter LO and spectrum direction. Use one controlling rate at a time. The last configured symbol or transport rate governs. Re-read both, plus FEC, after each edit. Some values, including L-band power, can persist automatically. Capture and restore them even if Save was never pressed.

## 5. Service and operator behavior

Use one authenticated service and a long-lived per-device operation queue with an independent OFF mechanism. Preserve Diablo session and origin checks and the existing X-Portsdown-Control header. No client-supplied arbitrary commands, raw OIDs, host overrides or shell execution. Reject normal writes from peers, stale tabs and unconfirmed profiles.

| Proposed endpoint | Purpose |
|---|---|
| GET /api/asi/modulator | Read-only cached observations, capabilities, faults, age and verification state. |
| POST /api/asi/modulator/settings | One supported absolute change to an approved endpoint while confirmed off. |
| POST /api/asi/modulator/input | Verified driver-specific input or mode action only. |
| POST /api/asi/modulator/restore | Explicit restoration of a reviewed configuration snapshot, excluding any prior ON. |
| POST /api/asi/modulator/tx | Explicit confirmed ON with one-use authorization, or priority OFF pinned to the original endpoint. |

These routes are an integration proposal. Reconcile existing endpoint names before coding. Each driver advertises supported reads, supported writes, dependencies, native units and evidence for its exact firmware. A field may be local only, unsupported, read-only or verified writable. Track unsupported, unknown, pending, verified, mismatch, stale and fault conditions separately.

Start simulation with a 2 s poll and 6 s stale threshold. Tune from observed device latency. Use per-field timestamps, monotonic deadlines and a profile generation to discard late replies. The slow UI poll must never be the emergency shutdown timer. Display the last known value with age while stale. Do not show unknown as zero, locked or OFF. Stop ordinary page polling outside ASI. Recovery and urgent OFF survive route changes or browser loss.

## 6. Qualification and restoration

1. Simulate both devices. Inject malformed frames, bad checksums, NAKs, wrong identity, unsupported objects, wrong units, rate coupling, delayed ACK after an applied write, stale reads, duplicates, conflicting tabs and loss of the browser or daemon. Verify no normal writes on startup, save, route changes, presets or recovery from a stale connection.
2. Verify the independent local OFF path before enabling any write. Record the hardware path, confirmed dummy load, signal attenuation, output isolation and observer. Verify fresh OFF state twice. On initial live or unknown status, do not disturb an existing transmission.
3. Take a durable baseline of each affected value and dependency with raw and normalized units. Start a known service only when the ASI rate matches the modulator requirement. Never assume card or port index zero. Disable unproven actions individually.
4. With RF inhibited, test one reversible change at a time. Keep the original value, requested value, exact reply and two matching fresh reads after settling. Restore the baseline and verify it twice before proceeding. On mismatch or timeout, stop the sequence and reconcile state. Block ON while unresolved. Never retry a timed-out ON.
5. Only after separate authorization and an independent inhibit test, perform one supervised OFF → ON → OFF into the rated load. Verify the requested action, device state and measured RF separately. On failed OFF, use the independent cutoff and record the incident. End with carrier and RF off. Never restore a previous ON automatically.
6. Record operator, test ID, time, route, firmware, observed RF, alarms and exceptions on copies of sheet 27. Keep completed logs private. Release each function only after its own pass. Retain the read-only build as rollback, and verify all prior playout, LockAlert and PTT behavior remains unchanged.

## References

- [Harmonic Ellipse 1000/2000 guide v2.13](https://ai-sat.com/wp-content/uploads/2023/10/Harmonics.Ellipse_1K2K_2_13_UG.pdf) — management, permissions, ASI input, remote power, DSNG controls, rate coupling and operating mode.
- [Diablo DATV Studio](https://github.com/mathisono/Diablo-DATV-Studio/tree/feature/ptt-lockalert) — ASI and PTT integration baseline.
- Operator-supplied PSM RMCP v2 source, A/B test, front-panel photographs and prior PSM v3 commissioning handoff. Confirm protocol support against the specific deployed firmware.
