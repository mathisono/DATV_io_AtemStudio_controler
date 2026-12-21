#pragma once
// Single-threaded test clock. Run the real task until the scenario ends.
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <functional>

inline uint32_t tickMs;
inline uint32_t millis() { return tickMs; }
using portMUX_TYPE = bool;
constexpr bool portMUX_INITIALIZER_UNLOCKED = false;
inline void portENTER_CRITICAL(bool* lock) { assert(!*lock); *lock = true; }
inline void portEXIT_CRITICAL(bool* lock) { assert(*lock); *lock = false; }
constexpr int pdPASS = 1;
inline std::function<void()> task, onDelay;
inline int xTaskCreate(void (*run)(void*), const char*, unsigned, void* context, int, void*) {
  task = [=] { run(context); };
  return pdPASS;
}
constexpr int pdMS_TO_TICKS(int ms) { return ms; }
inline void vTaskDelay(int ticks) { assert(ticks == 20); tickMs += ticks; onDelay(); }
