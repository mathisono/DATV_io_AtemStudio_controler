#pragma once
#include <stdint.h>

// Independent bench permit only. The receiver controller does not request PTT.
// A valid OFF synchronizes sequence numbers. All other frames must be consecutive.
class Permit {
 public:
  static constexpr uint32_t heartbeatMs = 500, armMs = 10000, keyMs = 5000;
  char state() const { return state_; }
  bool enabled() const { return state_ == 'K'; }
  void fault() { state_ = 'F'; }
  void tick(uint32_t now) {
    if (state_ != 'A' && state_ != 'K') return;
    if (now - last_ >= heartbeatMs ||
        now - since_ >= (enabled() ? keyMs : armMs)) fault();
  }

  // Exact ASCII frame: P1 xxxxxxxx O|A|K. Embedded NUL/CR are not ignored.
  bool frame(const char* data, uint8_t size, uint32_t now) {
    tick(now);
    if (size != 13 || data[0] != 'P' || data[1] != '1' ||
        data[2] != ' ' || data[11] != ' ') return reject();
    uint32_t seq = 0;
    for (uint8_t i = 3; i < 11; ++i) {
      char c = data[i];
      if (c >= '0' && c <= '9') seq = (seq << 4) | (c - '0');
      else if (c >= 'a' && c <= 'f') seq = (seq << 4) | (c - 'a' + 10);
      else return reject();
    }
    const char op = data[12];
    if (op != 'O') {
      if (seq != next_ || state_ == 'F') return reject();
      if (op == 'A') {
        if (state_ != 'O' && state_ != 'A') return reject();
      } else if (op == 'K') {
        if (state_ != 'A' && state_ != 'K') return reject();
      } else return reject();
    }
    if (op != state_) since_ = now;  // Heartbeats never restart the key timer.
    state_ = op;
    last_ = now;
    next_ = seq + 1;
    return true;
  }

 private:
  bool reject() { fault(); return false; }
  char state_ = 'F';
  uint32_t since_ = 0, last_ = 0, next_ = 0;
};
