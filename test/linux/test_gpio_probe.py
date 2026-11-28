"""Exercise the standalone probe against a real pseudo-terminal, no hardware."""
import fcntl
import json
import os
from pathlib import Path
import pty
import select
import subprocess
import sys
import tempfile
import time
import unittest

PROBE = Path(__file__).resolve().parents[2] / "linux" / "gpio_probe.py"


class ProbeIntegration(unittest.TestCase):
    def exercise(self, seconds, reply, locked=False):
        master, slave = pty.openpty()
        process = None
        queries = []
        try:
            if locked:
                fcntl.flock(slave, fcntl.LOCK_EX | fcntl.LOCK_NB)
            process = subprocess.Popen([sys.executable, str(PROBE), "--device", os.ttyname(slave),
                                        "--seconds", str(seconds)], stdout=subprocess.PIPE,
                                       stderr=subprocess.PIPE, text=True)
            deadline = time.monotonic() + seconds + 5
            buffer = b""
            while process.poll() is None and time.monotonic() < deadline:
                if select.select([master], [], [], 0.02)[0]:
                    buffer += os.read(master, 1024)
                    while b"\n" in buffer:
                        line, buffer = buffer.split(b"\n", 1)
                        self.assertRegex(line, rb"^Q1 [0-9a-f]{8}$", "Only input queries are emitted")
                        queries.append(line)
                        mask = reply(len(queries))
                        if mask is not None:
                            os.write(master, b"S1 " + line.split()[1] + b" " + str(mask).encode() + b"\r\n")
            output, errors = process.communicate(timeout=2)
            self.assertEqual(errors, "")
            return process.returncode, [json.loads(line) for line in output.splitlines()], queries
        finally:
            if process is not None and process.poll() is None:
                process.kill()
                process.communicate()
            os.close(master)
            os.close(slave)

    def test_levels_change_without_polarity_or_atem(self):
        code, rows, queries = self.exercise(.45, lambda n: 63 if n == 1 else 62)
        self.assertEqual(code, 0)
        self.assertGreater(len(queries), 1)
        known = [row for row in rows if row["known"]]
        self.assertIn(63, [row["mask"] for row in known])
        self.assertEqual(known[-1]["levels"]["D4"], "LOW")
        self.assertEqual(known[-1]["levels"]["D5"], "HIGH")

    def test_loss_after_first_snapshot_is_failure_and_unknown(self):
        code, rows, _ = self.exercise(1.4, lambda n: 62 if n == 1 else None)
        self.assertEqual(code, 1)
        self.assertTrue(any(row["known"] for row in rows))
        self.assertIsNone(rows[-1]["mask"])
        self.assertEqual(set(rows[-1]["levels"].values()), {"UNKNOWN"})

    def test_existing_reader_lock_is_respected(self):
        code, rows, queries = self.exercise(.1, lambda _: 0, locked=True)
        self.assertEqual(code, 1)
        self.assertEqual(queries, [])
        self.assertTrue(all(not row["known"] for row in rows))

    def test_missing_device_and_invalid_duration(self):
        with tempfile.TemporaryDirectory() as directory:
            command = [sys.executable, str(PROBE), "--device", str(Path(directory) / "missing")]
            result = subprocess.run(command + ["--seconds", "0.05"], capture_output=True, text=True, timeout=5)
            self.assertEqual(result.returncode, 1)
            self.assertTrue(all(json.loads(line)["mask"] is None for line in result.stdout.splitlines()))
            result = subprocess.run(command + ["--seconds", "nan"], capture_output=True, text=True, timeout=5)
            self.assertEqual(result.returncode, 2)


if __name__ == "__main__":
    unittest.main()
