"""Exercise FT232H input and the independent watchdog with no RF hardware."""
import os
import pty
import sys
import unittest
from pathlib import Path
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "linux"))
from controller import Controller, ControlError
from ft232h import FtInputs
import settings
from test_controller import handshake, packet, block


class Port:
    width = 16
    def __init__(self):
        self.writes = []
        self.word = 0
        self.lost = False

    def configure(self, url, direction, initial):
        self.url, self.direction = url, direction
        self.word = (self.word & ~direction) | initial

    def read(self, n, peek):
        if self.lost:
            raise OSError("USB lost")
        assert n == 1 and not peek
        return (self.word,)

    def write(self, out):
        self.writes.append(out)
        self.word = (self.word & ~self.direction) | out

    def close(self):
        pass


class Bench(unittest.TestCase):
    def setUp(self):
        self.now = 0.0
        self.port = Port()
        self.master, self.slave = pty.openpty()
        os.set_blocking(self.master, False)
        self.addCleanup(os.close, self.master)
        self.addCleanup(os.close, self.slave)

    def start(self, channels=6, watchdog=True, monitor=False):
        cfg = settings.defaults()
        cfg.update(serialDevice=os.ttyname(self.slave), acquireMs=0, releaseMs=0)
        for r in cfg["inputs"]:
            r["activeHigh"] = True
        with patch("controller.FtInputs", side_effect=lambda *a: FtInputs(*a, factory=lambda: self.port)):
            self.c = Controller(cfg, None, clock=lambda: self.now, ft232h="TEST123",
                                channels=channels, ptt_watchdog=watchdog, monitor_only=monitor)
        self.addCleanup(self.c.close)
        self.c.tick()
        # Drive the real control core with an ATEM handshake, no network device.
        self.c.udp_retry = 100  # no real socket; leave the injected session running
        handshake(self.c.native)
        self.advance(5)
        return self.c

    def advance(self, ticks, reply=True):
        for _ in range(ticks):
            self.now += .011
            if reply:
                try:
                    data = os.read(self.master, 256)
                except BlockingIOError:
                    data = b""
                for frame in data.splitlines(keepends=True):
                    if frame.startswith(b"P1 "):
                        os.write(self.master, b"W" + frame[1:])
            self.c.tick()

    def test_four_contact_monitor_cannot_drive_c0_or_invent_locks(self):
        self.port.word = 0xffff
        c = self.start(4, monitor=True)
        self.assertEqual(self.port.direction, 0)
        self.assertIsNone(c.status()["ptt"])
        self.assertEqual([r["locked"] for r in c.status()["inputs"]], [True]*4 + [None]*2)
        for action in ("arm", "key"):
            with self.assertRaises(ControlError):
                c.mutate("/api/ptt", {"action": action})
        self.assertEqual(self.port.writes, [])

    def test_four_contact_auto_requires_disabled_unwired_routes(self):
        c = self.start(4, watchdog=False)
        self.assertEqual(self.port.direction, 0)
        with self.assertRaisesRegex(ControlError, "Disable receivers"):
            c.mutate("/api/mode", {"mode": "auto"})

    def test_mpsse_mask_debounce_and_offline_rearm(self):
        self.port.word = 0x82ff  # C1 only, ignore D bus & C7
        c = self.start(watchdog=False)
        self.assertEqual(self.port.url, "ftdi://ftdi:232h:TEST123/1")
        self.assertEqual(c.inputs.mask, 1)
        self.port.word = 0x4000  # C6
        self.advance(2)
        self.assertEqual(c.inputs.mask, 1)
        self.advance(2)
        self.assertEqual(c.inputs.mask, 32)
        self.assertEqual(c.status()["inputs"][5]["gpio"], "C6")
        c.mutate("/api/mode", {"mode": "auto"})
        self.port.lost = True
        self.advance(1)
        self.assertFalse(c.status()["ft232h"]["fresh"])
        self.assertIsNone(c.status()["inputs"][5]["locked"])
        self.port.lost = False
        self.advance(99)
        self.assertTrue(c.status()["ft232h"]["fresh"])
        self.assertEqual(c.status()["mode"], "manual")

    def key(self):
        c = self.start()
        self.assertEqual(self.port.direction, 0x0100)
        ticket = c.mutate("/api/ptt", {"action": "arm"})["ticket"]
        self.advance(10)
        self.assertEqual(c.status()["ptt"]["state"], "armed")
        self.assertFalse(self.port.writes)
        with self.assertRaises(ControlError):
            c.mutate("/api/ptt", {"action": "key", "ticket": "old"})
        c.mutate("/api/ptt", {"action": "key", "ticket": ticket})
        self.advance(11)
        self.assertEqual(c.status()["ptt"]["state"], "keyed")
        self.assertEqual(self.port.writes, [0x0100])
        with self.assertRaises(ControlError):
            c.mutate("/api/ptt", {"action": "key", "ticket": ticket})
        return c

    def test_independent_usb_failures_and_no_rekey(self):
        c = self.key()
        self.advance(26, reply=False)
        self.assertEqual(self.port.writes[-1], 0)
        self.assertEqual(c.ptt.op, "O")
        self.advance(78)
        self.assertNotIn(0x0100, self.port.writes[1:])

    def test_ft_loss_drops_watchdog(self):
        c = self.key()
        self.port.lost = True
        self.advance(1, reply=False)
        self.assertEqual(c.ptt.op, "O")
        self.assertIn(b" O\n", os.read(self.master, 256))

    def test_program_change_releases(self):
        c = self.key()
        update = packet(1, 0x8001, 2, block("PrgI", bytes([0, 0, 0, 3])))
        c.native.call("receive", update, len(update), c.now_ms())
        self.advance(1)
        self.assertEqual(c.ptt.op, "O")
        self.assertEqual(self.port.writes[-1], 0)

    def test_bounded_key_even_with_healthy_links(self):
        c = self.key()
        for seq in range(2, 9):
            update = packet(1, 0x8001, seq, block("PrgI", bytes([0, 0, 0, 1])))
            c.native.call("receive", update, len(update), c.now_ms())
            self.advance(40)
        self.assertEqual(c.ptt.error, "Time limit")
        self.assertEqual(self.port.writes, [0x100, 0])
