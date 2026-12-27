// Roof unit: wake, measure, send to the home unit, sleep.
#include <Arduino.h>
#include <Preferences.h>
#include <WiFi.h>
#include <esp_idf_version.h>
#include <esp_now.h>
#include <esp_wifi.h>

#include "config.h"
#include "ds18b20.h"
#include "message.h"

// These survive deep sleep, but not a flat battery.
RTC_DATA_ATTR uint32_t wakeCount = 0;
RTC_DATA_ATTR uint8_t lastChannel = 1;

// These are kept in flash.
static uint8_t homeMac[6] = {};
static bool paired = false;
static uint16_t minutes = DEFAULT_MINUTES;

static volatile bool sendDone = false;
static volatile bool sendOk = false;
static volatile bool gotReply = false;
static uint8_t replyMac[6];
static uint16_t replyMinutes = 0;

static const uint8_t EVERYONE[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};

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

static void onReceive(const esp_now_recv_info_t *info, const uint8_t *data, int length) {
  ReplyMessage reply;
  if (gotReply || length != sizeof(reply)) return;
  memcpy(&reply, data, sizeof(reply));
  if (reply.magic != MAGIC_REPLY) return;
  if (paired && memcmp(info->src_addr, homeMac, 6) != 0) return;
  memcpy(replyMac, info->src_addr, 6);
  replyMinutes = reply.minutes;
  gotReply = true;
}

static void loadSettings() {
  Preferences store;
  store.begin("roof", true);
  paired = store.getBytes("home", homeMac, 6) == 6;
  minutes = constrain(store.getUShort("minutes", DEFAULT_MINUTES), MIN_MINUTES, MAX_MINUTES);
  store.end();
}

// Remember who answered and the interval they asked for. Writes flash only on a change.
static void acceptReply() {
  const uint16_t wanted = constrain(replyMinutes, MIN_MINUTES, MAX_MINUTES);
  const bool newHome = !paired || memcmp(replyMac, homeMac, 6) != 0;
  if (!newHome && wanted == minutes) return;
  memcpy(homeMac, replyMac, 6);
  paired = true;
  minutes = wanted;
  Preferences store;
  store.begin("roof", false);
  store.putBytes("home", homeMac, 6);
  store.putUShort("minutes", minutes);
  store.end();
}

static bool addPeer(const uint8_t *mac) {
  if (esp_now_is_peer_exist(mac)) return true;
  esp_now_peer_info_t peer = {};
  memcpy(peer.peer_addr, mac, 6);
  peer.channel = 0;  // use whatever channel is set
  peer.ifidx = WIFI_IF_STA;
  return esp_now_add_peer(&peer) == ESP_OK;
}

static bool startRadio() {
  WiFi.mode(WIFI_STA);
  WiFi.setBandMode(WIFI_BAND_MODE_2G_ONLY);  // never transmit on 5 GHz outdoors
  if (esp_now_init() != ESP_OK) return false;
  esp_now_register_send_cb(onSent);
  esp_now_register_recv_cb(onReceive);
  return addPeer(EVERYONE);
}

static bool sendOnChannel(uint8_t channel, const uint8_t *mac, const void *data, size_t length) {
  if (esp_wifi_set_channel(channel, WIFI_SECOND_CHAN_NONE) != ESP_OK) return false;
  sendDone = false;
  sendOk = false;
  if (esp_now_send(mac, (const uint8_t *)data, length) != ESP_OK) return false;
  const uint32_t start = millis();
  while (!sendDone && millis() - start < 60) delay(1);
  return sendDone && sendOk;
}

static bool waitForReply(uint32_t ms) {
  const uint32_t start = millis();
  while (!gotReply && millis() - start < ms) delay(1);
  if (!gotReply) return false;
  acceptReply();
  return true;
}

// Calls out on every channel until a home unit in pairing mode answers.
static bool findHome(uint32_t ms) {
  Serial.println("Looking for a home unit");
  const uint32_t start = millis();
  const HelloMessage hello = {MAGIC_HELLO};
  paired = false;  // accept an answer from any home unit
  gotReply = false;
  while (millis() - start < ms) {
    for (uint8_t channel = 1; channel <= 13; channel++) {
      sendOnChannel(channel, EVERYONE, &hello, sizeof(hello));
      if (waitForReply(80)) {
        lastChannel = channel;
        Serial.println("Paired");
        return true;
      }
    }
  }
  loadSettings();  // nobody answered: go back to the home unit we knew, if any
  return false;
}

static bool sendReading(const BoilerMessage &message) {
  if (!paired || !addPeer(homeMac)) return false;
  gotReply = false;
  // The home unit sits on the router's channel. Try the last one that worked...
  for (int i = 0; i < 3; i++) {
    if (sendOnChannel(lastChannel, homeMac, &message, sizeof(message))) return true;
  }
  // ...then look for it, in case the router moved.
  for (uint8_t channel = 1; channel <= 13; channel++) {
    for (int i = 0; i < 2; i++) {
      if (sendOnChannel(channel, homeMac, &message, sizeof(message))) {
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
  const bool afterReset = esp_reset_reason() != ESP_RST_DEEPSLEEP;
  wakeCount++;
  loadSettings();

  BoilerMessage message = {};
  message.magic = MAGIC_READING;
  message.count = wakeCount;
  message.batteryMv = readBatteryMv();

  // Skipped after a reset: with no battery fitted, on USB, this reading can be meaningless.
  const bool startedByHand = afterReset && esp_reset_reason() != ESP_RST_BROWNOUT;
  if (!startedByHand && message.batteryMv != 0 && message.batteryMv < BATTERY_LOW_MV) {
    Serial.printf("Battery low (%u mV): sleeping for an hour\n", message.batteryMv);
    sleepFor(60);
  }

  float celsius = 0;
  message.sensorOk = readBoiler(celsius) ? 1 : 0;
  message.centiDegrees = (int16_t)lroundf(celsius * 100.0f);

  bool sent = false;
  if (startRadio()) {
    sent = sendReading(message);
    const bool answered = sent && waitForReply(200);
    // No home unit yet, or a reset with no answer: spend up to a minute pairing.
    // Later wake-ups try only briefly, to save the battery.
    if (!paired || (afterReset && !answered)) {
      if (findHome(afterReset ? 60000 : 3000)) {
        sent = sendReading(message);
        if (sent) waitForReply(200);
      }
    }
  }
  Serial.printf("#%lu  %.2f C  sensor %s  battery %u mV  %s  next in %u min\n",
                (unsigned long)wakeCount, celsius, message.sensorOk ? "ok" : "FAULT",
                message.batteryMv, sent ? "sent" : "NOT RECEIVED", minutes);

  if (afterReset) delay(15000);  // stay awake after a reset so you can upload again
  sleepFor(minutes);
}

void loop() {}
