#pragma once
#include <Arduino.h>
#include <Wire.h>
#include "TxGuard.h"

// Only this task accesses the TCA9554. No I2C from a timer ISR or web handler.
// OUT1 is P0. Other output latches and directions must be preserved.
class StationOutput {
 public:
  struct Status {
    bool available = false, applied = false, released = false;
    datv::TxGuard guard;
    bool canArm() const { return available && released && !guard.armed && !applied; }
  };

  void begin() {
    if (!Wire.begin(42, 41, 100000)) return;
    Wire.setTimeOut(15);
    busReady_ = true;
    state_.available = state_.released = releasePin();
    if (!state_.released) state_.guard.stop(true);
  }
  void supervise() {
    // Retry release even if the expander missed the first transaction at boot.
    if (busReady_ && xTaskCreate(run, "ptt-guard", 4096, this, 4, nullptr) != pdPASS)
      state_.available = false;
  }
  Status status() {
    portENTER_CRITICAL(&mux_);
    auto result = state_;
    portEXIT_CRITICAL(&mux_);
    return result;
  }
  bool arm(bool activeHigh) {
    portENTER_CRITICAL(&mux_);
    const bool ready = state_.canArm();
    if (ready) {
      // No new arm (or polarity change) until the task verifies input mode.
      state_.released = false;
      high_ = activeHigh;
      state_.guard.arm(millis());
    }
    portEXIT_CRITICAL(&mux_);
    return ready;
  }
  void stop(bool failed = false) {
    portENTER_CRITICAL(&mux_);
    state_.guard.stop(failed);
    portEXIT_CRITICAL(&mux_);
  }
  void renew(uint32_t sampledAt, bool demand, uint32_t idleLeft) {
    portENTER_CRITICAL(&mux_);
    // Use the same clock sample as the routing decision. Network I/O between
    // selection and renewal cannot extend an idle deadline or revive a lease.
    state_.guard.check(millis());
    state_.guard.renew(sampledAt, demand, idleLeft);
    state_.guard.check(millis());
    portEXIT_CRITICAL(&mux_);
  }

 private:
  static constexpr uint8_t address = 0x20;
  portMUX_TYPE mux_ = portMUX_INITIALIZER_UNLOCKED;
  Status state_;
  bool high_ = false, busReady_ = false;
  static bool readReg(uint8_t reg, uint8_t& value) {
    Wire.beginTransmission(address);
    Wire.write(reg);
    if (Wire.endTransmission(false) || Wire.requestFrom(address, size_t(1)) != 1) return false;
    const int byteRead = Wire.read();
    if (byteRead < 0) return false;
    value = static_cast<uint8_t>(byteRead);
    return true;
  }
  bool stillArmed() {
    portENTER_CRITICAL(&mux_);
    state_.guard.check(millis());
    const bool armed = state_.guard.armed;
    portEXIT_CRITICAL(&mux_);
    return armed;
  }
  bool setBit(uint8_t reg, bool bit, bool requireArm) {
    uint8_t value;
    if (!readReg(reg, value)) return false;
    if ((value & 1) == bit) return true;
    // The other core can cancel the request during a blocking I2C read.
    // Skipping a cancelled write is normal. The task releases P0 below.
    if (requireArm && !stillArmed()) return true;
    Wire.beginTransmission(address);
    Wire.write(reg);
    Wire.write(static_cast<uint8_t>((value & 0xfe) | bit));
    return !Wire.endTransmission() && readReg(reg, value) && (value & 1) == bit;
  }
  // External interface must be OFF in input mode, including the weak pull-up.
  bool releasePin() { return setBit(3, true, false); }
  static void run(void* context) {
    auto& self = *static_cast<StationOutput*>(context);
    bool driving = false;
    for (;;) {
      portENTER_CRITICAL(&self.mux_);
      auto& state = self.state_;
      state.guard.check(millis());
      const bool armed = state.guard.armed;
      const bool request = state.guard.requested;
      const bool high = self.high_;
      const bool prior = state.applied;
      portEXIT_CRITICAL(&self.mux_);

      // A changed latch/direction while driving is a fault, not permission
      // to re-key the output after an expander reset.
      uint8_t dir = 0, latch = 0;
      bool ok = true;
      if (armed && driving) {
        ok = readReg(3, dir) && !(dir & 1) && readReg(1, latch) &&
             (latch & 1) == (prior == high);
        if (ok && request != prior) ok = self.setBit(1, request == high, true);
      } else if (armed) {
        // Preload before enabling the driver. Never enable an unexpected output.
        ok = readReg(3, dir) && (dir & 1) && self.setBit(1, request == high, true) &&
             self.setBit(3, false, true);
      }
      // Recheck after I2C as well. Do not wait another task period to release
      // an output if Pause or the deadline arrived during a transaction.
      driving = ok && armed && self.stillArmed();
      const bool released = !driving && self.releasePin();

      portENTER_CRITICAL(&self.mux_);
      ok = ok && (driving || released);
      if (!ok) state.guard.stop(true);
      state.available = ok;
      state.released = released && !state.guard.armed;
      state.applied = driving && request;
      portEXIT_CRITICAL(&self.mux_);
      vTaskDelay(pdMS_TO_TICKS(20));
    }
  }
};
