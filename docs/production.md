# Production controls over ATEM Ethernet

Use **Production** on the Waveshare ESP32-S3-POE-ETH-8DI-8DO in
[standalone mode](esp32-s3.md) or on the [LattePanda](lattepanda.md) with
Ethernet selected for the switcher. In S3 USB input mode, Mint runs the dashboard
and owns the ATEM session. The Olimex and generic ESP32 builds use the same code.
The target is M/E 1 on the **ATEM 1 M/E Production Studio 4K**.

- **Control** still handles Preview, Program, Cut, Auto transition, Mix to source,
  FTB, DSK on/off/auto and receiver automation. To crossfade, set the Mix rate in
  **Production → Transitions**, check the reported frames, untie both DSKs and
  use **Mix to source**. For other effects set Style and Layers, then use
  **Auto transition**. Resume Auto is a separate receiver-routing command.
- **Production** shows live values next to editable ones. Select a target,
  change one field, then **Apply**. A successful send pauses receiver automation.
  On-air changes, including T-bar, audio, macros and key adjustments, can affect
  the output immediately. The switcher owns these settings.
- A dash means no current reading. Controls need matching feedback in this
  session. Monitor-only mode, a pending command or a lost connection disables
  writes. Direct GVG100 operation, including the optional DSK 2 Ethernet path,
  does not enable this panel. No fallback to another transport.
- Switcher-reported properties are a prerequisite, not proof that every source,
  shared DVE resource or effect is available. Verify the returned state. The
  panel does not upload media, transfer macro files or set the video standard.

## Command reference

Send one authenticated [POST /api/action](api.md) with a CSRF token:

```json
{"action":"production","control":"mixRate","target":1,"value":30}
```

Use the case-sensitive names below. Both numbers are integers; targets start
at **1**, including singleton controls. Read `atem.production.mixRate[0]` in
`GET /api/status` for the example above. Unknown readings are null or omitted.
An ACK only confirms transport. Never retry a macro or motion blindly.

Switches use 0 off / 1 on. Rates are **1–250 frames**. A **video** source is
0 Black, 1 Pi HDMI, 2–10 SDI (receivers default to 2–7), 1000 bars, 2001/2002
colors, 3010/3011 player 1 fill/key or 3020/3021 player 2 fill/key. A **route**
also permits 10010 Program and 10011 Preview. Only use sources supported by
the destination. The normal Program/Preview selector stays at 0–10.

### Routing

| Control | Target | Value | ATEM |
|---|---|---|---|
| `aux` | 1–3 | route | CAuS |
| `colorHue`, `colorSat`, `colorLuma` | 1–2 | hue 0–3599 tenths of a degree; others 0–1000 tenths of a percent | CClV |
| `window` | 1–8 | route for a small pane (wire windows 2–9) | CMvI |
| `layout`, `swap` | 1 | 0 top, 1 bottom, 2 left, 3 right; swap PGM/PVW switch | CMvP |

Layout and swap use the reported protocol version. The payload and layout
encoding change at 2.28. These controls use the first multiviewer.

### Transitions — target 1

| Control | Value | ATEM |
|---|---|---|
| `style`, `layers` | 0 Mix, 1 Dip, 2 Wipe, 3 DVE, 4 Stinger; layers 1–31, sum BG=1 and USK 1–4=2/4/8/16 | CTTp |
| `rehearse`, `position` | preview switch; T-bar 0–9999 in hundredths of a percent | CTPr, CTPs |
| `mixRate`, `ftbRate` | rate | CTMx, FtbC |
| `dipRate`, `dipSource` | rate; video | CTDp |
| `wipeRate`, `wipePattern`, `wipeSource` | rate; pattern 0–17; border video | CTWp |
| `wipeWidth`, `wipeSoft`, `wipeReverse` | 0–10000 hundredths of a percent; reverse switch | CTWp |
| `dveRate`, `dveStyle`, `dveReverse` | rate; effect 0–34; reverse switch | CTDv |
| `dveFill`, `dveKey`, `dveKeyEnable` | two video sources; switch | CTDv |
| `stingerPlayer`, `stingerPreroll`, `stingerDuration`, `stingerTrigger`, `stingerRate` | 0 none or 1–2 player; three frame counts 0–65535 (duration at least 1); mix rate | CTSt |

### Keys

