#pragma once
#include <Arduino.h>
#include <vector>

// TCA9554 registers, with independent fault injection during a transfer.
struct TestWire {
  uint8_t reg[4] = {0, 0xa5, 0, 0x5a};
  bool offline = false, ignoreWrite = false;
  int address = -1, data = -1;
  std::vector<int> writes;
  std::function<void()> afterRead;

  bool begin(int sda, int scl, int rate) { return sda == 42 && scl == 41 && rate == 100000; }
  void setTimeOut(int timeout) { assert(timeout == 15); }
  void beginTransmission(int chip) {
    assert(chip == 0x20);
    address = data = -1;
  }
  void write(uint8_t byte) {
    if (address == -1) address = byte;
    else data = byte;
  }
  int endTransmission(bool stop = true) {
    if (offline) return 2;
    assert(address == 1 || address == 3);
    if (stop) {
      assert(data >= 0);
      writes.push_back(address);
      if (!ignoreWrite) reg[address] = data;
    } else assert(data == -1);
    return 0;
  }
  size_t requestFrom(int chip, size_t count) {
    assert(chip == 0x20 && count == 1);
    return offline ? 0 : 1;
  }
  int read() {
    const int value = reg[address];
    if (afterRead) afterRead();
    return value;
  }
};
inline TestWire Wire;
