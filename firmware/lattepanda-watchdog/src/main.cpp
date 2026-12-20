#include <Arduino.h>
#include <avr/wdt.h>
#include "Permit.h"

// Active HIGH into an externally pulled-down driver. Never drive a coil directly.
constexpr uint8_t permitPin = 10;
Permit permit;
char line[14];
uint8_t used = 0;
bool dropping = false;

// Clear a watchdog reset early on the ATmega32U4 (requires a compatible bootloader).
void clearReset() __attribute__((naked, used, section(".init3")));
void clearReset() {
  MCUSR = 0;
  wdt_disable();
}

void setup() {
  digitalWrite(permitPin, LOW);
  pinMode(permitPin, OUTPUT);
  Serial.begin(115200);
  wdt_enable(WDTO_1S);
}

void loop() {
  wdt_reset();
  permit.tick(millis());
  digitalWrite(permitPin, permit.enabled() ? HIGH : LOW);
  for (uint8_t budget = 0; budget < 32 && Serial.available(); ++budget) {
    char c = Serial.read();
    if (c == '\n') {
      const bool ok = !dropping && permit.frame(line, used, millis());
      digitalWrite(permitPin, permit.enabled() ? HIGH : LOW);
      if (ok) {
        line[0] = 'W'; // acknowledge only after applying the requested state
        line[13] = '\n';
        if (Serial.write(reinterpret_cast<const uint8_t*>(line), sizeof(line)) != sizeof(line)) {
          permit.fault();
          digitalWrite(permitPin, LOW);
        }
      }
      used = 0;
      dropping = false;
    } else if (used < 13 && !dropping) {
      line[used++] = c;
    } else {
      permit.fault();
      digitalWrite(permitPin, LOW);
      dropping = true;
    }
  }
}