Replace `usk` with `dsk` for the same property on a downstream key.
Targets: 1–4 upstream, 1–2 downstream.

| Control | Value | ATEM upstream / downstream |
|---|---|---|
| `uskFill`, `uskKey` | fill and key video sources | CKeF, CKeC / CDsF, CDsC |
| `uskMask`, `uskTop`, `uskBottom`, `uskLeft`, `uskRight` | switch; top/bottom ±9000, left/right ±16000, all edges in thousandths | CKMs / CDsM |
| `uskPremult`, `uskClip`, `uskGain`, `uskInvert` | premultiply switch, clip/gain 0–1000, invert switch; luma properties on USK | CKLm / CDsG |

| Specific control | Value | ATEM |
|---|---|---|
| `dskTie`, `dskRate` | tie switch; rate | CDsT, CDsR |
| `uskAir`, `uskType`, `uskFly` | on-air switch; 0 luma, 1 chroma, 2 pattern, 3 DVE; fly switch | CKOn, CKTp |
| `chromaHue`, `chromaGain` | 0–3599; 0–1000 | CKCk |
| `uskPattern`, `patternSize` | pattern 0–17; size 0–10000 | CKPt |
| `uskWidth`, `uskHeight`, `uskX`, `uskY` | size 0–99990; position ±1000000, all in thousandths | CKDV |
| `flyTo` | 1 A, 2 B, 3 full screen; requires fly enabled and prepared keyframes | RFlK |

### Media, macros and audio

| Control | Target | Value | ATEM |
|---|---|---|---|
| `media` | 1–2 | 1–32 still, 101–102 clip, limited to reported pool capacity | MPSS |
| `playing`, `loop`, `rewind` | 1–2 | play/pause and loop switches; rewind 1; clip required | SCPS |
| `macro` | 1 | run slot 1–100, stop 0, continue −1 only while waiting | MAct |
| `macroRecord` | 1 | start an empty slot 1–100 as W6CX, stop recording 0 | MSRc, MAct |
| `audioMix` | 1–14 | 0 off, 1 on, 2 audio follows video (1–10 only) | CAMI |
| `audioGain`, `audioPan` | 1–14 | gain 0–65535; balance ±10000 | CAMI |
| `masterGain`, `masterPan` | 1 | same scales as channel gain and balance | CAMM |

Classic mixer targets 1–10 are embedded audio; 11–14 map to wire IDs 1001,
1101, 2001 and 2002 respectively. Only reported channels can be changed.
The UI shows 32768 as 0 dB, mute as −90 dB and balance divided by 200.

`pool` reports capacity [stills, clips], not which media are loaded. `macroSlots`
reports 0 unknown, 1 empty, 2 recorded, 3 unsupported operations. Runs require
state 2; recording requires state 1. Both require idle playback and recording
feedback. Confirm the slot in ATEM Software Control before starting; actions
on other panels can also be recorded. `macro` and `macroRecord` report 0 idle
or the active slot. `macroWaiting` indicates a user wait. `flyTo` is a trigger;
confirm movement visually.

## Off-air checkout

1. Isolate Program and any live AUX feeds. Record the model, installed firmware
   and protocol version. Save the current switcher settings and macros.
2. [Start Mint with --monitor-only](lattepanda.md#debug-with-atem-software-control).
   In ATEM Software Control change one AUX and one key setting. Check that
   Production follows both and cannot send. For standalone testing, stop Mint
   and boot the Waveshare in standalone mode. Use one automation host at a time.
3. With control enabled, keep Auto paused. Route AUX 1 to the Pi and then to
   input 2. Verify both pictures and that Program did not change. Test a
   30-frame Mix off air. Check multiview, each key and audio against Blackmagic.
4. Use prepared media and a known harmless macro. Verify Stop and Continue
   before recording into a confirmed spare slot. Check the physical result
   and restore your settings.
5. Disconnect Ethernet. Values should clear and writes should lock. Reconnect,
   wait for feedback and verify no old edit is replayed. Resume Auto explicitly
   only after checking the receiver routes and Program.

Reference: [Blackmagic developer resources](https://www.blackmagicdesign.com/developer/products/atem/resources),
[community command index](https://atem.julusian.dev/commands),
[transport and tests](../lib/AtemClient/README.md) and the
[exact field map](../lib/AtemClient/src/Production.cpp). The controller uses
the community UDP protocol. Installed firmware still needs bench verification.
