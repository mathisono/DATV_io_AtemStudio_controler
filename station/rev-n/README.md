# W6CX ATV station controller • Revision N

Bench build for the Waveshare ESP32-S3-POE-ETH-8DI-8DO with 16 MB flash and W5500. Based on the saved M-TCP build. See TCP_SETUP.md for Diablo PTT setup and the off-air checkout. Keep the transmitter physically disconnected during checkout. This project has not been deployed to the station.

## Source map

| Source | Ready | ATEM | Role |
| --- | --- | --- | --- |
| PC1 • Pi 4 | IN1 / GPIO4 via K3 | HDMI 1 | Start or join. KEY 3 fill |
| PC2 • Diablo | LockAlert TCP over Ethernet | SDI 2 | Join only with future DekTec SDI output. IN2 stays open. |
| RX1 | IN3 / GPIO6 | SDI 3 | Start or join. KEY 1 fill |
| RX2 | IN4 / GPIO7 | SDI 4 | Join |
| RX3 | IN5 / GPIO8 | SDI 5 | Join |
| RX4 | IN6 / GPIO9 | SDI 6 | Join |

IN7 is spare. Connect a maintained switch from IN8 to input DGND. The first stable position is a baseline only. After that, closing for 50 ms requests Auto and opening for 50 ms selects Manual. The latest switch change or web command wins. The desk shows the physical position separately from the effective mode. Loop the built-in SDI Multi View output to SDI 7.

## Rules for this build

- A commissioned desk boots to Auto with OUT1 disarmed, waiting for current ATEM tallies. Manual cancels pending Auto and requests release. Use Ethernet for ATEM control. Apply the six-source profile in Setup. Confirm MP1 artwork, DSK 1 untied, KEY 1 fill 3, KEY 3 fill 1, KEY 4 artwork, initial Program, audio and geometry. A missing or changed required fill blocks Auto. Check physical OUT1 release after a fault.
- Each source qualifies for 50 ms on both edges. RX1 or PC1 must qualify first alone. Tied or blocked starts require clearing the sources and restarting. A lone qualified starter takes Program with DSK 1 following tally. Arming PTT is a separate operator action.
- A second qualified source takes SDI 7 with DSK 1 off. RX1 present means KEY 1. With PC1 and no RX1 use KEY 3. With both, show only KEY 1 with PC1 pinned to Preview, even if a third source joins. Otherwise the newest surviving source goes to Preview. No KEY 2. With neither starter present, two or more joined sources can continue with no upstream keys.
- Returning to PC1 alone goes direct immediately with DSK 1. RX1 alone after Multi View holds SDI 7 with RX1 on Preview, KEY 1 and KEY 4 for 60 seconds. A new lock cancels the hold. Expiry takes RX1 direct with DSK 1. A single remaining joined PC2 or RX2–4 can carry an existing session directly.
- Last qualified loss requests MP1 fill 3010 immediately and begins a 120 s idle timer. A new valid starter cancels it. At expiry PTT releases and disarms. Video automation can continue. Select Manual and re-arm as required. This is an idle timeout. An active source may hold PTT indefinitely unless an independent hardware cutoff intervenes.
- Revision N replaces the second GPIO state only inside this profile. It never adds remote arming to the ready endpoint. Manual key and macro commands are blocked during Auto. Closing a browser does not stop the controller.
- Prior docs and Advanced modes are legacy references. The other build targets do not implement this Revision N installation.

## Build and validation

Run `pio run -e esp32-s3-w5500` from this directory. Specify this exact environment. The default targets a different board. The GUI is embedded. The bundled app-only binary assumes the matching partition table. A full factory image contains bootloader at 0, partitions at 0x8000, and app at 0x10000. Full images can overwrite configuration. Back up the existing device before any installation.

Run `python3 scripts/test_native.py`, `sh test/settings/check.sh` with the PlatformIO library present, `npm ci && npm test`, `python3 test/web/receiver_preview.py` with Playwright and Chromium. The offline HTML preview simulates the logical PC2 source after admission. It does not run a network lease or drive hardware. It starts with RX1, RX2 and PC2. Drop all, click PC1, RX2, then RX1 to see KEY 3 switch to KEY 1 and PC1 Preview.
