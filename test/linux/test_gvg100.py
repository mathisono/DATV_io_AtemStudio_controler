"""Actual Linux PTY and controller against a scripted GVG100 peer."""
import os
from pathlib import Path
import pty
import select
import socket
import sys
import tempfile
import threading
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "linux"))
from controller import Controller, ControlError
from gvg100 import GVG100
from test_controller import handshake, packet, block
import settings


class RemoteTests(unittest.TestCase):
    def setUp(self):
        self.master, self.slave = pty.openpty()
        self.path = os.ttyname(self.slave)
        self.addCleanup(os.close, self.master)
        self.addCleanup(os.close, self.slave)
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.now = 0
        self.config = settings.defaults()
        self.config["atemIp"] = "192.0.2.12"  # Direct mode must ignore this.
        self.config["multiPolicy"] = "round_robin"
        self.config["acquireMs"] = 0
        self.c = Controller(self.config, Path(tmp.name)/"config.json", lambda: self.now,
                            atem_serial=self.path)
        self.addCleanup(self.c.close)
        self.writes = []
        self.pgm, self.pvw = 1, 2
        self.lamps = set()
        self.ignore_preview = self.drop = self.reject = False
        self.stopped = threading.Event()
        self.peer = threading.Thread(target=self.emulate, daemon=True)
        self.peer.start()
        self.addCleanup(self.stop_peer)
        self.c.tick()
        self.assertTrue(self.c.remote.connected(0), self.c.remote.error)

    def stop_peer(self):
        self.stopped.set()
        self.peer.join(timeout=0.5)

    def emulate(self):
        while not self.stopped.is_set():
            if not select.select([self.master], [], [], .02)[0]:
                continue
            first = os.read(self.master, 1)
            if first == b"\x30":
                os.write(self.master, b"\x84")
                continue
            data = os.read(self.master, first[0])
            if self.drop:
                continue
            if data[0] != 1:
                return
            code = data[1]
            if code == 0x41:
                reply = bytes([3, 1, 0xC1, self.pgm])
            elif code == 0x42:
                reply = bytes([3, 1, 0xC2, self.pvw])
            elif code == 0x46:
                reply = bytes([3, 1, 0xC6 if data[2] in self.lamps else 0xC7, data[2]])
            elif code == 0x4A:
                reply = bytes([3, 1, 0xCA, 4])
            else:
                self.writes.append(first + data)
                if self.reject:
                    os.write(self.master, b"\x01\x40")
                    continue
                if code == 0xC1:
                    self.pgm = data[2]
                elif code == 0xC2 and not self.ignore_preview:
                    self.pvw = data[2]
                elif code == 0xC6:
                    self.lamps.add(data[2])
                elif code == 0xC7:
                    self.lamps.discard(data[2])
                reply = b"\x01\x80"
            os.write(self.master, reply)

    def action(self, action, source=0):
        return self.c.mutate("/api/action", {"action": action, "source": source})

    def test_program_mix_and_dsk(self):
        self.assertIsNone(self.c.sock)
        self.action("program", 2)
        self.assertEqual(self.c.status()["atem"]["program"], 1)
        self.now = .12
        self.c.tick()
        self.assertEqual(self.c.status()["atem"]["program"], 2)
        self.action("mix", 7)
        self.action("dsk1_on")
        self.now = .24
        self.c.tick()
        self.assertTrue(self.c.status()["atem"]["dsk"][0]["onAir"])
        self.action("dsk1_off")
        self.action("dsk1_auto")
        self.assertEqual(self.writes, [bytes.fromhex(s) for s in (
            "03 01 C1 02", "03 01 C2 07", "03 01 CA 04", "03 01 C6 0F",
            "03 01 FB 0B", "03 01 C6 0D", "03 01 C7 0D", "03 01 FB 0C")])
        self.assertIsNone(self.c.sock)

    def test_no_wrong_key_or_ambiguous_routes(self):
        with self.assertRaises(ValueError):
            GVG100(self.path, self.path)
        for name, source in (("program", 9), ("preview", 10), ("mix", -1),
                             ("dsk2_auto", 0), ("cut", 0), ("ftb", 0)):
            with self.assertRaises(ValueError):
                self.action(name, source)
        with self.assertRaisesRegex(ControlError, "Ethernet"):
            self.c.mutate("/api/action", {"action": "production", "control": "aux", "target": 1, "value": 2})
        self.lamps.add(0x1E)
        with self.assertRaises(ControlError):
            self.action("mix", 7)
        self.assertFalse(self.writes)
        self.lamps.clear()
        self.ignore_preview = True
        with self.assertRaises(ControlError):
            self.action("mix", 7)
        self.assertNotIn(bytes.fromhex("03 01 FB 0B"), self.writes)

    def test_auto_uses_rs422_without_ip_and_pauses_on_feedback_loss(self):
        master, slave = pty.openpty()
        self.addCleanup(os.close, master)
        self.addCleanup(os.close, slave)
        self.c.inputs.path = os.ttyname(slave)
        self.c.inputs.retry_at = 0
        self.now = .02
        self.c.tick()
        token = os.read(master, 128).split()[1]
        os.write(master, b"S1 " + token + b" 31\n")  # Sixth receiver active.
        self.now = .035
        self.c.tick()
        self.config["fallbackSource"] = 10
        with self.assertRaises(ValueError):
            self.c.mutate("/api/mode", {"mode": "auto"})
        self.config["fallbackSource"] = 0
        self.c.mutate("/api/mode", {"mode": "auto"})
        self.now = .05
        self.c.tick()
        self.assertEqual(self.writes, [bytes.fromhex("03 01 C1 07")])
        self.now = .08
        self.c.tick()
        self.assertEqual(self.c.status()["atem"]["program"], 7)
        self.assertEqual(self.c.status()["mode"], "auto")
        self.drop = True
        self.now = .24
        self.c.tick()
        self.assertEqual(self.c.status()["mode"], "manual")
        self.assertIsNone(self.c.status()["atem"]["program"])
        self.assertIsNone(self.c.sock)
        self.assertEqual(len(self.writes), 1)

    def test_rejected_take_not_replayed(self):
        self.reject = True
        with self.assertRaises(ControlError):
            self.action("program", 5)
        self.assertFalse(self.c.status()["atem"]["connected"])
        self.reject = False
        self.now = 1.6
        self.c.tick()
        self.assertEqual(len(self.writes), 1)
        self.assertEqual(self.c.status()["atem"]["program"], 1)

    def test_explicit_network_supplement_for_dsk2_only(self):
        self.c.use_udp = True
        peer = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.addCleanup(peer.close)
        peer.bind(("127.0.0.1", 0))
        peer.settimeout(.5)
        self.c.sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.c.sock.setblocking(False)
        self.c.sock.connect(peer.getsockname())
        handshake(self.c.native)
        for _ in range(3):
            peer.recv(2048)
        state = packet(1, 0x8001, 2, block("DskS", bytes([1])+bytes(7)))
        self.c.native.call("receive", state, len(state), 5)
        self.c.native.call("tick", 20)
        self.now = .03
        self.action("dsk2_on")
        data = peer.recv(2048)
        if len(data) == 12:
            data = peer.recv(2048)
        self.assertEqual(data[12:], block("CDsL", bytes([1,1,0,0])))
        self.assertFalse(self.writes)
        self.action("program", 8)
        self.assertEqual(self.writes, [bytes.fromhex("03 01 C1 08")])
