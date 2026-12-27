# W6CX • ATEM 1 M/E Production Studio 4K • Revision J

Use **Ethernet** when you need the widest control range. Use **Hybrid** when the GVG serial cable should carry receiver switching and station ID while the network runs upstream keys. The choice is saved in **Setup → Network → ATEM control** on the standalone Waveshare. Existing settings retain their transport. Saving setup pauses Auto and releases the PTT request. There is no automatic takeover or command replay between links.

## Which link does what?

| Function in this build | Ethernet | Hybrid | Direct RS-422 |
|---|---|---|---|
| Program, Preview, first-lock handoff | UDP, Black and 1–10 | GVG, Black and 1–8 | GVG, Black and 1–8 |
| W6CX opening ID | DSK 1 on UDP | DSK 1 on GVG | DSK 1 on GVG |
| W6CX idle ID | MP2 clip | DSK 1 over fallback | DSK 1 over fallback |
| KEY 1–4 on-air tally, cut, fill, fade | UDP | UDP | Unavailable |
| DSK 1 On, Off, Auto and status | UDP | GVG | GVG |
| DSK 2 and general production edits | UDP | UDP with restrictions below | Unavailable |
| M/E CUT, AUTO, MIX to a source, T-bar, fade to black, DSK 1 setup | UDP | Unavailable | Unavailable |
| Web dashboard | Wired LAN | Wired LAN | Wired LAN |

These are limits of this implementation. A GVG command table for another model lists some individual key operations. It does not establish the full four-key write and feedback set for this switcher. Keep GVG in control of the primary buses in Hybrid. The guarded key fade uses the Ethernet M/E engine internally. It does not expose an unrestricted M/E AUTO button in Hybrid. Keep both connections on the **same physical switcher**. A Program or Preview mismatch blocks Hybrid Ethernet edits. Matching values alone cannot identify a switcher.

## Station setup

1. For initial checks, isolate the transmission path, disconnect PTT from the transmitter and monitor the output independently. Leave any other automatic controller stopped. Use the board's standalone boot selection with field IN7 open and IN8 asserted before reset. Check that the board is the N16R8 ESP32-S3-POE-ETH-8DI-8DO. Do not short bare GPIO pins.
2. Connect the W5500 and ATEM to the control LAN. Use USB CDC at 115200 and send `?` to retrieve the S3 address and device-specific login locally. Open the S3 address in a browser. For Ethernet or Hybrid enter the switcher's real IPv4 address. ATEM control uses UDP 9910. The screenshots contain example data.
3. For Hybrid or Direct, keep the wired four-wire RS-422 transceiver on the existing IO1 TX and GPIO44 RX connection to REMOTE. Set the ATEM port to **GVG, 38400, 8 data bits, odd parity, 1 stop bit**. The onboard two-wire RS-485 port is not this interface.
4. Choose **W6CX · Multi View on SDI 7** in receiver mapping. Check first-lock policy, contact polarity, delays, fallback and disabled IN5/6. Save, then read back the settings after any reboot. This is an opt-in station profile. Older configurations can still assign a receiver to 7.

| ATEM input | Source | Automatic contact |
|---|---|---|
| 1 | PC1 • Raspberry Pi 4 on HDMI | None |
| 2 | PC2 • Diablo DATV / DTA-2178 on SDI | None |
| 3–6 | RX 1–4 in order | IN1–4 |
| 7 | ATEM SDI Multi View return | Manual only |
| 8–10 | Spare | None |

Exclude 7 from automatic routing, fallback, conflict and the small Multi View tiles. Disable audio follow on 7 and keep its audio off. Avoid returning the monitor into the picture through a key. Taking 7 manually can produce repeated nested images. The DTA-2178 ASI path to the modulator is separate.

## Operating keys during Auto

Use the four cards on **Control → Upstream keys**. An on-air indication comes from switcher feedback. It reports key enable state, not a check that the fill is valid or the graphic visible. Missing feedback shows UNKNOWN. Choose a source and press **Apply**. Applying to an on-air key changes its picture immediately. Check that fill and key source, type, mask and clip/gain are appropriate in ATEM Software Control before taking a key.

- **Cut on / Cut off** sets that upstream key directly. **Fade in / Fade out** uses the common 4, 8 or 12 frame selector, default 8. Only one key transaction runs at a time.
- The controller checks both DSK ties, their motion, the T-bar, fade to black, preview transition, and current/next transition layers. It temporarily selects MIX with only the requested key, verifies both layer masks and the rate, then requests AUTO. It checks the resulting tally and restores the previous selection, style and MIX rate when the controls still match. Never operate the same transition controls from another panel during the fade. If feedback is interrupted, inspect **Next Transition**, MIX rate, actual key tally and Program before another take.
- Upstream edits leave the routing mode and PTT permit alone. GPIO qualification, handoff order, idle cutoff and watchdog service continue. Routing has priority before a fade is launched. Once started, an M/E transition can briefly delay a take until the ATEM is ready. Use a key cut for timing-critical changes. Normal manual Program takes, manual DSK controls, other production edits and Setup saves retain their pause and release behavior.
- In Hybrid, loss of only the Ethernet ATEM session disables keys. Healthy GVG routing can continue. A lost management LAN, stale primary feedback, missing ID prerequisites or a supervision fault can still release PTT. **Release PTT** remains available from a working dashboard. A requested output is not proof of physical transmission. Keep the independent cutoff in place.

## Off-air acceptance checklist

1. With the transmitter disconnected, set DSK 1 to the station graphic, both DSKs untied, DSK 1 off, T-bar home and transition preview off. Verify the MP2 clip for the Ethernet W6CX policy. Use DSK 1 for both IDs in Hybrid. Check Program, Preview, DSK and all four upstream tallies against ATEM Software Control.
2. Start **Video auto only**. Qualify IN1 then IN2. Confirm Program 3 stays selected. Test each key's fill, cut and fade in and out. Program and Preview should stay put. Verify only that key changes, both DSK ties remain clear and previous transition settings return.
3. With both receivers qualified, time IN1 loss so that its release delay expires during a fade. Confirm Auto stays active, Program transfers to 4, IN1 recovery does not steal the picture and the ID does not restart. Check the picture on a separate monitor. Repeat in the other transport mode.
4. In Hybrid, interrupt only the ATEM network session while leaving the S3 dashboard LAN and GVG operational. Expect unknown tallies and disabled key buttons. Verify a GVG handoff and fresh feedback on reconnect. Verify no surprise take or repeated fade. Check the tie interlock and a blocked transition too.
5. Only on a disconnected test fixture with verified polarity and independent cutoff, monitor OUT1 electrically. Check that key operations neither pulse nor extend PTT, manual release works, and loss of the primary link or watchdog service produces release. With no qualified receivers, check the W6CX hold, fallback and a 250-second idle release. Keep RF isolated until the entire checkout passes.

## References

- [Blackmagic ATEM Production Studio Switchers manual](https://documents.blackmagicdesign.com/UserManuals/ATEM_Production_Studio_Switchers_Manual.pdf) covers next-transition layers and upstream keys.
- [HTLAB GVG-100 reference](https://htlab.net/computer/protocol/gvg-100/) records a Television Studio HD implementation. Use it only as a guide for bench research.
- See the source under `lib/AtemClient`, `include/S3Remote.h`, `include/Gvg100.h` and `src/main.cpp` for the actual command limits and readback checks.
