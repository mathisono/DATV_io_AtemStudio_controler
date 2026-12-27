"""Compile and run hardware-independent control and UDP session tests."""
from pathlib import Path
import os
import shlex
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
SUITES = {
    "pc-ready": ["-Iinclude", "test/native/pc_ready_test.cpp"],
    "receiver-desk": [
        "-Iinclude", "-Ilib/Arbitration", "-Ilib/AtemClient/include", "-Ilib/AtemClient/tests",
        "lib/Arbitration/Arbitration.cpp", "lib/AtemClient/src/AtemProtocol.cpp",
        "lib/AtemClient/src/Production.cpp", "test/native/desk_test.cpp",
    ],
    "upstream": [
        "-Iinclude", "-Ilib/Arbitration", "-Ilib/ProgramCoordinator", "-Ilib/AtemClient/include",
        "lib/Arbitration/Arbitration.cpp", "lib/ProgramCoordinator/ProgramCoordinator.cpp",
        "lib/AtemClient/src/AtemProtocol.cpp", "lib/AtemClient/src/Production.cpp",
        "lib/AtemClient/src/Upstream.cpp", "lib/AtemClient/src/MacroBank.cpp", "lib/AtemClient/tests/upstream_test.cpp",
    ],
    "gvg100": ["-Iinclude", "-Ilib/AtemClient/include", "test/native/gvg100_test.cpp"],
    "station-output": ["-Itest/native/s3", "-Iinclude", "test/native/station_output_test.cpp"],
    "usb-contacts": ["-Iinclude", "-DDATV_BOARD_S3_W5500=1", "test/native/usb_contacts_test.cpp"],
    "ptt-permit": ["-Ifirmware/lattepanda-watchdog/src", "test/native/permit_test.cpp"],
    "arbitration": [
        "-Ilib/Arbitration",
        "lib/Arbitration/Arbitration.cpp",
        "test/native/arbitration_test.cpp",
    ],
    "atem-session": [
        "-Ilib/AtemClient/include",
        "lib/AtemClient/src/AtemProtocol.cpp",
        "lib/AtemClient/src/Production.cpp",
        "lib/AtemClient/tests/session_test.cpp",
    ],
    "w6cx": [
        "-Iinclude", "-Ilib/Arbitration", "-Ilib/ProgramCoordinator",
        "lib/Arbitration/Arbitration.cpp", "lib/ProgramCoordinator/ProgramCoordinator.cpp",
        "test/native/w6cx_test.cpp",
    ],
    "program-coordinator": [
        "-Ilib/Arbitration",
        "-Ilib/ProgramCoordinator",
        "lib/ProgramCoordinator/ProgramCoordinator.cpp",
        "test/native/program_coordinator_test.cpp",
    ],
}

with tempfile.TemporaryDirectory(prefix="datv-native-") as directory:
    for name, sources in SUITES.items():
        executable = Path(directory) / name
        command = [*shlex.split(os.environ.get("CXX", "g++")), "-std=c++17",
                   "-Wall", "-Wextra", "-Werror", "-pedantic", *sources,
                   "-o", str(executable)]
        subprocess.run(command, cwd=ROOT, check=True)
        subprocess.run([str(executable)], cwd=ROOT, check=True)
