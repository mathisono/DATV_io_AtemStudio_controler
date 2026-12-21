# W6CX automatic switching and transmitter supervision

In **Setup → Multiple-lock policy**, choose **W6CX · DSK 1 ID + SDI 10
multiview**. This is the default for new setups. Saved policies are preserved.
Use ATEM Ethernet on M/E 1. Mint, Olimex and the generic ESP32 can run the
video sequence. Only a [standalone Waveshare S3](esp32-s3.md) controls OUT1.
In USB mode Mint owns the switcher; the S3 cannot key the transmitter.

## Prepare the ATEM

- HDMI 1: Raspberry Pi. SDI 2–7: six ProViews. SDI 8–9: spare.
  **SDI 10 must carry a real external multiview picture** at the switcher
  standard. Do not include this return in its own composite. Preview it first.
  The controller does not synthesize a multiview or detect the return signal.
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
   then cut Program to the latest qualified route. Five seconds after actual
   Program confirmation, fade DSK 1 off. An operator's already-on key is left
   on. Missing key feedback blocks the take; never retry a toggle manually
   without checking the tally.
2. One lock selects that receiver. Two or more select SDI 10 immediately
   after qualification, without a five-minute conflict delay. Return to the
   remaining receiver when only one qualifies. The opening ID is not repeated
   for each change. In-flight ATEM requests and transitions must settle.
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
   untied and MP2 reports a clip. Select **Arm PTT + Auto** and confirm.
   An existing qualified lock can assert OUT1 immediately. Observe the
   physical load independently; the dashboard is not an RF tally.
4. Exercise one, two, one, then zero qualified inputs. Time all three
   boundaries. Repeat with a new lock during the hold and during playback.
   Test **Release PTT**, Pause, manual takeover, lost Ethernet, a stalled
   controller loop, I²C failure and power cycling with the transmitter isolated.
   Require physical release and fresh manual arming after a fault.

A separate task checks the switching loop's 500 ms lease and the idle deadline
every 20 ms. Feedback gaps, lost Ethernet, stale input polling, configuration,
manual on-air commands and Pause cancel the request. This is software supervision
on the same processor, not an independent interlock. An I²C failure, stuck
output or whole-board hang can leave a latched output active. Verify the
external cutoff even if the GUI reports a fault. No four-minute limit applies
while a receiver remains qualified; a welded contact needs other protection.

References: [Waveshare pin map](https://docs.waveshare.com/ESP32-S3-POE-ETH-8DI-8DO),
[expander address](https://docs.waveshare.com/ESP32-S3-POE-ETH-8DI-8DO/FAQ),
[TCA9554 registers](https://www.ti.com/lit/ds/symlink/tca9554.pdf),
[ATEM command index](https://atem.julusian.dev/commands).
