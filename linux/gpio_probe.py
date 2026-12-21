#!/usr/bin/env python3
"""Read Arduino or ESP32-S3 USB snapshots without starting the ATEM controller.

Stop the service and close serial monitors first. Only Q1 input queries are sent;
this tool does not interpret relay polarity or issue GPIO/ATEM output commands.
"""
import argparse
import json
import math
import time

from serial_inputs import SerialInputs


def positive_seconds(value):
    number = float(value)
    if not math.isfinite(number) or not 0 < number <= 3600:
        raise argparse.ArgumentTypeError("seconds must be greater than 0 and at most 3600")
    return number


def observe(reader, now, started):
    fresh = reader.fresh(now)
    return {
        "elapsedMs": round((now - started) * 1000),
        "known": fresh,
        "ageMs": None if reader.last_snapshot is None else round((now - reader.last_snapshot) * 1000),
        "mask": reader.mask if fresh else None,
        "levels": {label: ("HIGH" if reader.mask & (1 << bit) else "LOW") if fresh else "UNKNOWN"
                   for bit, label in enumerate(reader.labels)},
        "error": reader.error,
    }


def run(device, seconds, esp32_s3_usb=False):
    reader = SerialInputs(device, esp32_s3_usb)
    started = time.monotonic()
    seen = lost = False
    previous = None
    next_report = started
    try:
        while True:
            now = time.monotonic()
            reader.poll(now)
            result = observe(reader, now, started)
            if seen and not result["known"]:
                lost = True
            seen = seen or result["known"]
            signature = (result["known"], result["mask"], result["error"])
            done = now - started >= seconds
            if signature != previous or now >= next_report or done:
                print(json.dumps(result), flush=True)
                previous, next_report = signature, now + 0.5
            if done:
                return 0 if seen and result["known"] and not lost else 1
            time.sleep(0.01)
    finally:
        reader.close()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--device", required=True, help="Observed /dev/serial/by-id/... or by-path/... link")
    parser.add_argument("--seconds", type=positive_seconds, default=10.0, help="Bounded observation period (default: 10)")
    parser.add_argument("--esp32-s3-usb", action="store_true", help="Label S3 field terminals IN1-IN6")
    args = parser.parse_args()
    try:
        return run(args.device, args.seconds, args.esp32_s3_usb)
    except KeyboardInterrupt:
        return 130


if __name__ == "__main__":
    raise SystemExit(main())
