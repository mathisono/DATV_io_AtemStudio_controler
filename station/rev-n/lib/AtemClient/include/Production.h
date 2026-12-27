#pragma once

#include <stddef.h>
#include <stdint.h>

namespace atem {

// All ATEM commands have a four-byte ID and a word-aligned payload.
// The largest write we implement is the 64-byte upstream DVE command.
struct Command {
  const char* name;
  uint8_t data[64];
  uint8_t size = 4;
};

enum class Result : uint8_t { Invalid, Unavailable, Accepted };

// Values are grouped by control, in operator order. Unknown entries are
// never inferred from sent messages or carried across ATEM sessions.
class Production {
 public:
  static constexpr int32_t unknown = INT32_MIN;
  static constexpr size_t capacity = 320;
  using Visitor = void (*)(void*, const char*, const int32_t*, size_t);
  Production() { reset(); }
  int32_t value(const char* control, unsigned target = 1) const;
  bool nativeIdle() const { return running_ == 0 && recording_ == 0; }
  bool nativeActive() const { return running_ > 0 || recording_ > 0; }
  uint32_t nativeReports(bool recording) const { return nativeReports_[recording ? 1 : 0]; }
  int32_t slotCount() const { return macroCount_; }
  const char* slotName(unsigned slot) const { return slot && slot <= 100 ? names_[slot-1] : ""; }
  static bool isUpstream(const char* control);
  void reset();
  void receive(const uint8_t* id, const uint8_t* data, size_t size, uint32_t version);
  void visit(Visitor visitor, void* context) const;
  Result encode(const char* control, uint16_t target, int32_t value,
                uint32_t version, Command& out) const;

 private:
  int32_t values_[capacity];
  int32_t media_[2], pool_[2], macroCount_, running_, waiting_, recording_;
  // 0 unreported, 1 empty, 2 recorded, 3 has unsupported operations.
  uint8_t macros_[100];
  char names_[100][33];
  uint32_t nativeReports_[2]{};
};

}  // namespace atem
