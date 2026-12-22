#include <Arduino.h>
#include "UsbContacts.h"

const uint8_t pins[] = {4, 5, 6, 7, 8, 9};
datv::UsbContacts contacts;

void setup() {
  for (uint8_t pin : pins) pinMode(pin, INPUT_PULLUP);
  Serial.begin(115200);  // Never wait for a monitor to open the USB CDC port.
}

void loop() {
  uint8_t raw = 0;
  for (uint8_t i = 0; i < 6; ++i) {
    if (digitalRead(pins[i]) == HIGH) raw |= 1u << i;
  }
  contacts.sample(raw, millis());
  contacts.serve(Serial);
}
