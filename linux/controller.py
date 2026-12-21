#!/usr/bin/env python3
"""LattePanda host: USB CDC inputs, shared ATEM core, local operator dashboard."""
import argparse
import base64
from collections import deque
import fcntl
import hmac
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
import logging
import os
from pathlib import Path
import secrets
import signal
import socket
import threading
import time

from native import Native, REMOTE_TAKE
from ft232h import FtInputs
from ptt import Watchdog
import gvg100
from serial_inputs import SerialInputs
import settings

ROOT = Path(__file__).resolve().parents[1]

class ControlError(Exception):
    def __init__(self, status, message):
        self.status, self.message = status, message

class Controller:
    def __init__(self, config, config_path, clock=time.monotonic, atem_serial=None,
                 dsk2_ethernet=False, monitor_only=False, ft232h=None, channels=4,
                 ptt_watchdog=False, esp32_s3_usb=False):
        self.monitor_only = monitor_only
        self.clock = clock
        self.started = clock()
        self.lock = threading.RLock()
        self.config, self.config_path = config, config_path
        self.events = deque(maxlen=64)
        self.csrf = secrets.token_hex(24)
        self.sock = None
        self.udp_retry = 0.0
        if esp32_s3_usb and (ft232h is not None or ptt_watchdog):
            raise ValueError("Use ESP32-S3 USB alone, without FT232H or PTT watchdog")
        if ptt_watchdog and not ft232h:
            raise ValueError("PTT requires an FT232H request and an independent Arduino permit")
        enable_ptt = ptt_watchdog and not monitor_only
        self.ft = FtInputs(ft232h, channels, enable_ptt, clock) if ft232h is not None else None
        self.inputs = self.ft or SerialInputs(config["serialDevice"], esp32_s3_usb)
        self.count = self.ft.channels if self.ft else len(self.inputs.labels)
        self.ptt = Watchdog(config["serialDevice"], self.inputs, clock, self.log) if enable_ptt else None
        self.remote = gvg100.GVG100(atem_serial, config["serialDevice"]) if atem_serial else None
        self.use_udp = not self.remote or dsk2_ethernet
        self.native = Native(self.send, self.log)
        if self.remote:
            self.remote_take = REMOTE_TAKE(self._remote_take)
            self._sync_remote()
        self.configure_inputs()
        self.last_program = None
        self.last_locks = None
        self.log("Monitor only: switcher commands and automatic routing disabled" if monitor_only
                 else "Controller ready; automatic routing starts paused")

    def configure_inputs(self):
        # A missing contact must never be qualified by an active-low rule.
        rules = [dict(r, enabled=r["enabled"] and i < self.count)
                 for i, r in enumerate(self.config["inputs"])]
        self.native.configure(dict(self.config, inputs=rules), self.now_ms())

    def ptt_program(self, state):
        if state.automatic or not state.fresh or self.monitor_only:
            return None
        atem = self.switcher_status(state)
        if not atem["connected"] or atem["pendingCommands"] or atem["inTransition"]:
            return None
        return atem["program"]

    def _remote_take(self, source):
        try:
            self.remote.action("program", source, self.clock())
            return True
        except (ValueError, OSError) as exc:
            self.log(f"ATEM REMOTE: {exc}")
            return False

    def _sync_remote(self):
        r = self.remote
        self.native.call("remote", self.remote_take, r.connected(self.clock()), r.program or 0,
                         r.generation, bool(r.transition), self.now_ms())

    def now_ms(self):
        return int((self.clock() - self.started) * 1000) & 0xffffffff

    def log(self, message):
        self.events.appendleft({"uptimeMs": int((self.clock() - self.started) * 1000), "message": message})
        logging.info("%s", message)

    def send(self, packet):
        try:
            return self.sock is not None and self.sock.send(packet) == len(packet)
        except OSError:
            return False

    def close_udp(self):
        if self.sock is not None:
            self.sock.close()
        self.sock = None

    def connect_udp(self, now):
        self.close_udp()
        self.native.call("disconnect")
        self.udp_retry = now + 1.5
        if not self.use_udp or not self.config["atemIp"]:
            return
        try:
            self.sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
            self.sock.setblocking(False)
            self.sock.bind(("0.0.0.0", 0))
            # A connected UDP socket filters foreign addresses and source ports.
            self.sock.connect((self.config["atemIp"], 9910))
            self.native.call("start", self.now_ms(), secrets.randbelow(32767) + 1)
        except OSError as exc:
            self.close_udp()
            self.log(f"ATEM socket unavailable; retrying: {exc}")

    def check_stale(self):
        if not self.inputs.fresh(self.clock()):
            self.native.call("inputs", 0, 0, self.now_ms())

    def tick(self):
        with self.lock:
            now = self.clock()
            # Invalidate before reading buffers: a scheduler stall cannot revive
            # old locks or let an old automatic command retransmit first.
            self.check_stale()
            self.inputs.poll(now)
            now = self.clock()
            self.native.call("inputs", self.inputs.mask, self.inputs.fresh(now), self.now_ms())
            if self.use_udp and ((self.sock is None and now >= self.udp_retry) or
                    (self.sock is not None and self.native.call("restart_due", self.now_ms()))):
                self.connect_udp(now)
            if self.sock is not None:
                for _ in range(16):
                    try:
                        packet = self.sock.recv(2048)
                    except BlockingIOError:
                        break
                    except OSError:
                        self.close_udp()
                        self.native.call("disconnect")
                        self.udp_retry = now + 1.5
                        break
                    self.native.call("receive", packet, len(packet), self.now_ms())
            if self.remote:
                self.remote.poll(self.clock())
                self._sync_remote()
                self.check_stale()
            self.native.call("tick", self.now_ms())
            state = self.native.status()
            if self.ptt:
                self.ptt.poll(self.ptt_program(state))
            program = state.program if state.connected and state.programValid else None
            if self.remote:
                program = self.remote.program if self.remote.connected(self.clock()) else None
            if program != self.last_program:
                self.log(f"ATEM confirms Program {program}" if program is not None else "ATEM feedback unavailable")
                self.last_program = program
            locks = tuple(state.locked) if state.fresh else None
            if locks != self.last_locks:
                if locks is not None:
                    for i, locked in enumerate(locks):
                        if self.last_locks is None or self.last_locks[i] != locked:
                            self.log(f"{self.config['inputs'][i]['label']}: {'GPI qualified' if locked else 'GPI not qualified'}")
                self.last_locks = locks

    def switcher_status(self, s):
        keys = [{"onAir": bool(s.dskOnAir[i]), "inTransition": bool(s.dskMoving[i])}
                if s.connected and s.dskValid[i] else None for i in range(2)]
        if self.remote:
            r = self.remote
            live = r.connected(self.clock())
            return {"transport": "RS-422", "configured": True, "connected": live,
                    "status": "GVG100" if live else "Waiting for serial feedback",
                    "error": r.error, "program": r.program if live else None,
                    "preview": r.preview if live else None, "fadeToBlack": None,
                    "inTransition": bool(live and r.transition),
                    "dsk": [{"onAir": r.dsk, "inTransition": r.dsk_moving} if live else None,
                            keys[1] if self.use_udp else None],
                    "dsk2Ethernet": self.use_udp and bool(s.connected), "maxSource": gvg100.MAX_SOURCE,
                    "product": "ATEM REMOTE · GVG100", "version": None,
                    "commandsSent": r.sent, "errors": r.errors, "pendingCommands": 0, "retransmissions": 0}
        return {"configured": bool(self.config["atemIp"]), "connected": bool(s.connected),
                "production": self.native.production() if s.connected else None,
                "status": self.native.text(0), "error": self.native.text(1), "transport": "Ethernet",
                "program": s.program if s.connected and s.programValid else None,
                "preview": s.preview if s.connected and s.previewValid else None,
                "fadeToBlack": bool(s.ftb) if s.connected and s.ftbValid else None,
                "inTransition": bool(s.connected and s.transitioning), "dsk": keys,
                "product": self.native.text(2), "version": s.version, "lastRxMs": s.lastRx,
                "commandsSent": s.sent, "errors": s.errors, "pendingCommands": s.pending, "retransmissions": s.retries}

    def input_status(self, s, i, rule):
        known = bool(s.fresh) and i < self.count
        pin = f"C{i+1}" if self.ft else self.inputs.labels[i]
        return {**rule, "index": i, "gpio": pin if i < self.count else "N/A",
                "known": known, "rawHigh": bool(s.raw[i]) if known else None,
                "asserted": (bool(s.raw[i]) == rule["activeHigh"]) if known else None,
                "locked": bool(s.locked[i]) if known else None,
                "qualifying": bool(s.qualifying[i]) if known else False,
                "remainingMs": s.inputRemaining[i] if known else 0}

    def status(self):
        self.check_stale()
        s = self.native.status()
        fresh = bool(s.fresh)
        ip = self.sock.getsockname()[0] if self.sock is not None else ""
        return {
            "csrfToken": self.csrf, "uptimeMs": int((self.clock()-self.started)*1000),
            "mode": "auto" if s.automatic else "manual", "board": "LattePanda 3 Delta / Linux",
            "capabilities": {"osNetworking": True, "restart": False, "monitorOnly": self.monitor_only},
            "network": {"link": self.sock is not None, "ip": ip, "interface": "Linux networking"},
            ("ft232h" if self.ft else self.inputs.kind): {"fresh": fresh, "channels": self.count, "device": self.inputs.path,
                        "error": self.inputs.error,
                        "ageMs": None if self.inputs.last_snapshot is None else int((self.clock()-self.inputs.last_snapshot)*1000)},
            "atem": self.switcher_status(s),
            "ptt": self.ptt.status(self.ptt_program(s)) if self.ptt else None,
            "automatic": {"desiredSource": None if s.desired == 65535 else s.desired,
                          "reason": self.native.text(3) if fresh else "Input status unknown; automatic routing is paused.",
                          "eligibleCount": s.eligible if fresh else 0, "remainingMs": s.remaining},
            "inputs": [self.input_status(s, i, rule) for i, rule in enumerate(self.config["inputs"])],
            "events": list(self.events), "config": settings.public(self.config)}

    def mutate(self, path, body):
        # A startup-only interlock: Setup can change local settings, but neither
        # the dashboard nor an API client can arm or switch on either transport.
        if self.monitor_only and path in ("/api/mode", "/api/action"):
            raise ControlError(409, "Monitor only: restart without monitor mode to control the ATEM")
        now = self.now_ms()
        self.check_stale()
        if path == "/api/ptt":
            if not self.ptt:
                raise ControlError(409, "PTT watchdog is not enabled for this session")
            try:
                return self.ptt.command(body.get("action"), self.ptt_program(self.native.status()), body.get("ticket"))
            except ValueError as exc:
                raise ControlError(409, str(exc)) from exc
        if self.ptt and self.ptt.op != "O" and path in ("/api/mode", "/api/config", "/api/action"):
            self.ptt.stop("Control or configuration change")
        if path == "/api/mode":
            if body.get("mode") not in ("manual", "auto"):
                raise ValueError("Mode must be auto or manual")
            if body["mode"] == "auto" and any(r["enabled"] for r in self.config["inputs"][self.count:]):
                raise ControlError(409, "Disable receivers 5 and 6 in Setup for four-contact FT232H operation")
            if self.remote and body["mode"] == "auto":
                self._sync_remote()
                sources = [r["source"] for r in self.config["inputs"] if r["enabled"]]
                sources.append(self.config["fallbackSource"])
                if self.config["multiPolicy"] == "conflict":
                    sources.append(self.config["conflictSource"])
                if max(sources) > gvg100.MAX_SOURCE:
                    raise ValueError("Use only inputs 1–8 or Black for RS-422 automatic routing")
            if not self.native.call("mode", body["mode"] == "auto", now):
                raise ControlError(409, "Fresh receiver inputs and synchronized ATEM feedback with no pending commands are required")
            self.log(f"Operator selected {body['mode']} mode")
            return {"ok": True, "message": "Automatic routing " + ("resumed" if body["mode"] == "auto" else "paused")}
        if path == "/api/action":
            actions = ["program", "preview", "cut", "auto", "ftb", "mix",
                       "dsk1_on", "dsk1_off", "dsk1_auto", "dsk2_on", "dsk2_off", "dsk2_auto"]
            action = body.get("action")
            if action == "production":
                if self.remote:
                    raise ControlError(409, "Production controls require primary ATEM Ethernet control")
                name = settings.text(body.get("control"), 1, 32, "control")
                target = settings.integer(body.get("target"), 1, 65535, "target")
                value = settings.integer(body.get("value"), -1000000, 1000000, "value")
                result = self.native.call("adjust", name.encode(), target, value, now)
                if result == 0:
                    raise ValueError("Invalid production control, target or value")
                if result != 2:
                    raise ControlError(409, "Not sent: check ATEM feedback, pending commands and slot availability")
                self.log(f"Production: {name} {target} = {value}; automation paused")
                return {"ok": True, "message": "Sent. Check switcher feedback before continuing."}
            if action not in actions:
                raise ValueError("Unknown ATEM action")
            source = 0
            if action in ("program", "preview", "mix"):
                maximum = gvg100.MAX_SOURCE if self.remote else settings.ATEM_INPUT_COUNT
                source = settings.integer(body.get("source"), 0, maximum, "source")
            if self.remote and action in gvg100.ACTIONS:
                if action != "preview":
                    self.native.call("mode", 0, now)
                try:
                    self.remote.action(action, source, self.clock())
                except (ValueError, OSError) as exc:
                    raise ControlError(409, str(exc)) from exc
            elif self.remote and not (action.startswith("dsk2_") and self.use_udp):
                raise ValueError("No verified RS-422 command for that function; no Ethernet substitution")
            elif not self.native.call("action", actions.index(action), source, now):
                raise ControlError(409, "Command not queued. Wait for synchronized ATEM feedback and retry")
            self.log(f"Manual ATEM action: {action} {source}")
            return {"ok": True, "message": "Command accepted; watch ATEM feedback for confirmation"}
        if path == "/api/config":
            updated = settings.validate(body, self.config)
            settings.save(self.config_path, updated)
            address_changed = updated["atemIp"] != self.config["atemIp"]
            password_changed = updated["adminPassword"] != self.config["adminPassword"]
            self.config = updated
            self.configure_inputs()
            if address_changed:
                self.connect_udp(self.clock())
            if password_changed:
                self.csrf = secrets.token_hex(24)
            self.log("Settings saved; monitor only remains active" if self.monitor_only
                     else "Settings saved; verify input qualification before resuming Auto")
            return {"ok": True, "rebootRequired": False, "reauthRequired": password_changed,
                    "message": "Settings saved and applied. Automatic routing is paused."}
        raise ControlError(404, "Not found")

    def close(self):
        with self.lock:
            if self.ptt:
                self.ptt.stop("Controller shutdown")
            self.native.call("mode", 0, self.now_ms())
            self.close_udp()
            if self.remote:
                self.remote.close()
            self.inputs.close()
            self.native.close()

