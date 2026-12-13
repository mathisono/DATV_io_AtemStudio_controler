"""Direct ATEM REMOTE (GVG100) for Linux, 38400 8O1. One outstanding request."""
import argparse
import fcntl
import os
import select
import termios
import time
import tty

# Conservative common crosspoints. Legacy 09 can mean color background.
MAX_SOURCE = 8
ACTIONS = ("program", "preview", "mix", "dsk1_on", "dsk1_off", "dsk1_auto")
TIMEOUT = 0.06


class GVG100:
    def __init__(self, path, arduino_path=None):
        if not path.startswith("/dev/"):
            raise ValueError("Specify the RS-422 adapter under /dev/")
        self.path = path
        self.arduino_path = arduino_path
        self._check_path()
        self.fd = None
        self.generation = 0
        self.errors = self.sent = 0
        self.retry_at = self.next_poll = 0.0
        self.last_rx = None
        self.error = "Waiting for ATEM REMOTE"
        self._clear()

    def _check_path(self):
        if self.arduino_path and os.path.realpath(self.path) == os.path.realpath(self.arduino_path):
            raise ValueError("The Arduino and the ATEM require separate ports")

    def _clear(self):
        self.program = self.preview = self.dsk = self.dsk_moving = self.transition = None
        self.last_rx = None

    def close(self):
        if self.fd is not None:
            os.close(self.fd)
        self.fd = None
        self._clear()

    def _fail(self, exc, now):
        self.close()
        self.errors += 1
        self.error = str(exc)
        self.retry_at = now + 1.5

    def _send(self, data):
        if os.write(self.fd, data) != len(data):
            raise OSError("Incomplete RS-422 write")

    def _read(self, count, deadline):
        result = bytearray()
        while len(result) < count:
            remaining = deadline - time.monotonic()
            if remaining <= 0 or not select.select([self.fd], [], [], remaining)[0]:
                raise TimeoutError("No complete GVG100 reply")
            data = os.read(self.fd, count - len(result))
            if not data:
                raise OSError("ATEM REMOTE disconnected")
            result.extend(data)
        return bytes(result)

    def _open(self):
        self._check_path()
        self.fd = os.open(self.path, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
        fcntl.flock(self.fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
        tty.setraw(self.fd, termios.TCSANOW)
        attrs = termios.tcgetattr(self.fd)
        # Clear any retained odd-parity selection before reapplying 8O1 on reopen.
        if attrs[2] & termios.PARODD:
            attrs[2] &= ~termios.PARODD
            termios.tcsetattr(self.fd, termios.TCSANOW, attrs)
        attrs[2] = termios.CS8 | termios.CREAD | termios.CLOCAL | termios.PARENB | termios.PARODD
        attrs[4] = attrs[5] = termios.B38400
        termios.tcsetattr(self.fd, termios.TCSANOW, attrs)
        termios.tcflush(self.fd, termios.TCIOFLUSH)
        # Linux x86 break ioctls; tcsendbreak(0) would hold for ~250 ms.
        # The nominal GVG break is 17–20 bit times. Verify actual USB timing.
        fcntl.ioctl(self.fd, getattr(termios, "TIOCSBRK", 0x5427))
        try:
            time.sleep(17 / 38400)
        finally:
            fcntl.ioctl(self.fd, getattr(termios, "TIOCCBRK", 0x5428))
        time.sleep(2 / 38400)
        self._send(b"\x30")
        if self._read(1, time.monotonic() + TIMEOUT) != b"\x84":
            raise OSError("ATEM did not acknowledge GVG100 address 30h")
        self.generation += 1

    def _exchange(self, opcode, *args):
        # Count excludes itself. EX=01 selects the first M/E.
        self._send(bytes((2 + len(args), 1, opcode, *args)))
        deadline = time.monotonic() + TIMEOUT
        count = self._read(1, deadline)[0]
        if count == 0x85:
            raise OSError("GVG100 negative acknowledgement")
        if opcode >= 0x80:
            if count != 1 or (self._read(1, deadline)[0] & 0xE0) != 0x80:
                raise OSError(f"GVG100 write {opcode:02X} not confirmed")
            return
        if count != 3:
            raise OSError("Wrong GVG100 response length")
        effect, code, value = self._read(count, deadline)
        if effect != 1:
            raise OSError("Wrong GVG100 effect address")
        if opcode == 0x46:
            if code not in (0xC6, 0xC7) or value != args[0]:
                raise OSError("Wrong GVG100 lamp reply")
            return code == 0xC6
        if code != (opcode | 0x80):
            raise OSError("Wrong GVG100 bus or mode reply")
        return value

    def connected(self, now):
        return self.last_rx is not None and now - self.last_rx < 0.5

    def poll(self, now):
        if self.last_rx is not None and not self.connected(now):
            self._fail("Stale GVG100 feedback", now)
        if now < self.retry_at or now < self.next_poll:
            return
        try:
            if self.fd is None:
                self._open()
            program = self._exchange(0x41)
            preview = self._exchange(0x42)
            transition = self._exchange(0x46, 0x0B)
            dsk = self._exchange(0x46, 0x0D)
            moving = self._exchange(0x46, 0x0C)
            self.program, self.preview, self.transition = program, preview, transition
            self.dsk, self.dsk_moving = dsk, moving
            self.last_rx, self.next_poll, self.error = now, now + 0.1, ""
        except (OSError, termios.error, ValueError) as exc:
            self._fail(exc, now)

    def _mix(self, source):
        # Never blindly press AUTO after a lost or ignored setup command.
        if self._exchange(0x46, 0x1E):
            raise ValueError("Untie DSK 1 before MIX; check DSK 2 on the panel")
        self._exchange(0xC2, source)
        self._exchange(0xCA, 0x04)   # BKGD only
        self._exchange(0xC6, 0x0F)   # MIX lamp on; use panel rate
        time.sleep(0.04)             # Allow settings to take effect at a field boundary.
        if (self._exchange(0x42) != source or self._exchange(0x4A) & 7 != 4
                or not self._exchange(0x46, 0x0F) or self._exchange(0x46, 0x0B)
                or self._exchange(0x46, 0x1E)):
            raise ValueError("Preview, background MIX or untied DSK not confirmed; AUTO stopped")
        self._exchange(0xFB, 0x0B)

    def action(self, name, source, now):
        if name not in ACTIONS:
            raise ValueError("Unsupported GVG100 action")
        if name in ("program", "preview", "mix") and (type(source) is not int or not 0 <= source <= MAX_SOURCE):
            raise ValueError("GVG100 supports Black or inputs 1–8 only")
        if not self.connected(now):
            raise OSError("ATEM REMOTE feedback unavailable")
        try:
            if name.startswith("dsk1_"):
                if self._exchange(0x46, 0x0C):
                    raise ValueError("DSK 1 is in transition")
                if name == "dsk1_auto":
                    self._exchange(0xFB, 0x0C)
                else:
                    self._exchange(0xC6 if name == "dsk1_on" else 0xC7, 0x0D)
            elif self.transition:
                raise ValueError("A transition is in progress")
            elif name == "mix":
                self._mix(source)
            else:
                self._exchange(0xC1 if name == "program" else 0xC2, source)
            self.sent += 1
            self.next_poll = 0
        except (OSError, termios.error) as exc:
            self._fail(exc, now)
            raise OSError(f"{exc}; check the switcher before another command") from exc


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("port", help="USB to RS-422 adapter, e.g. /dev/serial/by-id/...")
    parser.add_argument("action", choices=("status",) + ACTIONS)
    parser.add_argument("source", nargs="?", type=int, choices=range(MAX_SOURCE + 1))
    args = parser.parse_args()
    if (args.source is not None) != (args.action in ("program", "preview", "mix")):
        parser.error("Only program, preview and mix require a source")
    switcher = GVG100(args.port)
    try:
        switcher.poll(time.monotonic())
        if switcher.error:
            raise OSError(switcher.error)
        if args.action == "status":
            print(f"PGM={switcher.program} PVW={switcher.preview} TRANS={switcher.transition} "
                  f"DSK1={switcher.dsk} DSK1_MOVING={switcher.dsk_moving}")
        else:
            switcher.action(args.action, args.source, time.monotonic())
            print("Write acknowledged. Check actual output and status.")
    except (OSError, ValueError) as exc:
        parser.exit(1, f"{exc}\n")
    finally:
        switcher.close()


if __name__ == "__main__":
    main()
