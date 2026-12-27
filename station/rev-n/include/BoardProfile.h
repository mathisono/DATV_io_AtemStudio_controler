#pragma once

#include <array>
#include <cstdint>

namespace board {
#if defined(DATV_BOARD_POE_ISO)
constexpr const char* name = "Olimex ESP32-POE-ISO (WROOM)";
constexpr std::array<uint8_t, 6> alarmPins{{4, 13, 14, 32, 33, 36}};
constexpr bool ethernet = true;
// Default for a verified contact-sensing interface that sinks the GPIO LOW.
// ProView relay contacts do not supply a powered HIGH signal.
constexpr bool activeHigh = false;
#elif defined(DATV_BOARD_S3_W5500)
constexpr const char* name = "Waveshare ESP32-S3-POE-ETH-8DI-8DO";
constexpr std::array<uint8_t, 6> alarmPins{{4, 5, 6, 7, 8, 9}};  // IN1..6
constexpr bool ethernet = true;
constexpr bool activeHigh = false;
constexpr uint8_t remoteTx = 1, remoteRx = 44; // IO1 and RXD pads. Leave TXD0 free for boot.
constexpr uint8_t spareInput = 10, modeSwitch = 11;  // IN7 spare, IN8 maintained dry contact
constexpr uint8_t ethIrq = 12, ethMosi = 13, ethMiso = 14, ethSck = 15;
constexpr uint8_t ethCs = 16, ethReset = 39;
#elif defined(DATV_BOARD_WIFI)
constexpr const char* name = "ESP32 DevKit / Wi-Fi bench profile";
constexpr std::array<uint8_t, 6> alarmPins{{16, 17, 18, 19, 21, 22}};
constexpr bool ethernet = false;
constexpr bool activeHigh = true;
#else
#error "Select an explicit supported hardware profile in platformio.ini"
#endif
}  // namespace board
