# W6CX • Revision K operator guide

Eight shared shortcuts appear directly below KEY 1–4 in Control. The Macros tab edits the same eight assignments. The standalone S3 starts with empty shortcuts and no triggers. The example assignments in the screenshots and offline preview do not load into hardware.

## Make a five-second ID

1. Use Ethernet or Hybrid and verify live upstream tallies. Direct RS-422 has no upstream or native macro path in this build. Follow the [station setup](hybrid.md) for wiring and receiver assignments, including the manual SDI 7 loopback.
2. With Auto paused and PTT released, configure the desired upstream key's fill and key sources, type, gain and mask. Check its picture independently. Station automation continues to own DSK 1. A shortcut should not reuse a media player needed for the station ID unless the two operations are designed to share it.
3. Select **Macros → 01 → Key overlay**. Name it **W6CX ID**. Set KEY 2 to **Timed**, the other keys to **Keep**, the hold to **5** seconds and the trigger to **Button only**. Save the shortcut. Run saved uses the committed assignment. An unsaved change disables this action.
4. Start **Video auto only**. Press shortcut 01 in Control and watch KEY 2. The timer starts after matching tally and acknowledgment. If KEY 2 was off, it comes on for five seconds and returns off. If it was already on it remains on. **End timed overlay** ends only the temporary portion early.
5. For a second example, set KEY 1 to **On**, all others to **Keep** and call it **Station bug**. Assign another pad with KEY 1 **Off**. These are absolute states, so a repeated press never toggles the bug unexpectedly.

## Actions and limits

| Action | Effect |
|---|---|
| Keep | Leave this upstream key alone |
| On or Off | Set the key directly and leave it there |
| Timed | Take an off-air key for 1–60 seconds. All timed keys in that shortcut use the same hold. |
| ATEM macro | Run a supported recorded slot after confirmation, only in manual with PTT released |
| Unassigned | Clear this button after confirmation |

Teal shortcuts send only absolute KEY 1–4 on-air commands in a single Ethernet packet per step. They do not edit fills, take Program or Preview, change DSKs, operate the fader, issue an M/E AUTO, reset receiver selection, or touch the PTT permit. Use the separate key cards for fill changes or fades. The physical watchdog and normal link and ID interlocks always apply. A tally confirms the ATEM key state, not its visible content.

One overlay runs at a time. Other shortcut starts and key edits are unavailable during its hold. A manual stop never reverses a latched On/Off action. If another operator removes a timed key, the controller relinquishes it when that change is observed. Avoid simultaneous key edits from other panels. On feedback loss, timeout or a new session, inspect the on-air keys. The controller will not replay an old sequence or guess whether the last command arrived. A graphic may remain on air until cleared manually.

## Optional automatic triggers

Each event may be assigned to one overlay. **Button only** is the default. Event actions remain available by button too. The controller runs them without an open browser. Configure with Auto paused, PTT released and the macro engines idle. Revising assignments uses a separate nonvolatile bank. Concurrent stale edits are rejected. Revert loads the current assignment.

- **RX 1–4 on Program** uses the enabled, qualified input's mapped source and actual Program readback.
- **Last receiver lost** uses the falling edge of the qualified receiver count.
- **10 s idle** and **70 s idle** follow the W6CX no-lock countdown. Other policies do not run that countdown.
- **DSK 1 on air** uses a rising tally, including a DSK take by another operator.

Triggers fire on new events in Auto. A condition already true on arming or reconnect is not replayed. If more than one event is eligible in a pass, the lowest pad number wins. Busy events are skipped. A short alignment window of up to 1.2 seconds accommodates Hybrid bus feedback. An expired or superseded event is dropped. Check the controller event log. The end of a pulse never extends the station idle timer.

## Stored ATEM macros

Amber assignments reference **slot numbers**. Verify the slot contents and name before running. A name can change and does not prove what commands are stored. Use the library at the bottom of Macros for playback, Continue at a user wait, Stop, recording into an empty slot, or ending a recording. Reported names are limited to 32 bytes. Only populated, supported slots can run. Recording can capture other switcher operations, so coordinate access and review the result in ATEM Software Control.

Firmware checks apply through the original Production panel and the shortcut and library paths. Native start, continue and recording require manual mode and confirmed PTT release. Stop may be requested to halt an existing macro. Do not resume Auto until the ATEM reports idle. If a command remains unconfirmed, inspect the switcher and restore feedback before attempting another operation. External ATEM panels can still change the switcher independently. In Hybrid both links must point to the same unit and the two buses must agree.

## Off-air acceptance

Keep RF isolated and disconnect the transmitter PTT lead for checkout. Use a separate monitor and independent cutoff. With Auto paused, verify across a restart that the eight assignments and their triggers persist. Check every used key and its fill. Compare slot numbers and names to the ATEM. Use only a known benign native slot to test playback, stopping and user waits.

With video Auto active, acquire RX 1 followed by RX 2. Trigger a timed overlay, remove RX 1 lock through its release delay and check Program 3 → 4 while the graphic remains up. Confirm RX 1 recovery does not steal Program. Repeat in Ethernet and Hybrid. Check a key already on air survives a timed action. Check native buttons and Production playback are blocked in Auto. Test stale feedback and verify no replay on reconnect.

On an isolated output fixture only, verify polarity, cutoff and actual OUT1 continuity with a meter or logger. Confirm no drop during a handoff, no timer extension from repeated overlays and normal watchdog release on a fault. Physical verification is required before service.
