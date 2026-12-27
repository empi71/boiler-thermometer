// Roof unit: wake, measure, send to the home unit, sleep.
#include <Arduino.h>
#include <WiFi.h>
#include <esp_idf_version.h>
#include <esp_now.h>
#include <esp_wifi.h>

#include "config.h"
#include "ds18b20.h"
#include "message.h"

// These survive deep sleep.
RTC_DATA_ATTR uint32_t wakeCount = 0;
RTC_DATA_ATTR uint8_t lastChannel = 1;

static volatile bool sendDone = false;
static volatile bool sendOk = false;

#if ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(5, 5, 0)
static void onSent(const esp_now_send_info_t *, esp_now_send_status_t status) {
#else
static void onSent(const uint8_t *, esp_now_send_status_t status) {
#endif
  sendOk = (status == ESP_NOW_SEND_SUCCESS);
  sendDone = true;
}

static void sleepFor(uint32_t minutes) {
  // Let go of the sensor pins so nothing draws current through them.
  pinMode(PIN_SENSOR_DATA, INPUT);
  pinMode(PIN_SENSOR_POWER, INPUT);
  Serial.flush();
  esp_sleep_enable_timer_wakeup((uint64_t)minutes * 60ULL * 1000000ULL);
  esp_deep_sleep_start();
}

static uint16_t readBatteryMv() {
  pinMode(BAT_VOLT_PIN_EN, OUTPUT);
  digitalWrite(BAT_VOLT_PIN_EN, HIGH);  // connect the board's own divider
  delay(10);
  uint32_t sum = 0;
  for (int i = 0; i < 16; i++) sum += analogReadMilliVolts(BAT_VOLT_PIN);
  digitalWrite(BAT_VOLT_PIN_EN, LOW);
  const uint32_t mv = (sum / 16) * 2;  // the divider halves the voltage
  return mv < 2000 ? 0 : (uint16_t)mv;
}

static bool readBoiler(float &celsius) {
  pinMode(PIN_SENSOR_POWER, OUTPUT);
  digitalWrite(PIN_SENSOR_POWER, HIGH);
  delay(20);

  Ds18b20 probe(PIN_SENSOR_DATA);
  probe.begin();

  for (int attempt = 0; attempt < 3; attempt++) {
    float t = 0;
    if (!probe.read(t) || t < -55.0f || t > 125.0f) continue;
    // 85.00 is also what the sensor shows before its first measurement,
    // so take it only if a second measurement agrees.
    if (t == 85.0f && attempt == 0) continue;
    celsius = t;
    return true;
  }
  return false;
}

static bool sendOnChannel(uint8_t channel, const BoilerMessage &message) {
  if (esp_wifi_set_channel(channel, WIFI_SECOND_CHAN_NONE) != ESP_OK) return false;
  sendDone = false;
  sendOk = false;
  if (esp_now_send(HOME_MAC, (const uint8_t *)&message, sizeof(message)) != ESP_OK) return false;
  const uint32_t start = millis();
  while (!sendDone && millis() - start < 60) delay(1);
  return sendDone && sendOk;
}

static bool sendMessage(const BoilerMessage &message) {
  WiFi.mode(WIFI_STA);
  WiFi.setBandMode(WIFI_BAND_MODE_2G_ONLY);  // never transmit on 5 GHz outdoors
  if (esp_now_init() != ESP_OK) return false;
  esp_now_register_send_cb(onSent);

  esp_now_peer_info_t peer = {};
  memcpy(peer.peer_addr, HOME_MAC, 6);
  peer.channel = 0;  // use whatever channel is set
  peer.ifidx = WIFI_IF_STA;
  if (esp_now_add_peer(&peer) != ESP_OK) return false;

  // The home unit sits on the router's channel. Try the last one that worked...
  for (int i = 0; i < 3; i++) {
    if (sendOnChannel(lastChannel, message)) return true;
  }
  // ...then look for it, in case the router moved.
  for (uint8_t channel = 1; channel <= 13; channel++) {
    for (int i = 0; i < 2; i++) {
      if (sendOnChannel(channel, message)) {
        lastChannel = channel;
        return true;
      }
    }
  }
  return false;
}

void setup() {
  setCpuFrequencyMhz(80);  // the slowest speed that still runs the radio
  Serial.begin(115200);
  wakeCount++;

  BoilerMessage message = {};
  message.magic = MESSAGE_MAGIC;
  message.count = wakeCount;
  message.batteryMv = readBatteryMv();

  if (message.batteryMv != 0 && message.batteryMv < BATTERY_LOW_MV) sleepFor(60);

  float celsius = 0;
  message.sensorOk = readBoiler(celsius) ? 1 : 0;
  message.centiDegrees = (int16_t)lroundf(celsius * 100.0f);

  const bool sent = sendMessage(message);
  Serial.printf("#%lu  %.2f C  sensor %s  battery %u mV  %s\n", (unsigned long)wakeCount, celsius,
                message.sensorOk ? "ok" : "FAULT", message.batteryMv, sent ? "sent" : "NOT RECEIVED");

  if (wakeCount == 1) delay(15000);  // after a reset, stay awake so you can re-flash
  sleepFor(MEASURE_EVERY_MINUTES);
}

void loop() {}
