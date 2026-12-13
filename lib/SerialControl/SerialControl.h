#pragma once

#include <AtemProtocol.h>

namespace datv {

// One parser per local operator port, shared by the ESP32 and Mint service.
// The caller owns serial I/O and the existing automation pause/reconnect policy.
class SerialControl {
 public:
  using Pause = void (*)(void*, uint32_t);
  // Returns a complete reply (without line ending), or nullptr for partial input.
  const char* feed(uint8_t byte, uint32_t now, atem::Session& session,
                   bool automatic, Pause pause, void* context);
  void reset();
  const char* lastLine() const { return line_; }

 private:
  char line_[48]{};
  char status_[100]{};
  size_t length_ = 0;
  bool discard_ = false;
  uint32_t lastByte_ = 0;
  uint32_t generation_ = 0;
  const char* execute(uint32_t now, atem::Session& session,
                      bool automatic, Pause pause, void* context);
};

}  // namespace datv
