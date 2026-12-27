#pragma once
#include <Arduino.h>
#include <driver/uart.h>
#include <AtemClient.h>
#include "BoardProfile.h"
#include "Gvg100.h"

// The ESP32-S3 GPIO matrix routes UART2 away from both UART0 boot messages
// (TXD0) and the Waveshare transceiver already on UART1. No RTS/DE on RS-422.
class RemotePort {
 public:
  uint32_t now() const { return millis(); }
  bool openAndSelect() {
    close();
    uart_config_t cfg{};
    cfg.baud_rate = 19200;
    cfg.data_bits = UART_DATA_8_BITS;
    cfg.parity = UART_PARITY_DISABLE;
    cfg.stop_bits = UART_STOP_BITS_1;
    cfg.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;
    cfg.source_clk = UART_SCLK_DEFAULT;
    if (uart_driver_install(port, 256, 0, 16, &events_, 0) != ESP_OK) return false;
    installed_ = true;
    if (uart_param_config(port, &cfg) != ESP_OK ||
        uart_set_pin(port, board::remoteTx, board::remoteRx, UART_PIN_NO_CHANGE,
                     UART_PIN_NO_CHANGE) != ESP_OK ||
        uart_set_rx_timeout(port, 2) != ESP_OK || uart_flush_input(port) != ESP_OK) return false;
    // One zero byte at half rate in 8N1 = 18 GVG SPACE bits (start + 8
    // zeroes) then 2 MARK bits. Hardware times the low pulse, even under load.
    const uint8_t zero = 0;
    if (uart_write_bytes(port, &zero, 1) != 1 ||
        uart_wait_tx_done(port, pdMS_TO_TICKS(12)) != ESP_OK ||
        uart_set_baudrate(port, 38400) != ESP_OK ||
        uart_set_parity(port, UART_PARITY_ODD) != ESP_OK) return false;
    const uint8_t address = 0x30;
    uint8_t ack = 0;
    return transfer(&address, 1, &ack, 1) && ack == 0x84;
  }

  bool transfer(const uint8_t* data, size_t n, uint8_t* bytes, size_t expected) {
    if (!clean() || uart_write_bytes(port, data, n) != int(n)) return false;
    // A single bounded wait for the entire reply. The next read is a new
    // loop pass so GPIO sampling and OUT1 supervision continue between reads.
    return uart_read_bytes(port, bytes, expected, pdMS_TO_TICKS(45)) == int(expected) && clean();
  }
  void close() {
    if (!installed_) return;
    uart_driver_delete(port);
    installed_ = false;
    events_ = nullptr;
    pinMode(board::remoteTx, INPUT_PULLUP);
    pinMode(board::remoteRx, INPUT);
  }
 private:
  static constexpr uart_port_t port = UART_NUM_2;
  bool installed_ = false;
  QueueHandle_t events_ = nullptr;
  bool clean() {
    if (!installed_ || !events_) return false;
    uart_event_t event;
    while (xQueueReceive(events_, &event, 0) == pdTRUE)
      if (event.type != UART_DATA) return false;
    size_t waiting = 0;
    return uart_get_buffered_data_len(port, &waiting) == ESP_OK && waiting == 0;
  }
};

// Hybrid has two owners. GVG exclusively owns the program/preview buses
// and station ID. UDP supplies an independent session for the upstream keys.
// UDP traffic, loss and acknowledgments never enter the GVG pending count.
class S3Switcher {
 public:
  void disconnect() {
    udp_.disconnect();
    remote_.disconnect();
    hybrid_ = serial_ = false;
  }
  void beginRemote(bool hybrid = false) {
    disconnect();
    serial_ = true;
    hybrid_ = hybrid;
    remote_.begin();
  }
  bool begin(IPAddress ip) { return !serial_ && udp_.begin(ip); }
  bool beginKeys(IPAddress ip) { return hybrid_ && udp_.begin(ip); }
  void stopKeys() { if (hybrid_) udp_.disconnect(); }
  void tick() {
    if (serial_) remote_.tick();
    if (!serial_ || hybrid_) udp_.tick();
  }
  atem::Upstream& keys() { return udp_.keys(); }
  bool connected() const { return serial_ ? remote_.connected() : udp_.connected(); }
  const AtemState& state() const { return serial_ ? remote_.state() : udp_.state(); }
  const AtemStats& stats() const { return serial_ ? remote_.stats() : udp_.stats(); }
  const char* errorText() const { return serial_ ? remote_.errorText() : udp_.errorText(); }
  const char* statusText() const { return serial_ ? remote_.statusText() : udp_.statusText(); }
  size_t pendingCommands() const { return serial_ ? remote_.pendingCommands() : udp_.pendingCommands(); }
  bool setProgram(uint16_t s) { return serial_ ? remote_.setProgram(s) : udp_.setProgram(s); }
  bool setPreview(uint16_t s) { return serial_ ? remote_.setPreview(s) : udp_.setPreview(s); }
  // DSK 2 is available only over Ethernet. DSK 1 always stays on the primary.
  bool setDsk(uint8_t k, bool on) {
    return serial_ && !(hybrid_ && k == 1) ? remote_.setDsk(k,on) : udp_.setDsk(k,on);
  }
  const DownstreamKeyState& dskState(unsigned i) const {
    return hybrid_ && i == 1 ? udp_.state().dsk[i] : state().dsk[i];
  }
  bool autoDsk(uint8_t k) { return serial_ && !(hybrid_ && k == 1) ? remote_.autoDsk(k) : udp_.autoDsk(k); }
  bool mixTo(uint16_t s) { return !serial_ && udp_.mixTo(s); }
  bool stationClip(bool play) { return !serial_ && udp_.stationClip(play); }
  bool cut() { return !serial_ && udp_.cut(); }
  bool autoTransition() { return !serial_ && udp_.autoTransition(); }
  bool fadeToBlack() { return !serial_ && udp_.fadeToBlack(); }
  const atem::Production& production() const { return udp_.production(); }
  atem::Result adjust(const char* name, uint16_t target, int32_t value) {
    return serial_ && !hybrid_ ? atem::Result::Invalid : udp_.adjust(name, target, value);
  }
 private:
  RemotePort wire_;
  datv::Gvg100<RemotePort> remote_{wire_};
  AtemClient udp_;
  bool serial_ = false, hybrid_ = false;
};
