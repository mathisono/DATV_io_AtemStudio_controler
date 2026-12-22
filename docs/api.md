# Local HTTP API

The Linux target serves these control/status endpoints and dashboard on port 8080 by default. It adds `arduino` (D4–D9) or `esp32s3` (IN1–IN6) freshness and `capabilities` flags. Both targets expose per-input `known` and `asserted`; Linux unknown levels/assertion/qualification are null. Linux networking stays in the OS; `/api/reboot` is not exposed. Serial identity is configured locally. See [LattePanda details](lattepanda.md).

The standalone ESP32 serves HTTP on port 80. On the [S3](esp32-s3.md), `capabilities.wiredOnly` is true; its USB input role has no HTTP server. Every route uses HTTP Basic authentication:
username `admin`, device password printed over USB serial and saved in NVS. HTTPS
is not implemented; use a controlled local network. All write requests require
`Content-Type: application/json` and `X-CSRF-Token` copied from a current
`GET /api/status` response. A new boot generates a new token. Credentials and
tokens are not URL parameters.

## Routes

| Method and path | Request | Result |
| --- | --- | --- |
| `GET /` | — | Embedded dashboard |
| `GET /api/status` | — | Current network, alarm, controller and ATEM feedback state, plus configuration and CSRF token |
| `POST /api/mode` | `{"mode":"auto"}` or `{"mode":"manual"}` | Resume/pause automatic routing |
| `POST /api/action` | See actions below | Send a manual switcher command |
| `POST /api/config` | Full configuration object, plus optional new passwords | Validate and save configuration; pause Auto |
| `POST /api/reboot` | `{}` | Reply, then restart after approximately 500 ms |

All successful writes return `{"ok":true,"message":"..."}`. A successful action
means accepted for transport, not confirmed on-air. Poll status for actual
Program/Preview feedback. JSON errors return `{"ok":false,"error":"..."}` with
an appropriate non-2xx status. Authentication failures use the browser's Basic
authentication challenge. A disconnected/busy command is rejected rather than
stored for later execution.

