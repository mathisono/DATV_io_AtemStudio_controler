#pragma once
#include <AtemProtocol.h>
#include <stdint.h>
#include <string.h>

namespace datv {
// Direct REMOTE transport. Port owns the UART. One bounded transaction per
// poll step, no command queue, no optimistic tally and no replay on reconnect.
template<class Port>
class Gvg100 {
 public:
  explicit Gvg100(Port& wire) : wire_(wire) {}
  static constexpr uint16_t maxSource = 8;
  static constexpr uint32_t freshnessMs = 350;
  bool connected() const {
    return selected_ && state_.programValid && wire_.now() - state_.lastRxMs < freshnessMs;
  }
  const AtemState& state() const { return state_; }
  const AtemStats& stats() const { return stats_; }
  const char* errorText() const { return error_; }
  const char* statusText() const { return connected() ? "GVG100" : "Waiting for REMOTE"; }
  size_t pendingCommands() const { return pending_ != 0; }

  void begin() {
    disconnect();
    enabled_ = true;
    retryAt_ = wire_.now();
    error_ = "Waiting for GVG100 address 30h";
  }
  void disconnect() {
    wire_.close();
    enabled_ = selected_ = false;
    phase_ = pending_ = 0;
    state_ = scan_ = {};
    error_ = "RS-422 stopped";
  }

  void tick() {
    if (!enabled_) return;
    const uint32_t now = wire_.now();
    if (!selected_) {
      if (int32_t(now - retryAt_) < 0) return;
      ++stats_.connectionAttempts;
      if (!wire_.openAndSelect()) return fail("No GVG100 address ACK. Check GVG, cable and UART.");
      selected_ = true;
      ++generation_;
      scanAt_ = wire_.now();
      error_ = "Reading Program, Preview and key lamps";
      return;
    }
    if (state_.programValid && !connected()) return fail("Stale GVG100 feedback");
    if (int32_t(now - scanAt_) < 0) return;
    if (!phase_) {
      scan_ = {};
      scanStart_ = now;
    }
    // Complete all six reads before publishing a coherent snapshot.
    static constexpr uint8_t lamp[] = {0, 0, 0x0b, 0x0d, 0x0c, 0x1e};
    const uint8_t op = phase_ == 0 ? 0x41 : phase_ == 1 ? 0x42 : 0x46;
    const uint8_t request[] = {uint8_t(phase_ < 2 ? 2 : 3), 1, op, lamp[phase_]};
    uint8_t reply[4]{};
    if (!wire_.transfer(request, request[0]+1, reply, sizeof(reply)))
      return fail("GVG100 read timeout or UART error");
    if (reply[0] != 3 || reply[1] != 1)
      return fail("Invalid GVG100 length or M/E");
    auto& key = scan_.dsk[0];
    if (phase_ < 2) {
      if (reply[2] != (op | 0x80) || reply[3] > maxSource)
        return fail("Unrecognized GVG100 bus or source. Check Black or inputs 1-8.");
      if (!phase_) scan_.program = reply[3];
      else scan_.preview = reply[3];
    } else {
      if ((reply[2] != 0xc6 && reply[2] != 0xc7) || reply[3] != lamp[phase_])
        return fail("Invalid GVG100 lamp feedback");
      const bool lit = reply[2] == 0xc6;
      if (phase_ == 2) scan_.inTransition = lit;
      if (phase_ == 3) key.onAir = lit;
      if (phase_ == 4) key.transitioning = lit;
      if (phase_ == 5) key.tied = lit;
    }
    ++stats_.rxPackets;
    const uint32_t done = wire_.now();
    if (done - scanStart_ >= 180 || (state_.programValid && !connected()))
      return fail("GVG100 feedback cycle too slow");
    if (++phase_ < 6) return;
    phase_ = 0;
    scanAt_ = scanStart_ + 80;
    scan_.programValid = scan_.previewValid = scan_.transitionValid = true;
    key.valid = key.tieValid = true;
    scan_.connectionGeneration = generation_;
    scan_.lastRxMs = scanStart_; // age of the oldest measurement
    strcpy(scan_.product, "ATEM REMOTE / GVG100");
    state_ = scan_;
    error_ = "";
    if (pending_) {
      const bool bus = pending_ == 0xc1 || pending_ == 0xc2;
      const bool confirmed = bus ? (pending_ == 0xc1 ? state_.program : state_.preview) == target_
                                 : !key.transitioning && key.onAir == bool(target_);
      if (confirmed) { pending_ = 0; ++stats_.acknowledgedCommands; }
      else if (done - sentAt_ >= (bus ? 1500u : 15000u))
        fail("GVG100 tally unconfirmed. Verify the panel before resuming.");
    }
  }

  bool setProgram(uint16_t source) { return bus(0xc1, source); }
  bool setPreview(uint16_t source) { return bus(0xc2, source); }
  bool setDsk(uint8_t key, bool on) {
    return key == 0 && keyReady() && send(on ? 0xc6 : 0xc7, 0x0d, on);
  }
  bool autoDsk(uint8_t key) {
    return key == 0 && keyReady() && send(0xfb, 0x0c, !state_.dsk[0].onAir);
  }

 private:
  Port& wire_;
  bool selected_ = false, enabled_ = false;
  uint32_t retryAt_ = 0, generation_ = 0, scanAt_ = 0, scanStart_ = 0, sentAt_ = 0;
  uint8_t phase_ = 0, pending_ = 0, target_ = 0;
  AtemState state_{}, scan_{};
  AtemStats stats_{};
  const char* error_ = "RS-422 stopped";

  bool keyReady() const {
    const auto& k = state_.dsk[0];
    return k.valid && k.tieValid && !k.tied && !k.transitioning;
  }
  bool bus(uint8_t opcode, uint16_t source) {
    return source <= maxSource && send(opcode, uint8_t(source), uint8_t(source));
  }
  bool send(uint8_t opcode, uint8_t arg, uint8_t expected) {
    if (!connected() || pending_ || state_.inTransition) return false;
    const uint8_t data[] = {3, 1, opcode, arg};
    uint8_t reply[2]{};
    ++stats_.txPackets;
    if (!wire_.transfer(data, sizeof(data), reply, sizeof(reply)) ||
        reply[0] != 1 || (reply[1] & 0xf8) != 0x80 || !connected()) {
      fail("GVG100 write uncertain. Check Program and DSK 1.");
      return false;
    }
    pending_ = opcode;
    target_ = expected;
    sentAt_ = wire_.now();
    // Discard any pre-command partial snapshot and allow a video field to pass.
    phase_ = 0;
    scanAt_ = sentAt_ + 35;
    return true;
  }
  void fail(const char* why) {
    if (pending_) ++stats_.droppedCommands;
    ++stats_.sendErrors;
    disconnect();
    error_ = why;
    enabled_ = true;
    retryAt_ = wire_.now() + 1500;
  }
};
} // namespace datv
