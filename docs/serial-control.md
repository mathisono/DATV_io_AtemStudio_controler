# Direct ATEM control over RS-422

**Bench target:** LattePanda 3 Delta running Linux Mint → USB to full-duplex
RS-422 adapter → rear DE-9 **REMOTE** on the ATEM 1 M/E Production Studio 4K.
Use the switcher's GVG100 editor mode. The onboard Arduino still reads D4–D9
over internal USB. No Ethernet connection is required for the direct functions.

| Function | RS-422 | Ethernet |
| --- | --- | --- |
| Receiver alarms → Program | Yes, SDI 2–7 by default | Yes |
| Manual Program / Preview | Black, HDMI 1 and SDI 2–8 | Black and inputs 1–10 |
| Mix to selected input | Background dissolve at the switcher's MIX rate | Yes |
| DSK 1 | On, Off, Auto | On, Off, Auto |
| DSK 2 | No documented independent GVG100 command | On, Off, Auto |
| Generic CUT, AUTO and fade to black | Disabled | Yes |

**Status: simulated, not yet commissioned on this switcher.** The available
[ATEM GVG100 mapping](https://www.scribd.com/document/377565292/Atem-Gvg100-Commands)
is a legacy reference, not a firmware-specific guarantee. It identifies DSK 1;
EX 2 selects another M/E, not DSK 2. Crosspoint 9 is ambiguous and 10 is
not established. The direct driver rejects both. It never sends a substitute
DSK 1 command or retries an unconfirmed take over Ethernet.

## 1. Connect off air

1. In ATEM Software Control set the remote serial port to **GVG** (GVG100),
   not VISCA. Record the switcher firmware. If GVG is absent, stop and record
   the available settings. The front-panel keypad is for Aux selection.
2. Use an editor-to-switcher **four-wire RS-422** cable. Match adapter TX±
   to switcher RX± and adapter RX± to switcher TX±. Confirm both DE-9 pinouts
   before wiring; an RS-232 adapter, TTL UART or two-wire RS-485 link is unsuitable.
3. Set HDMI 1 for the Pi and SDI 2–7 for receivers 1–6. Verify 1080i59.94
   pictures. Set a MIX rate, exit Preview Transition, select background only,
   untie **both DSKs** and configure their fill/key sources. Serial cannot check
   DSK 2's tie. Keep it untied for the entire serial session.

## 2. Check the link before arming

Stop the controller service if running. From the repo root, identify the adapter
with `ls -l /dev/serial/by-id/`. Use its stable path, **not** the Arduino's.
The first command below reads status. The others change the switcher; run
one at a time with Program connected to a test destination.

```sh
atem_port=/dev/serial/by-id/REPLACE_WITH_RS422_ADAPTER
python3 linux/gvg100.py "$atem_port" status
python3 linux/gvg100.py "$atem_port" preview 7
python3 linux/gvg100.py "$atem_port" program 2
python3 linux/gvg100.py "$atem_port" mix 7
python3 linux/gvg100.py "$atem_port" dsk1_on
python3 linux/gvg100.py "$atem_port" dsk1_off
python3 linux/gvg100.py "$atem_port" dsk1_auto
```

Compare `status` and the multiview after each change. A write acknowledgment
does not confirm a picture. Check that the crossfade goes to receiver 6 without
a key change. AUTO reverses a key's state; check tally before repeating it.

## 3. Run the dashboard and automatic routing

Use the [Mint installation guide](lattepanda.md) to provision settings. Rebuild
the shared core. With the standalone utility closed, run:

```sh
python3 linux/build.py
python3 linux/controller.py --config config.local.json --atem-serial "$atem_port"
```

For systemd, set `DATV_ATEM_SERIAL=/dev/serial/by-id/REPLACE_WITH_RS422_ADAPTER`
in `/etc/default/datv-atem` and restart `datv-atem`. Both devices require
`dialout` access. Without this setting the normal Ethernet transport is used.
The standalone ESP32 builds use Ethernet or Wi-Fi for ATEM commands.

**Optional DSK 2:** To use both keyers while switching over RS-422, set the
same switcher's Ethernet address in Setup, connect its Ethernet port and add
`--dsk2-ethernet` (systemd: `DATV_DSK2_ETHERNET=1`). This explicitly enables a
second connection for DSK 2. The dashboard labels it **DSK 2 (IP)**.
Leave this disabled for serial-only operation.

Confirm the RS-422 indicator, then test Take and Mix to source. On-air actions
pause routing; Preview does not. Enable Auto only after verifying each receiver,
fallback and conflict mapping. Disconnect REMOTE: feedback must clear and Auto
must pause. After reconnect, compare Program and explicitly resume.

## If the switcher does not respond

- The driver opens **38400 8O1**, requests BREAK, selects `30h` and requires
  `84h`. Check GVG mode, wiring direction, adapter ownership and odd parity.
  The [Grass Valley Model 100 protocol](https://wwwapps.grassvalley.com/docs/Manuals/switchers/100/A75-087614-00.pdf)
  specifies 17–20 bit times of BREAK followed by at least two mark bits.
  USB drivers and Linux scheduling can change pulse length. Verify at the
  adapter if selection fails.
- Program and Preview use reads `41/42` and writes `C1/C2` at EX 1. The driver
  also requires valid lamp replies for transition, DSK 1 on-air and DSK 1 auto.
  An unexpected reply, timeout or rejected write closes the link. Record the
  actual reply and firmware before assuming this mapping matches the unit.
- MIX sets Preview, background mode and MIX, then checks those settings,
  transition status and the DSK 1 tie before pressing AUTO. If a check fails,
  the earlier Preview/style changes can remain; inspect the panel before retrying.
- A key lamp cannot prove fill/key validity. If the lamp changes without a graphic,
  check the sources, mask, gain, clip and actual Program monitor.
