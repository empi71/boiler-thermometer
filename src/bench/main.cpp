// Breadboard test: shows the probe's temperature every 2 seconds, over USB and on the
// screen if one is connected. No radio, no sleep.
#include <Arduino.h>

#include "../roof/ds18b20.h"
#include "config.h"
#include "display.h"

static Ds18b20 probe(PIN_SENSOR_DATA);
static Display display;
static bool haveScreen = false;

void setup() {
  Serial.begin(115200);
  pinMode(PIN_SENSOR_POWER, OUTPUT);
  digitalWrite(PIN_SENSOR_POWER, HIGH);
  delay(100);
  probe.begin();
  haveScreen = display.begin();
}

void loop() {
  float celsius = 0;
  if (probe.read(celsius)) {
    Serial.printf("%.2f C   screen: %s\n", celsius, haveScreen ? "yes" : "not found");
    char text[16];
    snprintf(text, sizeof(text), "%.1f°", celsius);
    display.show(text, "Probe test");
  } else {
    Serial.println("No probe found: check the resistor and the three wires");
    display.show("--", "No probe found");
  }
  delay(1200);
}
