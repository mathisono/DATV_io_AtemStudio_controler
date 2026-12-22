# W6CX automatic switching and transmitter supervision

In **Setup → Multiple-lock policy**, choose **W6CX · First lock + DSK 1 ID**. This is the default for new setups. Saved policies are preserved.
On M/E 1 choose [direct standalone S3 RS-422](s3-rs422.md) or Ethernet.
The timing below uses MP2 for Ethernet only. In S3 serial mode preload
Media Player 1 fill/key into untied DSK 1 and verify the still for both IDs.
At 1:10 the S3 fades DSK 1 on over fallback. A returning lock uses that ID
for five seconds from the live take. Without a return, OUT1 disarms at
4:10 and the controller requests DSK 1 off. Check the [serial test procedure](s3-rs422.md#off-air-acceptance).
Mint, Olimex and the generic ESP32 can run the
video sequence. Only a [standalone Waveshare S3](esp32-s3.md) controls OUT1.
In USB mode Mint owns the switcher; the S3 cannot key the transmitter.

## Prepare the ATEM

- HDMI 1: Raspberry Pi. SDI 2–7: six ProViews. SDI 8–9: spare.
  Patch the ATEM SDI Multi View output to SDI 10 for manual use. Keep
  input 10 audio off and leave it out of the eight small windows. Taking
  or previewing 10 nests the multiview in the selected bus pane. Use the
  Pi or Black for fallback. Overlapping locks never select the mosaic.
- Configure DSK 1 in ATEM Software Control, for example Media Player 1 fill/key
  with the station icon. Set its fade rate and leave it off air and untied.
  DSK 2 is independent. Reserve **Media Player 2** for a loaded ID clip.
  Check the first frame, audio and loop setting. Loop on repeats the clip;
  loop off plays once and returns to fallback when playback stops.
- Pick a no-lock fallback (Black by default; choose input 1 for the Pi).
  Confirm GPIO polarity, acquire and release times using **Setup → GPIO
  diagnostics**. A qualified contact does not prove video or RF quality.

## What happens

Video Auto starts paused. **Video auto only** (or **Resume auto**) does not
arm the transmitter. With no qualified inputs at startup the controller
takes fallback and does not start an idle countdown.

1. First qualified lock: request OUT1 only if explicitly armed. Fade DSK 1
   on at its preset rate. Wait until DSK 1 is on air and no longer moving,
   then cut Program to the earliest receiver still qualified. Five seconds after actual
   Program confirmation, fade DSK 1 off. An operator's already-on key is left
   on. Missing key feedback blocks the take; never retry a toggle manually
   without checking the tally.
2. Keep the first qualified receiver on Program. Additional receivers wait
   in arrival order, even during the opening ID. The lower IN number breaks
   same-sample ties. Priority and rotation settings do not affect W6CX.
   After qualified loss, take the oldest remaining lock without starting
   idle, releasing PTT or repeating the opening ID. A returning receiver
   joins the back. A brief loss inside the release filter keeps its place.
   Pending ATEM commands and transitions must settle.
3. Start the following clock only when the last **qualified** lock drops.
   The GPIO release filter (default 2 seconds) precedes this clock.

| Since last lock dropped | Program | Armed OUT1 |
| --- | --- | --- |
| 0:00–0:10 | Hold the last picture | Stay asserted |
| 0:10–1:10 | No-lock fallback | Stay asserted |
| 1:10 | Cue MP2, confirm playback, take MP2 fill on M/E 1 | Stay asserted |
| 4:10 | Return to fallback; stop any looping MP2 after the cut | Release and disarm |

A qualified return cancels the countdown. After the hold, a new session starts
with the ID. The countdown does not restart when a clip ends or loops. After
timeout video automation may continue; pause and explicitly arm again for PTT.
A missing clip or unconfirmed cue/play pauses Auto rather than taking an
unverified player. On manual takeover or a fault, inspect the actual key
and player before resuming: the controller does not undo a panel's settings.

## Record an off-air run

**Disconnect transmitter PTT and isolate Program from the on-air path.**
Run the sequence first with **Video auto only** or **Resume auto**. For a
second run using the standalone S3 and a test load, complete the
[OUT1 checks](#out1-bench-procedure) before arming. Start with all six inputs
unqualified. Use the measured acquire and release settings.

1. Open **Control → W6CX bench log** below the manual controls. Select
   **Start log** and leave this browser tab visible. Logging sends no commands.
2. Exercise the inputs below. Use the actual Program monitor and time the
   physical test load independently. Record the firmware commit, board revision,
   ATEM firmware, clip loop setting and the configured fallback with each run.
3. Select **Stop log → Save CSV** before reloading or leaving the page. Capture
   stops at ten minutes or 1,000 rows. The log lives only in this tab.

| Test | Expected observation | Measured time / result |
| --- | --- | --- |
| Boot with no lock | Auto paused, load off. Enabling video alone never keys OUT1. | |
| IN1 alone | DSK 1 on before SDI 2. Fade off five seconds after Program confirmation. | |
| Add IN2, then remove IN1 | Keep SDI 2 until IN1 clears, then cut to SDI 3. No ID repeat or PTT gap. | |
| Restore IN1, then drop it again | SDI 3 stays on Program throughout. | |
| Remove IN2 | Begin timing when the last qualified bit clears. Keep the last picture. | |
| 0:10 | Fallback on Program. Armed load stays on. | |
| 1:10 | Cue and start MP2. Program becomes 3020 after playback feedback. | |
| 4:10 | Armed load off, PTT disarmed. Check fallback and MP2 stop. | |
| Repeat with a return at 0:05 | Cancel idle and follow the qualified input without another ID. | |
| Repeat with a return during a looping clip | Fade the ID on, take the qualified route, then stop MP2. | |
| Release, Pause, network loss and reset, one per run | Verify physical release and no automatic rearm. | |

The CSV records roughly one sample per second. A brief fade or fault can fall
between polls. Use `elapsed_ms` for browser time and `uptime_ms` for the
controller clock. During idle, `250000 - idle_left_ms` gives the elapsed
idle time while `idle_left_ms` is positive. A zero value means the timer is
inactive. Boolean values are 1 or 0. Empty cells mean unavailable, including
PTT on video-only platforms. Rows marked `offline` or `hidden` flag a gap.
The log omits addresses, credentials, tokens, free text and receiver labels.

## OUT1 bench procedure

1. Disconnect the transmitter. Use an isolated test load and **independent
   normally-off hardware cutoff** in series with the request. Verify that
   expander P0 configured as input, including its pull-up, gives an OFF
   output during power-up, reset and loss of control. Do not arm if it doesn't.
2. Check the board revision, output common, external driver and actual P0
   active level with the load. OUT1 is a sinking output, not a dry relay
   contact. Select the measured P0 polarity at each arm. Never use an
   unverified polarity with a transmitter attached.
3. With Auto paused and a synchronized ATEM, verify that DSK 1 is off and
   untied. Verify the DSK graphic on serial or MP2 clip on Ethernet. Select **Arm PTT + Auto** and confirm.
   An existing qualified lock can assert OUT1 immediately. Observe the
   physical load independently; the dashboard is not an RF tally.
4. Exercise one, two, one, then zero qualified inputs. Time all three
   boundaries. Repeat with a new lock during the hold and during playback.
   Test **Release PTT**, Pause, manual takeover, lost Ethernet, a stalled
   controller loop, I²C failure and power cycling with the transmitter isolated.
   Require physical release and fresh manual arming after a fault.

**RELEASING** means the task has yet to confirm P0 input mode. **CHECK OUTPUT**
requires a physical check. If the I²C bus recovers, the task retries release
without re-keying. A previous supervision fault stays visible through Pause
and Release. Verify the output and cutoff before selecting polarity and
explicitly arming again. The dashboard shows the first condition blocking arm.

A separate task checks the switching loop's 500 ms lease and the idle deadline
on a nominal 20 ms cycle. The main loop checks for a gap of 100 ms or more
before replacing the previous GPIO timestamp. Feedback gaps, lost Ethernet, stale input polling, configuration,
manual on-air commands and Pause cancel the request. This is software supervision
on the same processor, not an independent interlock. An I²C failure, stuck
output or whole-board hang can leave a latched output active. Verify the
external cutoff even if the GUI reports a fault. No four-minute limit applies
while a receiver remains qualified; a welded contact needs other protection.

References: [Waveshare pin map](https://docs.waveshare.com/ESP32-S3-POE-ETH-8DI-8DO),
[expander address](https://docs.waveshare.com/ESP32-S3-POE-ETH-8DI-8DO/FAQ),
[TCA9554 registers](https://www.ti.com/lit/ds/symlink/tca9554.pdf),
[ATEM command index](https://atem.julusian.dev/commands).
