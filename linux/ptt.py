"""Independent, bounded bench PTT. GPIO request and Arduino permit are in series."""
from contextlib import suppress
import os
import secrets
import termios

from serial_inputs import open_cdc

POLL, TIMEOUT = 0.08, 0.25
ARM_SECONDS, KEY_SECONDS = 5, 3


class Watchdog:
    def __init__(self, path, inputs, clock, log):
        self.path, self.inputs, self.clock, self.log = path, inputs, clock, log
        self.fd = self.pending = self.ack = self.last_ack = None
        self.next_poll = self.deadline = 0
        self.seq = secrets.randbits(32)
        self.op = "O"
        self.error = "Waiting for Arduino OFF acknowledgement"
        self.ticket = self.program = None

    def _frame(self, op):
        self.seq = (self.seq + 1) & 0xffffffff
        return f"P1 {self.seq:08x} {op}\n".encode("ascii")

    def stop(self, reason=""):
        active = self.op != "O"
        self.op = "O"
        self.ticket = self.program = self.pending = self.ack = self.last_ack = None
        self.error = reason
        if self.fd is not None:
            # Drop the independent permit first, even if a USB GPIO operation hangs.
            with suppress(OSError):
                os.write(self.fd, self._frame("O"))
            with suppress(OSError):
                os.close(self.fd)
            self.fd = None
        with suppress(OSError):
            self.inputs.request(False)
        self.next_poll = self.clock() + 0.6
        if active:
            self.log("PTT release requested: " + (reason or "operator stop"))

    def ready(self, program):
        now = self.clock()
        return (program is not None and self.inputs.fresh(now) and
                self.last_ack is not None and now - self.last_ack < TIMEOUT and
                self.ack == self.op and (self.op == "O" or
                (now < self.deadline and program == self.program)))

    def command(self, op, program, ticket=None):
        if op == "stop":
            self.stop()
            return {"ok": True, "message": "PTT release requested"}
        if not self.ready(program):
            raise ValueError("Wait for current inputs, manual Program and watchdog feedback")
        now = self.clock()
        if op == "arm" and self.op == "O":
            self.program = program
            self.op, self.deadline = "A", now + ARM_SECONDS
            self.ticket = secrets.token_hex(16)
            self.log(f"PTT arm requested for Program {program}")
            return {"ok": True, "ticket": self.ticket, "message": "Arm requested; wait for Arduino"}
        if op == "key" and self.op == "A" and self.ticket and ticket == self.ticket:
            self.ticket = None
            self.op, self.deadline = "K", now + KEY_SECONDS
            self.log("PTT test requested (3 s maximum host request)")
            return {"ok": True, "message": "PTT test requested"}
        raise ValueError("PTT requires a new arm followed by one key request")

    def poll(self, program):
        now = self.clock()
        if self.op != "O":
            if program != self.program or not self.inputs.fresh(now):
                self.stop("Input or Program interlock lost")
                return
            if now >= self.deadline:
                self.stop("Time limit")
                return
        try:
            if self.fd is None:
                if now < self.next_poll:
                    return
                self.fd = open_cdc(self.path)
            if self.last_ack is not None and now - self.last_ack >= TIMEOUT:
                raise OSError("Arduino heartbeat lost")
            if self.pending:
                frame, sent, reply = self.pending
                if now - sent >= TIMEOUT:
                    raise OSError("Arduino reply timeout")
                try:
                    data = os.read(self.fd, 64)
                except BlockingIOError:
                    return
                expected = b"W" + frame[1:]
                reply += data
                if not data or not expected.startswith(reply):
                    raise OSError("Invalid Arduino watchdog reply")
                if reply != expected:
                    self.pending = (frame, sent, reply)
                    return
                self.ack, self.last_ack, self.pending = chr(frame[-2]), now, None
                self.error = ""
            if now < self.next_poll:
                return
            if self.op == "K" and not self.inputs.requested:
                self.inputs.request(True)
                # Wait for the FT232H driver to confirm the C0 level before K.
                self.request_time = self.clock()
                return
            if self.op == "K" and self.inputs.last_snapshot <= self.request_time:
                return
            frame = self._frame(self.op)
            if os.write(self.fd, frame) != len(frame):
                raise OSError("Incomplete watchdog write")
            self.pending, self.next_poll = (frame, now, b""), now + POLL
        except (OSError, termios.error) as exc:
            self.stop(str(exc))

    def status(self, program):
        fresh = self.last_ack is not None and self.clock() - self.last_ack < TIMEOUT
        return {"state": {"O": "off", "A": "armed", "K": "keyed"}.get(self.ack, "unknown")
                if fresh else "unknown", "ready": self.ready(program),
                "requested": self.inputs.requested, "error": self.error}
