"""Optional local operator console. Never use the Arduino snapshot port."""
import fcntl
import os
import termios
import tty


class SerialControl:
    def __init__(self, path, arduino_path, log):
        if not path.startswith("/dev/") or os.path.realpath(path) == os.path.realpath(arduino_path):
            raise ValueError("Use a separate /dev/ serial adapter for ATEM commands")
        self.path = path
        self.arduino_path = arduino_path
        self.log = log
        self.fd = None
        self.retry_at = 0.0
        self.last_poll = None
        self.error = None

    def close(self):
        if self.fd is not None:
            os.close(self.fd)
        self.fd = None

    def _open(self):
        # Resolve again on every open: udev links can change after a hotplug.
        try:
            if os.path.samefile(self.path, self.arduino_path):
                raise OSError("Control and Arduino paths point to the same port")
        except FileNotFoundError:
            pass  # The Arduino can be offline during manual operation.
        self.fd = os.open(self.path, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
        fcntl.flock(self.fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
        tty.setraw(self.fd, termios.TCSANOW)
        attrs = termios.tcgetattr(self.fd)
        attrs[2] = termios.CS8 | termios.CREAD | termios.CLOCAL
        attrs[4] = attrs[5] = termios.B115200
        termios.tcsetattr(self.fd, termios.TCSANOW, attrs)
        termios.tcflush(self.fd, termios.TCIOFLUSH)
        self.error = None
        self.log("Serial ATEM control ready")

    def poll(self, now, native, now_ms):
        try:
            if self.fd is None:
                if now < self.retry_at:
                    return
                self._open()
                native.call("serial_reset")
            elif now - self.last_poll >= 1.0:
                # A buffered operator take must not fire after a host stall.
                termios.tcflush(self.fd, termios.TCIOFLUSH)
                native.call("serial_reset")
            self.last_poll = now
            try:
                data = os.read(self.fd, 128)  # Bound work per controller tick.
            except BlockingIOError:
                return
            if not data:
                raise OSError("Operator port closed")
            for byte in data:
                reply = native.call("serial_byte", byte, now_ms)
                if reply is not None:
                    line = reply + b"\r\n"
                    if os.write(self.fd, line) != len(line):
                        raise OSError("Incomplete operator reply")
        except (OSError, termios.error) as exc:
            self.close()
            if self.error != str(exc):
                self.log(f"Serial ATEM control unavailable: {exc}")
            self.error = str(exc)
            self.retry_at = now + 1.0
