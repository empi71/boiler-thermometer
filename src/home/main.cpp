// Home unit: receives readings and shows them on the screen and a web page.
#include <Arduino.h>
#include <ESPmDNS.h>
#include <WebServer.h>
#include <WiFi.h>
#include <esp_now.h>

#include "config.h"
#include "display.h"
#include "message.h"

static WebServer server(80);
static Display display;
static portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
static BoilerMessage incoming;
static volatile bool haveIncoming = false;

static BoilerMessage latest = {};
static uint32_t latestAt = 0;
static bool haveLatest = false;

static void onReceive(const esp_now_recv_info_t *, const uint8_t *data, int length) {
  if (length != sizeof(BoilerMessage)) return;
  BoilerMessage m;
  memcpy(&m, data, sizeof(m));
  if (m.magic != MESSAGE_MAGIC) return;
  portENTER_CRITICAL(&lock);
  incoming = m;
  haveIncoming = true;
  portEXIT_CRITICAL(&lock);
}

static bool isStale() {
  return !haveLatest || millis() - latestAt > MEASURE_EVERY_MINUTES * 3UL * 60000UL;
}

// Google Home (next phase) plugs in here.
static void showReading(const BoilerMessage &m) {
  Serial.printf("#%lu  %.2f C  sensor %s  battery %u mV\n", (unsigned long)m.count,
                m.centiDegrees / 100.0, m.sensorOk ? "ok" : "FAULT", m.batteryMv);
}

static void updateScreen() {
  char big[16] = "--";
  char small[24] = "Waiting for roof";
  if (haveLatest) {
    const unsigned long minutes = (millis() - latestAt) / 60000UL;
    if (!latest.sensorOk) {
      snprintf(small, sizeof(small), "Probe fault");
    } else if (isStale()) {  // never show an old temperature as if it were current
      snprintf(small, sizeof(small), "No signal %lu min", minutes);
    } else {
      snprintf(big, sizeof(big), "%.1f°", latest.centiDegrees / 100.0);
      snprintf(small, sizeof(small), "%lu min ago", minutes);
    }
  }
  display.show(big, small);
}

static void handlePage() {
  String big = "--";
  String note = "Waiting for the roof unit";
  if (haveLatest) {
    if (latest.sensorOk) big = String(latest.centiDegrees / 100.0, 1) + " &deg;C";
    note = latest.sensorOk ? "" : "Probe fault. ";
    if (isStale()) note += "OLD READING. ";
    note += String((millis() - latestAt) / 60000UL) + " min ago";
    if (latest.batteryMv) note += ", battery " + String(latest.batteryMv / 1000.0, 2) + " V";
  }
  server.send(200, "text/html",
              "<!doctype html><meta name=viewport content='width=device-width'>"
              "<meta http-equiv=refresh content=30><title>Boiler</title>"
              "<body style='font-family:sans-serif;text-align:center;padding-top:20vh'>"
              "<div style='font-size:20vw'>" + big + "</div><p>" + note + "</p>");
}

void setup() {
  Serial.begin(115200);
  delay(2000);
  if (!display.begin()) Serial.println("No screen found");
  display.show("--", "Joining Wi-Fi");
  WiFi.mode(WIFI_STA);
  WiFi.setBandMode(WIFI_BAND_MODE_2G_ONLY);  // the roof unit only uses 2.4 GHz
  WiFi.setSleep(false);  // otherwise the radio naps and misses messages
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }

  uint8_t mac[6];
  WiFi.macAddress(mac);
  Serial.println("\nPut this line in include/config.h, then flash the roof unit:");
  Serial.printf("constexpr uint8_t HOME_MAC[6] = {0x%02X, 0x%02X, 0x%02X, 0x%02X, 0x%02X, 0x%02X};\n",
                mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);

  if (esp_now_init() != ESP_OK) {
    Serial.println("Radio failed to start, restarting");
    delay(1000);
    ESP.restart();
  }
  esp_now_register_recv_cb(onReceive);

  MDNS.begin("boiler");
  server.on("/", handlePage);
  server.begin();
  Serial.printf("Open http://boiler.local or http://%s\n", WiFi.localIP().toString().c_str());
}

void loop() {
  server.handleClient();
  BoilerMessage m;
  bool fresh = false;
  portENTER_CRITICAL(&lock);
  if (haveIncoming) {
    m = incoming;
    haveIncoming = false;
    fresh = true;
  }
  portEXIT_CRITICAL(&lock);
  if (fresh) {
    latest = m;
    latestAt = millis();
    haveLatest = true;
    showReading(m);
  }
  static uint32_t drawnAt = 0;
  if (fresh || millis() - drawnAt > 10000) {
    drawnAt = millis();
    updateScreen();
  }
  delay(5);
}
