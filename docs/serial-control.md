# ATEM serial control

Connect the operator’s serial device to the **controller**. The controller uses
its existing Ethernet connection to the ATEM 1 M/E Production Studio 4K.
These ASCII commands are not the GVG100/VISCA protocol on the switcher’s
RS-422 REMOTE port. Do not send them to the onboard Arduino.

Use **115200 baud, 8 data bits, no parity, 1 stop bit**, no flow control.
Send one command per line (CR, LF or CRLF). Wait for the reply. The local
port is optional and has no login; connect only a trusted operator device.

| Send | What happens on M/E 1 |
| --- | --- |
| `PGM 2` | Take receiver 1 directly to Program. |
| `PVW 7` | Put receiver 6 on Preview. |
| `CUT` | Perform the switcher’s CUT with the existing Preview and next-transition setup. |
| `MIX 1` | Crossfade the background to the Raspberry Pi at the current MIX rate. |
| `MIX 7 30` | Crossfade to SDI 7 over 30 frames. The new MIX rate stays set. |
| `DSK1 ON` / `DSK1 OFF` | Immediately put downstream key 1 on or off air. |
| `DSK2 ON` / `DSK2 OFF` | Immediately put downstream key 2 on or off air. |
| `DSK1 AUTO` / `DSK2 AUTO` | Fade that key on or off at its configured DSK rate. |
| `STATUS` | Read current Program, Preview, transition, DSK tallies and routing mode. |

Use the **ATEM input number**: 0 Black, 1 HDMI Pi, 2–7 SDI receivers,
8–10 spare SDI. Commands are case-insensitive; use single spaces. The optional
MIX rate is 1–250 frames. Set DSK fill, key, clip, gain and rates in ATEM
Software Control before use. Leave both DSK TIE buttons off for `MIX`.
MIX selects the requested Preview, MIX style and BKGD only, then runs AUTO.
Those selections affect the panel too. A regular `CUT` honors the panel's
selections, including ties. Use `PGM` for a direct source change.

**All on-air commands, including DSK, pause receiver automation.** Preview and
STATUS leave it alone. Resume Auto explicitly from the dashboard after checking
the picture. No serial command arms automatic routing.

## Enable one controller

**LattePanda / Mint:** leave `serialDevice` on the internal Arduino.
Use a second USB serial adapter matched to the external device’s electrical
interface. With the service stopped, replace the example path with its stable
device link and run from the repository root:

```sh
python3 linux/build.py
python3 linux/controller.py --config config.local.json \
  --control-serial /dev/serial/by-id/REPLACE_WITH_OPERATOR_ADAPTER
```

For the [installed service](lattepanda.md), put
`DATV_CONTROL_SERIAL=/dev/serial/by-id/REPLACE_WITH_OPERATOR_ADAPTER`
in `/etc/default/datv-atem` and run `sudo systemctl restart datv-atem`.
Remove the setting and restart to disable it. The service reopens a disconnected
adapter and discards buffered data on open or after a host stall of one second.

**Standalone ESP32:** first commission the [normal image](deployment.md) and
record the dashboard password. Then upload the matching `esp32-poe-iso-serial`
or `esp32dev_wifi-serial` environment without erasing settings. Example:

```sh
pio run -e esp32-poe-iso-serial -t upload
```

Use the USB programming port (UART0). The serial images replace application
diagnostics and the password printout with command replies. Opening the port
may reset the board; wait for boot and use `STATUS` to check the link.
Restore the standard image for normal serial logging. No receiver pins change.

## Off-air checkout

1. Verify the Pi on HDMI 1 and the six receiver pictures on SDI 2–7. Keep
   Program off air. Send `STATUS`. Example reply:
   `OK PGM 1 PVW 2 TRANS 0 DSK1 OFF DSK2 OFF MODE MANUAL`.
2. Send `PGM 2`, then check Program and `STATUS`. Send `MIX 7 30`. Confirm
   a dissolve to receiver 6, with neither key changing. Wait for `TRANS 0`
   and the requested Program number before the next cue.
3. With known fill/key signals, test each DSK independently using ON, OFF
   and AUTO. Compare both dashboard tallies and the physical output.
4. Disconnect Ethernet and check that a new command returns `ERR OFFLINE`
   once link loss is detected. Reconnect and verify no delayed take.

`OK SENT` means the command went to the transport. It is **not** confirmation.
`STATUS` shows `?` for unavailable feedback and `MOVING` during a key fade.
If a reply is lost, check status before sending anything else; CUT and DSK AUTO
can reverse a previous action.

| Error | Operator action |
| --- | --- |
| `OFFLINE` / `RECONNECT` | Wait for synchronized feedback. A pending automatic take may have forced a session reset. Check Program. |
| `DSK_TIED` / `PREVIEW_TRANS` | Turn off both DSK ties or exit transition rehearsal, then verify the setup. |
| `FEEDBACK` | Check switcher state and protocol version. The required key or transition data has not arrived. |
| `BUSY` / `NOT_SENT` | Check the current transition, pending commands and link. No later take is scheduled. |
| `SOURCE` / `RATE` / `SYNTAX` / `FRAME` | Correct the line. Use printable ASCII, up to 47 characters, with no gap longer than two seconds. |
