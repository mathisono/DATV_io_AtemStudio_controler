#pragma once

#include <stdint.h>
#include <string.h>

namespace datv {
// Shared by the onboard ATmega32U4 and S3. Report electrical levels only:
// the Linux controller applies polarity, qualification and routing policy.
class UsbContacts {
 public:
  void sample(uint8_t raw, uint32_t now) {
    raw &= 0x3f;
    if (!started_) {
      candidate_ = stable_ = raw;
      started_ = true;
    }
    for (uint8_t bit = 0; bit < 6; ++bit) {
      const uint8_t mask = 1u << bit;
      if ((candidate_ ^ raw) & mask) since_[bit] = now;
      if (static_cast<uint32_t>(now - since_[bit]) >= 20) {
        stable_ = (stable_ & ~mask) | (raw & mask);
      }
    }
    candidate_ = raw;
  }

  // At most one small batch per loop: a noisy port must not starve sampling.
  template <typename Port>
  void serve(Port& port) {
    if (!started_) return;
    for (uint8_t budget = 0; budget < 32 && port.available(); ++budget) {
      int c = port.read();
      if (c < 0) return;
      if (c == '\n') {
        if (validQuery()) {
          line_[11] = '\0';
          port.print("S1 ");
          port.print(line_ + 3);
          port.print(' ');
          port.println(stable_);
        }
        used_ = 0;
      } else if (used_ < sizeof(line_)) {
        line_[used_++] = static_cast<char>(c);
      }
    }
  }

 private:
  bool validQuery() const {
    // Q1, a space, exactly 8 lower-case hex digits, optional CR, then LF.
    // Once full (including any embedded NUL), discard through the next LF.
    if (used_ != 11 && !(used_ == 12 && line_[11] == '\r')) return false;
    if (memcmp(line_, "Q1 ", 3) != 0) return false;
    for (uint8_t i = 3; i < 11; ++i) {
      const char c = line_[i];
      if (!(c >= '0' && c <= '9') && !(c >= 'a' && c <= 'f')) return false;
    }
    return true;
  }

  bool started_ = false;
  uint8_t candidate_ = 0, stable_ = 0, used_ = 0;
  uint32_t since_[6]{};
  char line_[13]{};
};
}  // namespace datv
