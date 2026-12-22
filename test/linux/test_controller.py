"""Host integration tests: real shared core, PTY serial, loopback UDP and HTTP."""
import base64
from contextlib import contextmanager
import copy
import http.client
import json
import os
from pathlib import Path
import pty
import socket
import struct
import sys
import tempfile
import threading
import unittest

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "linux"))
from controller import Controller, Server, ControlError
from native import Native
from serial_inputs import SerialInputs
import settings

def packet(flags, session, sequence=0, payload=b"", ack=0):
    return struct.pack("!6H", (flags << 11) | (12 + len(payload)), session, ack, 0, 0, sequence) + payload

def block(name, payload=b""):
    return struct.pack("!HH4s", 8 + len(payload), 0, name.encode()) + payload

def handshake(native, now=0, program=1):
    native.call("start", now, 0x1234)
    hello = packet(2, 0x1234, payload=b"\x02" + bytes(7))
    native.call("receive", hello, len(hello), now+1)
    initial = packet(1, 0x8001, 1, block("PrgI", bytes([0, 0, 0, program])) +
                     block("PrvI", bytes([0, 0, 0, 2])) + block("InCm"))
    native.call("receive", initial, len(initial), now+2)
    native.call("tick", now+2)

class NativeIntegration(unittest.TestCase):
    def setUp(self):
        self.packets, self.events = [], []
        self.core = Native(lambda data: self.packets.append(data) or True, self.events.append)
        self.config = settings.defaults()
        self.config["multiPolicy"] = "round_robin"  # original routing profile
        self.config["acquireMs"] = self.config["releaseMs"] = 0
        self.core.configure(self.config, 0)

    def tearDown(self):
        self.core.close()

    def test_startup_requires_both_links_and_manual_confirmation(self):
        self.assertFalse(self.core.call("mode", 1, 0))
        handshake(self.core)
        self.assertFalse(self.core.call("mode", 1, 3))
        self.core.call("inputs", 61, 1, 4) # receiver 2 active low
        self.assertFalse(self.core.status().automatic)
        self.assertTrue(self.core.call("mode", 1, 5))
        self.core.call("tick", 6)
        self.assertEqual(self.core.status().desired, 3)
        self.assertEqual(self.packets[-1][16:20], b"CPgI")
        self.assertEqual(self.packets[-1][-2:], b"\x00\x03")
        self.assertEqual(self.core.status().program, 1) # no optimistic tally

    def test_receiver_six_can_take_last_sdi_and_feedback_confirms(self):
        self.config["inputs"][5]["source"] = 10
        self.core.configure(settings.validate(self.config), 0)
        handshake(self.core)
        self.core.call("inputs", 31, 1, 4)  # D9 active low
        self.assertTrue(self.core.call("mode", 1, 5))
        self.core.call("tick", 6)
        self.assertEqual(self.packets[-1][16:24], b"CPgI" + bytes([0, 0, 0, 10]))
        self.assertEqual(self.core.status().program, 1)
        feedback = packet(1, 0x8001, 2, block("PrgI", bytes([0, 0, 0, 10])))
        self.core.call("receive", feedback, len(feedback), 7)
        self.core.call("tick", 8)
        self.assertEqual(self.core.status().program, 10)
        self.assertTrue(self.core.status().automatic)

    def test_station_wire_order_and_media_feedback(self):
        cfg = settings.defaults()
        self.assertEqual(cfg["multiPolicy"], "w6cx")
        cfg.update(acquireMs=0, releaseMs=0, fallbackSource=1)
        cfg["inputs"][5]["source"] = 10
        with self.assertRaisesRegex(ValueError, "multiview"):
            settings.validate(cfg)
        cfg["inputs"][5]["source"] = 7
        c = self.core
        c.configure(settings.validate(cfg), 0)
        handshake(c)
        rx = 1

        def report(t, *blocks, ack=0):
            nonlocal rx
            if ack:
                data = packet(16, 0x8001, ack=ack)
                c.call("receive", data, len(data), t)
            rx += 1
            data = packet(1, 0x8001, rx, b"".join(blocks))
            c.call("receive", data, len(data), t)
            c.call("tick", t)

        def commands():
            return [p[16:] for p in self.packets if len(p) > 20]

        def key(on, moving=False):
            return block("DskS", bytes([0, on, moving, moving, 0, 0, 0, 0]))

        def pgm(source):
            return block("PrgI", struct.pack("!HH", 0, source))

        c.call("inputs", 62, 1, 3)
        self.assertFalse(c.call("mode", 1, 3))
        report(4, block("_ver", bytes([0,2,0,29])), key(0),
               block("MPCE", bytes([1,2,0,0])), block("RCPS", bytes([1,0,0,0,0,0,0,0])))
        self.assertTrue(c.call("mode", 1, 5))
        c.call("tick", 6)
        report(10, key(1, True), ack=1)
        self.assertEqual(commands(), [b"DDsA" + bytes(4)])
        report(100, key(1))
        self.assertEqual(commands()[-1], b"CPgI" + bytes([0,0,0,2]))
        report(150, pgm(2), ack=2)
        for t in range(1000, 5100, 1000):
            report(t)
        report(5149)
        self.assertEqual(len(commands()), 2)
        report(5150)
        self.assertEqual(commands()[-1], b"DDsA" + bytes(4))
        report(5200, key(0), ack=3)
        c.call("inputs", 58, 1, 5300)
        report(5300)
        self.assertEqual(len(commands()), 3)  # RX3 joins. Keep RX1 on SDI 2.
        self.assertEqual(c.text(3), "first_lock")
        self.assertEqual(c.status().desired, 2)
        c.call("inputs", 59, 1, 5400)  # Only RX3 remains.
        report(5400)
        self.assertEqual(commands()[-1], b"CPgI" + bytes([0,0,0,4]))
        report(5500, pgm(4), ack=4)
        self.assertEqual(c.call("idle_remaining", 5500), 0)
        c.call("inputs", 58, 1, 5600)  # RX1 returns behind RX3.
        report(5600)
        self.assertEqual(c.status().desired, 4)
        self.assertEqual(len(commands()), 4)
        c.call("inputs", 63, 1, 6000)
        for t in range(6000, 16000, 1000):
            report(t)
        self.assertEqual(len(commands()), 4)
        report(16000)
        self.assertEqual(commands()[-1], b"CPgI" + bytes([0,0,0,1]))
        report(16050, pgm(1), ack=5)
        for t in range(17000, 76000, 1000):
            report(t)
        self.assertEqual(len(commands()), 5)
        report(76000)
        self.assertEqual(commands()[-1], b"SCPS" + bytes([5,1,0,0,1,0,0,0]))
        report(76010, block("RCPS", bytes([1,0,0,1,0,0,0,0])), ack=6)
        self.assertEqual(commands()[-1], b"SCPS" + bytes([1,1,1,0,0,0,0,0]))
        report(76020, ack=7)
        self.assertEqual(len(commands()), 7)
        report(76030, block("RCPS", bytes([1,1,0,0,0,0,0,0])))
        self.assertEqual(commands()[-1], b"CPgI" + struct.pack("!HH", 0, 3020))
        report(76040, pgm(3020), ack=8)
        self.assertEqual(c.call("idle_remaining", 76040), 179960)
        c.call("tick", 81040)  # session timeout: 5 seconds after the last packet
        self.assertFalse(c.status().automatic, "Feedback loss during ID requires rearm")

    def test_manual_pi_and_spare_inputs(self):
        handshake(self.core, program=2)
        self.assertTrue(self.core.call("action", 1, 10, 4))
        self.assertEqual(self.packets[-1][16:24], b"CPvI" + bytes([0, 0, 0, 10]))
        self.assertTrue(self.core.call("action", 0, 1, 5))
        self.assertEqual(self.packets[-1][16:24], b"CPgI" + bytes([0, 0, 0, 1]))
        self.assertFalse(self.core.call("action", 0, 11, 6))

    def test_stale_inputs_cancel_unacked_take_and_require_rearm(self):
        handshake(self.core)
        self.core.call("inputs", 61, 1, 4)
        self.core.call("mode", 1, 5)
        self.core.call("tick", 6)
        self.assertEqual(self.core.status().pending, 1)
        self.core.call("inputs", 0, 0, 7)
        before = len(self.packets)
        self.core.call("tick", 1000)
        self.assertEqual(len(self.packets), before, "No automatic retry or fallback after input loss")
        state = self.core.status()
        self.assertFalse(state.automatic)
        self.assertFalse(state.fresh)
        self.assertEqual(state.pending, 0)
        self.assertTrue(state.restart)
        handshake(self.core, 1010)
        self.core.call("inputs", 61, 1, 1020)
        self.assertFalse(self.core.status().automatic, "Recovery does not silently rearm")

    def test_external_takeover_and_config_pause(self):
        handshake(self.core, program=2)
        self.core.call("inputs", 62, 1, 4) # receiver 1 already on Program
        self.core.call("mode", 1, 5)
        self.core.call("tick", 6)
        external = packet(1, 0x8001, 2, block("PrgI", bytes([0, 0, 0, 4])))
        self.core.call("receive", external, len(external), 7)
        self.core.call("tick", 8)
        self.assertFalse(self.core.status().automatic)
        self.assertTrue(any("External" in e for e in self.events))
        self.core.call("mode", 1, 9)
        self.core.configure(self.config, 10)
        self.assertFalse(self.core.status().automatic)
        self.assertFalse(self.core.status().fresh)

