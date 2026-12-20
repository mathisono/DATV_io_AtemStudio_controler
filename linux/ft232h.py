"""Trevor's FT232H: six possible contact returns and one optional C0 request."""
import re
from contextlib import suppress

C0 = 1 << 8                     # MPSSE: D0..7 low byte, C0..7 high byte
MAX_AGE = 0.20
FILTER = 0.020
POLL = 0.010


class FtInputs:
    def __init__(self, serial, channels, allow_ptt, clock, factory=None):
        if not re.fullmatch(r"[A-Za-z0-9_-]{3,64}", serial) or (serial.isdecimal() and int(serial) < 256):
            raise ValueError("Specify the FT232H USB serial number, not a device index or path")
        if channels not in (4, 6):
            raise ValueError("Choose four or six independent FT232H contacts")
        if factory is None:
            from pyftdi.gpio import GpioMpsseController
            factory = GpioMpsseController
        self.factory, self.clock = factory, clock
        self.channels, self.allow_ptt = channels, allow_ptt
        self.path = f"ftdi://ftdi:232h:{serial}/1"
        self.gpio = None
        self.last_snapshot = None
        self.error = "Waiting for FT232H"
        self.next_poll = self.mask = 0
        self.requested = False

    def fresh(self, now):
        return self.last_snapshot is not None and now - self.last_snapshot < MAX_AGE

    def close(self):
        self.last_snapshot = None
        if self.gpio is not None:
            if self.allow_ptt:
                with suppress(Exception):
                    self.gpio.write(0)
            with suppress(Exception):
                self.gpio.close()
        self.requested = False
        self.gpio = None

    def _fault(self, exc):
        self.error = f"FT232H: {exc}"
        self.close()
        self.next_poll = self.clock() + 1

    def request(self, on):
        if on and (not self.allow_ptt or not self.fresh(self.clock())):
            raise OSError("FT232H request inhibited")
        if on == self.requested:
            return
        try:
            self.gpio.write(C0 if on else 0)
            self.requested = on
        except Exception as exc:  # PyUSB, libusb and PyFtdi have distinct exception types.
            self._fault(exc)
            raise OSError(self.error) from exc

    def poll(self, now):
        if now < self.next_poll:
            return
        try:
            if self.gpio is None:
                self.gpio = self.factory()
                self.gpio.configure(self.path, direction=C0 if self.allow_ptt else 0, initial=0)
                if self.gpio.width != 16:
                    raise OSError("Expected a 16-bit FT232H MPSSE port")
                self.candidate = None
                self.since = [0.0] * self.channels
                self.mask = 0
            # read_pins/peek cannot sample the high byte. Request exactly one fresh word.
            start = self.clock()
            word, = self.gpio.read(1, peek=False)
            end = self.clock()
            if type(word) is not int or not 0 <= word <= 0xffff:
                raise OSError("Invalid GPIO snapshot")
            if end - start >= MAX_AGE or (self.last_snapshot is not None and not self.fresh(end)):
                raise OSError("Stale GPIO snapshot")
            if self.allow_ptt and bool(word & C0) != self.requested:
                raise OSError("C0 request readback mismatch")
            raw = (word >> 9) & ((1 << self.channels) - 1)
            for i in range(self.channels):
                bit = 1 << i
                if self.candidate is None or (raw ^ self.candidate) & bit:
                    self.since[i] = end
                elif end - self.since[i] >= FILTER:
                    self.mask = (self.mask & ~bit) | (raw & bit)
            self.candidate = raw
            if self.last_snapshot is not None or end - max(self.since) >= FILTER:
                self.last_snapshot = end
                self.error = ""
            self.next_poll = end + POLL
        except Exception as exc:
            self._fault(exc)