class Server(ThreadingHTTPServer):
    # Join bounded, timeout-limited handlers before destroying the native core.
    daemon_threads = False
    allow_reuse_address = True

    def __init__(self, address, controller):
        self.controller = controller
        self.slots = threading.BoundedSemaphore(16)
        super().__init__(address, Handler)

    def process_request(self, request, address):
        if not self.slots.acquire(blocking=False):
            self.shutdown_request(request)
            return
        try:
            super().process_request(request, address)
        except BaseException:
            self.slots.release()
            raise

    def process_request_thread(self, request, address):
        try:
            super().process_request_thread(request, address)
        finally:
            self.slots.release()

class Handler(BaseHTTPRequestHandler):
    server_version = "DATV"

    def setup(self):
        super().setup()
        self.connection.settimeout(2)

    def log_message(self, *_):
        pass

    def reply(self, code, body, mime="application/json"):
        if isinstance(body, dict):
            body = json.dumps(body).encode("utf-8")
        self.send_response(code)
        self.send_header("Content-Type", mime)
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Cache-Control", "no-store")
        self.send_header("X-Content-Type-Options", "nosniff")
        self.send_header("X-Frame-Options", "DENY")
        self.send_header("Content-Security-Policy", "default-src 'self'; object-src 'none'; base-uri 'none'; frame-ancestors 'none'")
        if code == 401:
            self.send_header("WWW-Authenticate", 'Basic realm="DATV ATEM controller", charset="UTF-8"')
        self.end_headers()
        self.wfile.write(body)

    def authenticate(self):
        header = self.headers.get("Authorization", "")
        supplied = b""
        if header.startswith("Basic "):
            try:
                supplied = base64.b64decode(header[6:], validate=True)
            except ValueError:
                pass
        expected = ("admin:" + self.server.controller.config["adminPassword"]).encode("utf-8")
        return hmac.compare_digest(supplied, expected)

    def do_GET(self):
        c = self.server.controller
        with c.lock:
            authenticated = self.authenticate()
            if authenticated and self.path == "/api/status":
                response = c.status()
            else:
                response = None
        if not authenticated:
            self.reply(401, {"ok": False, "error": "Sign-in required"})
            return
        if response is not None:
            self.reply(200, response)
        elif self.path in ("/", "/app.js", "/production.js", "/app.css"):
            asset = {"/": ("index.html", "text/html; charset=utf-8"),
                     "/production.js": ("production.js", "application/javascript"),
                     "/app.js": ("app.js", "application/javascript"),
                     "/app.css": ("app.css", "text/css; charset=utf-8")}[self.path]
            self.reply(200, (ROOT / "web" / asset[0]).read_bytes(), asset[1])
        else:
            self.reply(404, {"ok": False, "error": "Not found"})

    def do_POST(self):
        c = self.server.controller
        try:
            # Read sockets outside the control lock so a slow browser cannot
            # delay input monitoring or the ATEM session.
            with c.lock:
                authenticated = self.authenticate()
            if not authenticated:
                raise ControlError(401, "Sign-in required")
            if self.headers.get("Transfer-Encoding") or len(self.headers.get_all("Content-Length", [])) != 1:
                raise ControlError(400, "Exactly one Content-Length is required")
            length = int(self.headers.get("Content-Length", "0"))
            if not 0 < length <= 8192:
                raise ControlError(413, "JSON body missing or too large")
            if self.headers.get_content_type() != "application/json":
                raise ControlError(415, "Use application/json")
            body = json.loads(self.rfile.read(length))
            if not isinstance(body, dict):
                raise ValueError("Expected a JSON object")
            with c.lock:
                if not self.authenticate():
                    raise ControlError(401, "Sign-in required")
                if not hmac.compare_digest(self.headers.get("X-CSRF-Token", "").encode("utf-8"), c.csrf.encode("ascii")):
                    raise ControlError(403, "Missing or stale control token; reload the page")
                response = c.mutate(self.path, body)
            self.reply(200, response)
        except ControlError as exc:
            self.reply(exc.status, {"ok": False, "error": exc.message})
        except (ValueError, UnicodeError) as exc:
            self.reply(400, {"ok": False, "error": str(exc)})
        except OSError:
            self.reply(500, {"ok": False, "error": "Request or settings write failed"})

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--config", type=Path, default=Path("config.local.json"))
    parser.add_argument("--bind", default=os.environ.get("DATV_BIND", "127.0.0.1"))
    parser.add_argument("--port", type=int, default=int(os.environ.get("DATV_PORT", "8080")))
    monitor = os.environ.get("DATV_MONITOR_ONLY", "0")
    if monitor not in ("0", "1"):
        parser.error("DATV_MONITOR_ONLY must be 0 or 1")
    parser.add_argument("--monitor-only", action="store_true", default=monitor == "1",
                        help="Track ATEM feedback and GPIO while blocking switcher commands and automatic routing")
    s3_usb = os.environ.get("DATV_ESP32_S3_USB", "0")
    if s3_usb not in ("0", "1"):
        parser.error("DATV_ESP32_S3_USB must be 0 or 1")
    parser.add_argument("--esp32-s3-usb", action="store_true", default=s3_usb == "1",
                        help="Use ESP32-S3 IN1-IN6 snapshots from serialDevice instead of the Arduino")
    parser.add_argument("--ft232h", metavar="SERIAL", default=os.environ.get("DATV_FT232H"),
                        help="Read Trevor's FT232H by unique USB serial number instead of Arduino inputs")
    parser.add_argument("--ft232h-channels", choices=[4, 6], type=int,
                        default=os.environ.get("DATV_FT232H_CHANNELS", "4"),
                        help="Use 6 only with independently wired C5/C6")
    parser.add_argument("--ptt-watchdog", action="store_true",
                        default=os.environ.get("DATV_PTT_WATCHDOG") == "1",
                        help="Opt into timed PTT tests using FT232H C0 and the separate Arduino watchdog")
    parser.add_argument("--atem-serial", default=os.environ.get("DATV_ATEM_SERIAL"),
                        help="USB RS-422 device connected to the ATEM REMOTE port (GVG100)")
    parser.add_argument("--dsk2-ethernet", action="store_true", default=os.environ.get("DATV_DSK2_ETHERNET") == "1",
                        help="In RS-422 mode only, permit DSK 2 over the configured ATEM IP")
    parser.add_argument("--init", action="store_true", help="Create a new configuration; never overwrite one")
    args = parser.parse_args()
    logging.basicConfig(level=logging.INFO, format="%(asctime)s %(message)s")
    if args.init:
        config = settings.defaults()
        # Exclusive create, including in the presence of another initializer.
        fd = os.open(args.config, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
        with os.fdopen(fd, "w") as stream:
            json.dump(config, stream, indent=2)
            stream.write("\n")
        print(f"Created {args.config}. Set serialDevice before starting.\nUsername: admin\nPassword: {config['adminPassword']}")
        return
    config = settings.validate(json.loads(args.config.read_text()))
    # Prevent two processes using the same configuration from competing on air.
    with open(str(args.config) + ".lock", "a") as instance_lock:
        fcntl.flock(instance_lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        try:
            controller = Controller(config, args.config, atem_serial=args.atem_serial,
                                    dsk2_ethernet=args.dsk2_ethernet, monitor_only=args.monitor_only,
                                    ft232h=args.ft232h, channels=args.ft232h_channels,
                                    ptt_watchdog=args.ptt_watchdog, esp32_s3_usb=args.esp32_s3_usb)
        except ImportError as exc:
            parser.error(f"Install linux/requirements-ft232h.txt for FT232H input: {exc}")
        except ValueError as exc:
            parser.error(str(exc))
        server = None
        stopped = threading.Event()
        try:
            server = Server((args.bind, args.port), controller)
            for sig in (signal.SIGINT, signal.SIGTERM):
                signal.signal(sig, lambda *_: stopped.set())
            thread = threading.Thread(target=server.serve_forever, daemon=True)
            thread.start()
            logging.info("Dashboard at http://%s:%s/ (automatic routing paused)", args.bind, args.port)
            while not stopped.is_set():
                controller.tick()
                stopped.wait(0.01)
        finally:
            if server is not None:
                server.shutdown()
                server.server_close()
            controller.close()

if __name__ == "__main__":
    main()