class SerialIntegration(unittest.TestCase):
    def setUp(self):
        self.master, self.slave = pty.openpty()
        self.serial = SerialInputs(os.ttyname(self.slave))
        self.serial.poll(0)
        self.token = os.read(self.master, 128).split()[1]

    def tearDown(self):
        self.serial.close()
        os.close(self.master)
        os.close(self.slave)

    def test_partial_frame_invalid_mask_and_duplicate(self):
        os.write(self.master, b"S1 " + self.token + b" 64\nS1 deadbeef 1\n")
        self.serial.poll(.01)
        self.assertFalse(self.serial.fresh(.01))
        os.write(self.master, b"S1 " + self.token + b" 6")
        self.serial.poll(.02)
        self.assertFalse(self.serial.fresh(.02))
        os.write(self.master, b"1\n")
        self.serial.poll(.03)
        self.assertTrue(self.serial.fresh(.03))
        self.assertEqual(self.serial.mask, 61)
        os.write(self.master, b"S1 " + self.token + b" 0\n")
        self.serial.poll(.04)
        self.assertEqual(self.serial.last_snapshot, .03)
        self.assertEqual(self.serial.mask, 61)

    def test_timeout_and_reopen_discards_old_snapshots(self):
        os.write(self.master, b"S1 " + self.token + b" 62\n")
        self.serial.poll(.01)
        self.serial.poll(.1)
        old_token = os.read(self.master, 128).split()[1]
        os.write(self.master, b"S1 " + old_token + b" 62\n")
        self.serial.poll(1.1) # stall; queued reply must not hide it
        self.assertFalse(self.serial.fresh(1.1))
        self.assertIsNone(self.serial.fd)
        self.serial.poll(2.2)
        new_token = os.read(self.master, 128).split()[1]
        os.write(self.master, b"S1 " + old_token + b" 62\n")
        self.serial.poll(2.21)
        self.assertFalse(self.serial.fresh(2.21))
        os.write(self.master, b"S1 " + new_token + b" 62\n")
        self.serial.poll(2.22)
        self.assertTrue(self.serial.fresh(2.22))

    def test_overlong_and_late_frames_do_not_refresh(self):
        os.write(self.master, b"x"*100 + b"S1 " + self.token + b" 1\n")
        self.serial.poll(.1)
        self.assertFalse(self.serial.fresh(.1))
        os.write(self.master, b"S1 " + self.token + b" 1\n")
        self.serial.poll(.3)
        self.assertFalse(self.serial.fresh(.3))