On Mint, [monitor-only startup](lattepanda.md#debug-with-atem-software-control)
reports `capabilities.monitorOnly: true` with `mode: "manual"`. Authenticated
`POST /api/action` and `POST /api/mode` return HTTP 409 even with a valid token.
`POST /api/config` can change local settings but cannot exit monitor mode.
Restart the host process without that option to permit switching.

## Manual actions

```json
{"action":"program","source":2}
```

`program`, `preview` and `mix` accept an integer `source` from 0 (Black) through 10
over Ethernet, or through 8 over [direct RS-422](serial-control.md). `mix`
targets the specified Preview source, selects background MIX and uses the
switcher’s current rate. Untie both downstream keys first.

`dsk1_on`, `dsk1_off`, `dsk1_auto` and the corresponding `dsk2_*` actions
operate preconfigured keys. AUTO fades a key in or out. DSK 2 requires
Ethernet; in direct mode explicitly enable `--dsk2-ethernet`. The controller
rejects generic `cut`, `auto` and `ftb` in direct mode.

Use ATEM input numbers, not receiver numbers: 1 is Raspberry Pi HDMI,
2–7 are the receivers, 8–9 are spares and 10 is the manual ATEM multiview loopback.
`cut`, `auto`, and `ftb` do not take a source. All actions except `preview` pause
automatic routing. `auto` means the ATEM's configured transition; it does not
enable this controller's automatic routing. Use `/api/mode` for that.

`ftb` toggles Fade to black using the ATEM command. It is not a request to set an
absolute FTB state, so clients must not blindly repeat the HTTP request after an
ambiguous response. Consult the reported feedback before another operator action.

### Production controls (Ethernet)

```json
{"action":"production","control":"aux","target":2,"value":10010}
```

This routes Program to AUX 2. See the [control names, units and limits](production.md).
`target` is one-based, `value` is an integer. Read the corresponding element of
`atem.production` in status; missing or null means unknown. HTTP 400 indicates
invalid arguments, 409 indicates unavailable feedback, pending work or a mode
interlock. An accepted change pauses automation; no action is queued for later.

## Direct Waveshare REMOTE

When `capabilities.s3Remote` is true, `config.atemTransport` selects
`ethernet` (default) or `rs422`. Omitting the field preserves the selection.
In RS-422 mode the S3 accepts only Program, Preview (0–8) and DSK 1
On, Off or Auto. The Mix and optional Ethernet DSK 2 options above are
Linux-specific in serial mode. GVG100 returns `atem.version` zero.
Require the measured key status with `atem.dsk[0].tied` false.
Direct S3 W6CX uses that key for both IDs. Include `keyIdVerified: true`
in the arm request after visually checking the preloaded DSK 1 graphic.
See [cable, limits and watchdog tests](s3-rs422.md).

## W6CX

See the [sequence, arming prerequisites and off-air checks](w6cx.md).
`automatic.id` and `automatic.idle` describe the current step. After losing
the last qualified input, `idleRemainingMs` counts down from 250000,
including the 10-second hold. Zero means no idle sequence.
With several qualified contacts, W6CX reports `automatic.reason` as
`first_lock`. The earliest surviving qualified receiver stays selected.
Use `atem.program` for the confirmed picture. A second lock never requests SDI 10.

Only standalone Waveshare exposes `ptt` and authenticated `POST /api/ptt`.
Supply `action` = `arm` with boolean `activeHigh` (verified expander P0 level)
and `verified` = true to start Auto with OUT1 supervision. `action` = `release`
pauses Auto and requests release. `/api/mode` cannot arm PTT.

| Status field | Interpretation |
| --- | --- |
| `ready` | All software conditions for an explicit arm are met. The endpoint checks them again on each request. |
| `blockedBy` | First reason arming is unavailable, or an empty string. |
| `armed` | The watchdog accepts routing requests. It can be armed with no qualified receiver. |
| `applied` | The output task last applied an active request. A false value alone cannot establish release. |
| `released` | The task verified P0 input mode while disarmed. False during arming, active drive or unconfirmed release. |
| `fault` | Supervision tripped or OUT1 is unavailable. A past fault can remain visible with `ready` true after recovery. |

The expander reports its register state only. Verify the actual load and
independent cutoff separately. A fresh explicit arm clears a previous fault
after recovery. The [bench log](w6cx.md#record-an-off-air-run) reads ordinary
dashboard status polls and adds no control requests.

## Configuration

Start with the `config` object returned by status, edit it, and send the complete
object. Ordinary configuration writes do not return stored passwords.

| Field | Type/range |
| --- | --- |
| `atemIp` | Numeric unicast IPv4 string; empty disables the configured destination |
| `hostname` | 1–31 letters/digits/hyphens; hyphens cannot be first/last |
| `wifiSsid` | String, 0–32 bytes |
| `wifiPassword` | Optional new 8–63 character password; blank/omitted preserves the current one |
| `clearWifiPassword` | Optional boolean; `true` explicitly clears the saved Wi-Fi password and cannot accompany a nonempty new one |
| `adminPassword` | Optional new 12–63 character password; blank/omitted preserves the current one |
| `acquireMs`, `releaseMs` | Integers, 0–60,000 |
| `switchIntervalSec` | Integer, 1–86,400 |
| `multiPolicy` | `w6cx` (Ethernet or direct S3 RS-422, SDI 10 reserved), `round_robin`, `priority` or `conflict` |
| `conflictSource`, `fallbackSource` | Integers, 0–10 (Black, Pi or SDI) |
| `respectExternalControl` | Boolean |
| `inputs` | Exactly six objects, in physical alarm-channel order |

Each `inputs` entry contains `label` (1–32 bytes), `source` (2–10), `priority`
(1–6), `enabled` (boolean), and `activeHigh` (boolean). Enabled entries must use
different source numbers. Input 1 is reserved for the Pi. Priority ties are
allowed. GPIO pins are board-profile constants and cannot be changed through JSON.
The [v1 to v2 route shift](../README.md#atem-input-map) only applies when
loading stored settings. API callers must always send the new source numbers.

A saved configuration returns `rebootRequired` and `reauthRequired`. Network and
hostname changes are applied at restart. A changed admin password takes effect
immediately for HTTP authentication; restart also applies it to the setup AP.
Input policy/mapping changes apply after saving, with automation paused.

## Status

The status object contains:

- `csrfToken`, `uptimeMs`, `board`, `mode` (`auto` or `manual`).
- `network`: uplink address/interface/link plus setup AP address and SSID if active.
- `atem`: configured/connected flags, actual Program and Preview source IDs,
  transition/FTB feedback, product/version, transport status and error counters.
  `transport` identifies Ethernet or RS-422; `maxSource` is 8 for RS-422.
  `dsk` contains DSK 1 and 2 feedback in order. Each item is `null` if
  unavailable, otherwise an object with `onAir` and `inTransition` booleans.
  Program/Preview are `null` without synchronized feedback. Product/version can
  remain diagnostic historical data after loss of connectivity.
- `automatic`: desired source, reason code, qualified count, policy time remaining.
  Desired source is `null` while paused.
- `inputs`: six raw electrical levels and qualified states plus their mappings,
  enabled flags, GPIO numbers and qualification timers. Input `index` is zero-based.
- `events`: bounded recent event list, newest first. Timestamps are uptime values,
  not wall-clock times. Event timestamps use the wrapping 32-bit firmware clock.
- `config`: saved configuration, `wifiPasswordSet` flag, and no password values.

The protocol version integer is ATEM's encoded protocol version, not the desktop
software release number. `lastRxMs` is a timestamp in the 32-bit firmware clock,
not a packet age; use wrapping unsigned subtraction when calculating its age.

### Input diagnostics

| Input field | Meaning |
| --- | --- |
| `known` | Fresh controller input reading. Always true for direct ESP32 sampling; not a receiver-power or cable-presence test. Linux sets false after USB snapshot loss. |
| `rawHigh` | Electrical HIGH/LOW before application polarity. Both USB input paths apply a 20 ms glitch filter. Null when unknown. |
| `activeHigh` | Applied configuration: true selects HIGH as asserted, false selects LOW. Does not change hardware bias. |
| `asserted` | `rawHigh == activeHigh`, independent of enable and qualification timers. Null when unknown. |
| `locked` | Retained API name for qualified GPI after enable/acquire/release policy. It does not establish actual receiver/video lock. Null when unknown. |
| `qualifying`, `remainingMs` | Acquire/release transition and remaining delay; false/0 for unknown inputs. |

The shared dashboard labels the qualified state QUALIFIED and exposes a live table
under Setup → GPIO diagnostics. Browser disconnection makes displayed levels
unknown instead of presenting the last level as current. Applied configuration is
used even while the Setup form contains unsaved edits. No SNMP endpoint or inferred
receiver-health object is added by this diagnostic change.
