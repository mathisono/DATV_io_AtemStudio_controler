#!/bin/sh
# Run from the project root after PlatformIO has installed ArduinoJson.
set -eu
fixture=$(mktemp -d)
trap 'rm -rf "$fixture"' EXIT
"${CXX:-g++}" -std=c++17 -DDATV_BOARD_S3_W5500 -Itest/settings -Iinclude -Ilib/Arbitration -Ilib/AtemClient/include \
  -I.pio/libdeps/esp32-s3-w5500/ArduinoJson/src src/Settings.cpp test/settings/verify.cpp -o "$fixture/check"
"$fixture/check"