class HostIntegration(unittest.TestCase):
    def setUp(self):
        self.directory = tempfile.TemporaryDirectory()
        self.path = Path(self.directory.name) / "config.json"
        self.config = settings.defaults()
        self.config["multiPolicy"] = "round_robin"
        self.config["adminPassword"] = "test-password-only"
        self.config["acquireMs"] = 0
        settings.save(self.path, self.config)
        self.now = 0.0
        self.controller = Controller(self.config, self.path, clock=lambda: self.now)

    def tearDown(self):
        self.controller.close()
        self.directory.cleanup()

    def test_http_auth_csrf_validation_persistence_and_unknown_status(self):
        server = Server(("127.0.0.1", 0), self.controller)
        thread = threading.Thread(target=server.serve_forever, daemon=True)
        thread.start()
        auth = "Basic " + base64.b64encode(b"admin:test-password-only").decode()
        def request(method, path, body=None, token=None, authenticated=True):
            conn = http.client.HTTPConnection("127.0.0.1", server.server_port, timeout=2)
            headers = {"Content-Type": "application/json"}
            if authenticated:
                headers["Authorization"] = auth
            if token is not None:
                headers["X-CSRF-Token"] = token
            conn.request(method, path, body=None if body is None else json.dumps(body), headers=headers)
            response = conn.getresponse()
            code, result = response.status, json.loads(response.read())
            conn.close()
            return code, result
        try:
            self.assertEqual(request("GET", "/api/status", authenticated=False)[0], 401)
            code, result = request("GET", "/api/status")
            self.assertEqual(code, 200)
            self.assertNotIn("adminPassword", result["config"])
            self.assertFalse(result["inputs"][0]["known"])
            self.assertIsNone(result["inputs"][0]["locked"])
            self.assertIsNone(result["inputs"][0]["asserted"])
            token = result["csrfToken"]
            self.assertEqual(request("POST", "/api/mode", {"mode": "auto"})[0], 403)
            self.assertEqual(request("POST", "/api/mode", {"mode": "auto"}, token)[0], 409)
            self.assertEqual(request("POST", "/api/action", {"action": "preview", "source": 10}, token)[0], 409)
            self.assertEqual(request("POST", "/api/action", {"action": "preview", "source": 11}, token)[0], 400)
            invalid = settings.public(self.config)
            invalid["acquireMs"] = True
            self.assertEqual(request("POST", "/api/config", invalid, token)[0], 400)
            valid = settings.public(self.config)
            valid.update(multiPolicy="conflict", fallbackSource=1, conflictSource=9)
            valid["inputs"][0]["source"] = 10
            self.assertEqual(request("POST", "/api/config", valid, token)[0], 200)
            saved = settings.validate(json.loads(self.path.read_text()))
            self.assertEqual(saved["multiPolicy"], "conflict")
            self.assertEqual(saved["inputs"][0]["source"], 10)
            self.assertEqual((saved["fallbackSource"], saved["conflictSource"]), (1, 9))
            self.assertEqual(self.path.stat().st_mode & 0o777, 0o600)
            valid["adminPassword"] = "replacement-test-password"
            self.assertTrue(request("POST", "/api/config", valid, token)[1]["reauthRequired"])
            self.assertEqual(request("GET", "/api/status")[0], 401)
        finally:
            server.shutdown()
            server.server_close()
            thread.join()

    @contextmanager
    def connected_bench(self, transport="arduino"):
        master, slave = pty.openpty()
        peer = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        peer.bind(("127.0.0.1", 9910))
        peer.settimeout(1)
        c = self.controller
        c.inputs.path = os.ttyname(slave)
        c.config["atemIp"] = "127.0.0.1" # test peer, never accepted by user configuration
        try:
            c.tick()
            query = os.read(master, 128).split()[1]
            hello, address = peer.recvfrom(2048)
            nonce = struct.unpack_from("!H", hello, 2)[0]
            peer.sendto(packet(2, nonce, payload=b"\x02"+bytes(7)), address)
            peer.sendto(packet(1, 0x8001, 1, block("PrgI", bytes([0,0,0,1])) +
                               block("PrvI", bytes([0,0,0,2])) + block("InCm")), address)
            os.write(master, b"S1 " + query + b" 61\n")
            self.now = .02
            c.tick()
            self.assertTrue(c.status()["atem"]["connected"])
            self.assertTrue(c.status()[transport]["fresh"])
            inputs = c.status()["inputs"]
            self.assertTrue(inputs[0]["rawHigh"])
            self.assertFalse(inputs[0]["asserted"], "Default active-low input is not asserted at HIGH")
            self.assertFalse(inputs[1]["rawHigh"])
            self.assertTrue(inputs[1]["asserted"])
            self.assertTrue(inputs[1]["locked"])
            yield peer, address
        finally:
            peer.close()
            os.close(master)
            os.close(slave)

    def test_s3_usb_labels_and_loss_of_snapshots(self):
        self.controller.close()
        self.controller = c = Controller(self.config, self.path, clock=lambda: self.now, esp32_s3_usb=True)
        with self.connected_bench("esp32s3"):
            state = c.status()
            self.assertNotIn("arduino", state)
            self.assertNotIn("ptt", state)
            with self.assertRaises(ControlError) as error:
                c.mutate("/api/ptt", {"action": "arm"})
            self.assertEqual(error.exception.status, 404)
            self.assertEqual([i["gpio"] for i in state["inputs"]], [f"IN{n}" for n in range(1, 7)])
            c.mutate("/api/mode", {"mode": "auto"})
            self.now = .03
            c.tick()
            self.assertEqual(c.native.status().desired, 3)  # IN2 -> SDI 3
            self.now = 1.2
            c.tick()
            self.assertEqual(c.status()["mode"], "manual")
            self.assertFalse(c.status()["esp32s3"]["fresh"])
            self.assertTrue(all(not i["known"] for i in c.status()["inputs"]))

    def test_monitor_tracks_external_panel_without_competing_for_program(self):
        self.controller.close()
        self.controller = c = Controller(self.config, self.path, clock=lambda: self.now, monitor_only=True)
        # Saving local settings cannot release the startup interlock.
        config = settings.public(self.config)
        config.update(respectExternalControl=False, monitorOnly=False)
        c.mutate("/api/config", config)
        with self.connected_bench() as (peer, address):
            self.assertTrue(c.status()["capabilities"]["monitorOnly"])
            self.assertEqual(c.status()["atem"]["program"], 1)
            for path, body in (("/api/mode", {"mode": "auto"}),
                               ("/api/action", {"action": "program", "source": 3}),
                               ("/api/action", {"action": "preview", "source": 1}),
                               ("/api/action", {"action": "mix", "source": 3}),
                               ("/api/action", {"action": "production", "control": "aux", "target": 1, "value": 2}),
                               ("/api/action", {"action": "dsk2_auto"})):
                with self.assertRaises(ControlError) as error:
                    c.mutate(path, body)
                self.assertEqual(error.exception.status, 409)
                self.assertIn("Monitor only", error.exception.message)
            # A different panel changes the switcher while Receiver 2 is locked.
            update = (block("PrgI", bytes([0, 0, 0, 7])) + block("PrvI", bytes([0, 0, 0, 1])) +
                      block("DskS", bytes([0, 0, 0, 0, 0])) + block("DskS", bytes([1, 1, 0, 0, 0])))
            peer.sendto(packet(1, 0x8001, 2, update), address)
            self.now = .04
            c.tick()
            state = c.status()
            self.assertEqual(state["mode"], "manual")
            atem = state["atem"]
            self.assertEqual((atem["program"], atem["preview"]), (7, 1))
            self.assertEqual([key["onAir"] for key in atem["dsk"]], [False, True])
            self.assertEqual(atem["pendingCommands"], 0)
            peer.setblocking(False)
            acks = []
            while True:
                try:
                    data = peer.recv(2048)
                except BlockingIOError:
                    break
                self.assertEqual((len(data), data[0] >> 3), (12, 0x10), "Expected only session ACKs")
                acks.append(struct.unpack_from("!H", data, 4)[0])
            self.assertIn(2, acks, "Still acknowledges the other panel's changes")

    def test_production_tracks_feedback_and_pauses_only_after_send(self):
        c = self.controller
        route = {"action": "production", "control": "aux", "target": 2, "value": 10010}
        with self.connected_bench() as (peer, address):
            body = block("AuxS", bytes([1, 0, 0, 3])) + block("DskP", bytes(10) + struct.pack("!h", -2500) + bytes(8))
            peer.sendto(packet(1, 0x8001, 2, body), address)
            self.now = .03
            c.tick()
            state = c.status()["atem"]["production"]
            self.assertEqual(state["aux"], [None, 3, None])
            self.assertEqual(state["dskTop"], [-2500, None])
            c.mutate("/api/mode", {"mode": "auto"})
            for bad in ({"value": True}, {"target": 4}, {"control": "CAuS"},
                        {"control": "aux\x00junk"}, {"value": 11}):
                with self.assertRaises(ValueError):
                    c.mutate("/api/action", {**route, **bad})
            with self.assertRaises(ControlError):
                c.mutate("/api/action", {**route, "target": 1})
            self.assertEqual(c.status()["mode"], "auto")
            self.assertTrue(c.mutate("/api/action", route)["ok"])
            self.assertEqual(c.status()["mode"], "manual")
            self.assertEqual(c.status()["atem"]["pendingCommands"], 1)
            with self.assertRaises(ControlError):
                c.mutate("/api/action", route)
            outgoing = peer.recv(2048)
            while len(outgoing) == 12:
                outgoing = peer.recv(2048)
            self.assertEqual(outgoing, packet(1, 0x8001, 1, block("CAuS", bytes([1, 1, 39, 26]))))
            peer.sendto(packet(16, 0x8001, ack=1), address)
            self.now = .04
            c.tick()
            self.assertEqual(c.status()["atem"]["production"]["aux"][1], 3, "ACK is not routing feedback")
            peer.sendto(packet(1, 0x8001, 3, block("AuxS", bytes([1, 0, 39, 26]))), address)
            self.now = .05
            c.tick()
            self.assertEqual(c.status()["atem"]["production"]["aux"][1], 10010)

    def test_real_serial_and_udp_flow_with_host_stall(self):
        c = self.controller
        with self.connected_bench() as (peer, _):
            c.mutate("/api/mode", {"mode": "auto"})
            self.now = .03
            c.tick()
            self.assertEqual(c.native.status().pending, 1)
            commands = []
            peer.setblocking(False)
            while True:
                try:
                    data, _ = peer.recvfrom(2048)
                    if data[16:20] == b"CPgI":
                        commands.append(data)
                except BlockingIOError:
                    break
            self.assertEqual(len(commands), 1)
            self.assertEqual(commands[0][-2:], b"\x00\x03")
            self.now = 1.2
            c.tick()
            self.assertEqual(c.status()["mode"], "manual")
            self.assertFalse(c.status()["arduino"]["fresh"])
            self.assertIsNone(c.status()["inputs"][1]["asserted"], "Stale data cannot look inactive or active")
            self.assertEqual(c.native.status().pending, 0)
            while True:
                try:
                    data, _ = peer.recvfrom(2048)
                    self.assertNotEqual(data[16:20], b"CPgI", "No stale Program retries after host stall")
                except BlockingIOError:
                    break

    def test_validation_retains_serial_identity_and_rejects_bad_config(self):
        valid = settings.public(self.config)
        valid["serialDevice"] = "/dev/other-device"
        self.assertEqual(settings.validate(valid, self.config)["serialDevice"], self.config["serialDevice"])
        for key, value in [("switchIntervalSec", 0), ("atemIp", "127.0.0.1"), ("acquireMs", 1.5), ("wifiSsid", "network")]:
            invalid = copy.deepcopy(valid)
            invalid[key] = value
            with self.assertRaises(ValueError):
                settings.validate(invalid, self.config)
        valid["inputs"][0]["source"] = 10
        for key, value in [("source", 0), ("source", 1), ("source", 10), ("source", 11), ("priority", 7)]:
            invalid = copy.deepcopy(valid)
            invalid["inputs"][1][key] = value
            with self.assertRaises(ValueError):
                settings.validate(invalid, self.config)

    def test_pi_is_reserved_and_legacy_settings_shift_once(self):
        self.assertEqual([i["source"] for i in self.config["inputs"]], [2, 3, 4, 5, 6, 7])
        old = copy.deepcopy(self.config)
        old.update(version=1, fallbackSource=0, conflictSource=6)
        for item, source in zip(old["inputs"], [6, 2, 3, 4, 5, 1]):
            item["source"] = source
        migrated = settings.validate(old)
        self.assertEqual([i["source"] for i in migrated["inputs"]], [7, 3, 4, 5, 6, 2])
        self.assertEqual((migrated["fallbackSource"], migrated["conflictSource"]), (0, 7))
        self.assertEqual(migrated["adminPassword"], self.config["adminPassword"])
        self.assertEqual(settings.validate(migrated), migrated)
        old["fallbackSource"] = 1
        self.assertEqual(settings.validate(old)["fallbackSource"], 2)

if __name__ == "__main__":
    unittest.main()
