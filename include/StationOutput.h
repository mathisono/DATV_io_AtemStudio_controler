#pragma once
#include <Arduino.h>
#include <Wire.h>
#include "TxGuard.h"

// Only this task accesses the TCA9554. No I2C from a timer ISR or web handler.
// OUT1 is P0. Other output latches and directions must be preserved.
class StationOutput {
 public:
  struct Status {
    bool available = false, applied = false;
    datv::TxGuard guard;
  };

  void begin() {
    if (!Wire.begin(42, 41, 100000)) return;
    Wire.setTimeOut(15);
    if (!apply(false, false, false)) return; // release old latch even on USB reboot
    state_.available = true;
  }
  void supervise() {
    if (state_.available && xTaskCreate(run, "ptt-guard", 4096, this, 4, nullptr) != pdPASS)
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
    bool ready = state_.available && !state_.guard.armed && !state_.applied;
    if (ready) {
      high_ = activeHigh;
      state_.guard.arm(millis());
    }
    portEXIT_CRITICAL(&mux_);
    return ready;
  }
  void stop() {
    portENTER_CRITICAL(&mux_);
    state_.guard.stop();
    portEXIT_CRITICAL(&mux_);
  }
  void renew(bool demand, uint32_t idleLeft) {
    portENTER_CRITICAL(&mux_);
    state_.guard.renew(millis(), demand, idleLeft);
    portEXIT_CRITICAL(&mux_);
  }

 private:
  static constexpr uint8_t address = 0x20;
  portMUX_TYPE mux_ = portMUX_INITIALIZER_UNLOCKED;
  Status state_;
  bool high_ = false;
  static bool readReg(uint8_t reg, uint8_t& value) {
    Wire.beginTransmission(address);
    Wire.write(reg);
    if (Wire.endTransmission(false) || Wire.requestFrom(address, size_t(1)) != 1) return false;
    value = Wire.read();
    return true;
  }
  static bool setBit(uint8_t reg, bool bit) {
    uint8_t value;
    if (!readReg(reg, value)) return false;
    if ((value & 1) == bit) return true;
    Wire.beginTransmission(address);
    Wire.write(reg);
    Wire.write(static_cast<uint8_t>((value & 0xfe) | bit));
    return !Wire.endTransmission() && readReg(reg, value) && (value & 1) == bit;
  }
  static bool apply(bool armed, bool request, bool high) {
    // Disarmed: P0 is an input. The external interface must be OFF in this
    // state (including its weak pull-up). Preload before enabling the driver.
    if (!armed) return setBit(3, true);
    return setBit(1, request == high) && setBit(3, false);
  }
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
      bool ok = !driving || (readReg(3, dir) && !(dir & 1) &&
                              readReg(1, latch) && (latch & 1) == (prior == high));
      ok = ok && apply(armed, request, high);
      if (!ok) apply(false, false, false);
      driving = ok && armed;

      portENTER_CRITICAL(&self.mux_);
      if (!ok) state.guard.stop(true);
      state.available = ok;
      state.applied = ok && request;
      portEXIT_CRITICAL(&self.mux_);
      vTaskDelay(pdMS_TO_TICKS(20));
    }
  }
};
