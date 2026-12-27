// Home unit: receives readings, shows them on the screen and a web page, and hosts its own
// setup page. Nothing personal is stored in this code.
#include <Arduino.h>
#include <DNSServer.h>
#include <ESPmDNS.h>
#include <Preferences.h>
#include <WebServer.h>
#include <WiFi.h>
#include <esp_now.h>
#include <esp_random.h>

#include "config.h"
#include "display.h"
#include "message.h"
#include "page.h"

static WebServer server(80);
static DNSServer dns;
static Display display;
static Preferences store;

// ---------- Settings, kept in the device's flash ----------
static String wifiName, wifiPass;
static uint16_t minutes = DEFAULT_MINUTES;
static uint8_t roofMac[6] = {};
static bool havePair = false;

static bool setupMode = false;
static uint32_t setupStarted = 0;
static String networkOptions;
static String formToken;            // stops other web sites from posting to these forms
static uint32_t pairingUntil = 0;   // 0 = closed
static uint32_t restartAt = 0;

static void loadSettings() {
  store.begin("home", false);
  wifiName = store.getString("ssid", "");
  wifiPass = store.getString("pass", "");
  minutes = constrain(store.getUShort("minutes", DEFAULT_MINUTES), MIN_MINUTES, MAX_MINUTES);
  havePair = store.getBytes("roof", roofMac, 6) == 6;
}

static bool pairingOpen() {
  return !havePair || (pairingUntil != 0 && (int32_t)(pairingUntil - millis()) > 0);
}

static void restartSoon() { restartAt = millis() + 1500; }

// ---------- Readings ----------
struct Incoming {
  uint8_t mac[6];
  uint8_t length;
  uint8_t data[sizeof(BoilerMessage)];
};
static QueueHandle_t inbox;

static BoilerMessage latest = {};
static uint32_t latestAt = 0;
static bool haveLatest = false;

static void onReceive(const esp_now_recv_info_t *info, const uint8_t *data, int length) {
  if (length != sizeof(BoilerMessage) && length != sizeof(HelloMessage)) return;
  Incoming in = {};
  memcpy(in.mac, info->src_addr, 6);
  in.length = length;
  memcpy(in.data, data, length);
  xQueueSend(inbox, &in, 0);
}

static void reply(const uint8_t *mac) {
  if (!esp_now_is_peer_exist(mac)) {
    esp_now_peer_info_t peer = {};
    memcpy(peer.peer_addr, mac, 6);
    peer.ifidx = WIFI_IF_STA;
    esp_now_add_peer(&peer);
  }
  const ReplyMessage message = {MAGIC_REPLY, minutes};
  esp_now_send(mac, (const uint8_t *)&message, sizeof(message));
}

static bool handleIncoming(const Incoming &in) {
  uint32_t magic;
  memcpy(&magic, in.data, sizeof(magic));
  const bool isReading = in.length == sizeof(BoilerMessage) && magic == MAGIC_READING;
  const bool isHello = in.length == sizeof(HelloMessage) && magic == MAGIC_HELLO;
  if (!isReading && !isHello) return false;

  if (!havePair || memcmp(in.mac, roofMac, 6) != 0) {
    if (!pairingOpen()) return false;  // somebody else's roof unit
    memcpy(roofMac, in.mac, 6);
    havePair = true;
    pairingUntil = 0;
    haveLatest = false;
    store.putBytes("roof", roofMac, 6);
    Serial.println("Paired with a roof unit");
  }
  reply(in.mac);
  if (!isReading) return false;
  memcpy(&latest, in.data, sizeof(latest));
  latestAt = millis();
  haveLatest = true;
  Serial.printf("#%lu  %.2f C  sensor %s  battery %u mV\n", (unsigned long)latest.count,
                latest.centiDegrees / 100.0, latest.sensorOk ? "ok" : "FAULT", latest.batteryMv);
  return true;  // Google Home (next phase) plugs in here
}

static bool isStale() {
  return !haveLatest || millis() - latestAt > minutes * 3UL * 60000UL;
}

static void updateScreen() {
  char big[16] = "--";
  char small[24] = "Waiting for roof";
  if (pairingOpen()) {
    snprintf(small, sizeof(small), "Pairing: reset roof");
  } else if (haveLatest) {
    const unsigned long ago = (millis() - latestAt) / 60000UL;
    if (!latest.sensorOk) {
      snprintf(small, sizeof(small), "Probe fault");
    } else if (isStale()) {  // never show an old temperature as if it were current
      snprintf(small, sizeof(small), "No signal %lu min", ago);
    } else {
      snprintf(big, sizeof(big), "%.1f°", latest.centiDegrees / 100.0);
      snprintf(small, sizeof(small), "%lu min ago", ago);
    }
  }
  display.show(big, small);
}

// ---------- Web pages ----------
static bool goodToken() {
  if (server.arg("token") == formToken) return true;
  server.send(403, "text/html", page("<p>That page was out of date. <a href='/'>Start again</a>.</p>"));
  return false;
}

static String tokenField() { return "<input type=hidden name=token value=" + formToken + ">"; }

static String minutesField() {
  return "<label for=m>Minutes between readings</label><input id=m name=minutes type=number min=" +
         String(MIN_MINUTES) + " max=" + String(MAX_MINUTES) + " value=" + String(minutes) + " required>";
}

static bool saveMinutes() {
  const long wanted = server.arg("minutes").toInt();
  if (wanted < MIN_MINUTES || wanted > MAX_MINUTES) return false;
  minutes = wanted;
  store.putUShort("minutes", minutes);
  return true;
}

static void pageReading() {
  String big = "--", note = "Waiting for the roof unit.";
  if (haveLatest) {
    const bool good = latest.sensorOk && !isStale();
    if (good) big = String(latest.centiDegrees / 100.0, 1) + "&deg;C";
    note = String((millis() - latestAt) / 60000UL) + " min ago";
    if (!latest.sensorOk) note = "The probe isn't answering. Last heard " + note;
    else if (isStale()) note = "No signal from the roof. Last heard " + note;
    if (latest.batteryMv) note += "<br>Roof battery " + String(latest.batteryMv / 1000.0, 2) + " V";
  }
  if (pairingOpen()) note += "<p class=warn>Pairing is open. Press Reset on the roof unit.</p>";
  server.send(200, "text/html", page("<div class=big>" + big + "</div><p>" + note +
                                     "</p><p><a href='/settings'>Settings</a></p>", true));
}

static void pageSettings() {
  server.send(200, "text/html", page(
      "<form method=post action='/settings'>" + tokenField() + minutesField() +
      "<button>Save</button></form>"
      "<form method=post action='/pair'>" + tokenField() +
      "<button class=plain>Pair a roof unit</button></form>"
      "<form method=post action='/forget'>" + tokenField() +
      "<button class=plain>Change Wi-Fi</button></form>"
      "<p><a href='/'>Back</a></p>"));
}

static void startNormalPages() {
  server.on("/", HTTP_GET, pageReading);
  server.on("/settings", HTTP_GET, pageSettings);
  server.on("/settings", HTTP_POST, [] {
    if (!goodToken()) return;
    if (!saveMinutes()) {
      server.send(400, "text/html", page("<p>Choose a number from 1 to 120. <a href='/settings'>Back</a></p>"));
      return;
    }
    server.send(200, "text/html", page("<p>Saved. The roof unit picks this up at its next reading.</p><p><a href='/'>Back</a></p>"));
  });
  server.on("/pair", HTTP_POST, [] {
    if (!goodToken()) return;
    pairingUntil = (millis() + 120000UL) | 1;
    server.send(200, "text/html", page("<p>Pairing is open for 2 minutes. Press Reset on the roof unit now.</p><p><a href='/'>Back</a></p>"));
  });
  server.on("/forget", HTTP_POST, [] {
    if (!goodToken()) return;
    store.remove("ssid");
    store.remove("pass");
    server.send(200, "text/html", page("<p>Restarting. Join the <b>" PRODUCT_NAME "</b> Wi-Fi with the password on the screen.</p>"));
    restartSoon();
  });
}

// ---------- First-time setup ----------
static void pageSetup() {
  String body;
  if (wifiName.length()) {
    body = "<p class=warn>Couldn't join " + escapeHtml(wifiName) + ". Check the password and try again.</p>";
  }
  body += "<p>Connect " PRODUCT_NAME " to your home Wi-Fi.</p><form method=post action='/save'>" + tokenField() +
          "<label for=s>Wi-Fi network (2.4 GHz)</label><select id=s name=ssid>" + networkOptions +
          "<option value=''>Other, typed below</option></select>"
          "<label for=o>Other network name</label><input id=o name=other maxlength=32 autocapitalize=none>"
          "<label for=p>Wi-Fi password</label><input id=p name=pass type=password maxlength=63>" +
          minutesField() + "<button>Save and connect</button></form>";
  server.send(200, "text/html", page(body));
}

static void startSetup() {
  setupMode = true;
  setupStarted = millis();
  WiFi.disconnect();
  WiFi.mode(WIFI_AP_STA);
  WiFi.setBandMode(WIFI_BAND_MODE_2G_ONLY);

  const int found = WiFi.scanNetworks();
  for (int i = 0; i < found && i < 20; i++) {
    const String name = escapeHtml(WiFi.SSID(i));
    if (!name.length()) continue;
    const String option = "<option value=\"" + name + "\">" + name + "</option>";
    if (networkOptions.indexOf(option) < 0) networkOptions += option;
  }
  WiFi.scanDelete();

  // A fresh password each time, shown only on the device, so neighbours can't join
  // or read your Wi-Fi password as you type it.
  char password[9];
  snprintf(password, sizeof(password), "%08lu", (unsigned long)(esp_random() % 100000000UL));
  WiFi.softAP(PRODUCT_NAME, password);
  delay(100);
  const String address = WiFi.softAPIP().toString();

  dns.start(53, "*", WiFi.softAPIP());  // makes phones open the page by themselves
  server.on("/", HTTP_GET, pageSetup);
  server.on("/save", HTTP_POST, [] {
    if (!goodToken()) return;
    String name = server.arg("other");
    if (!name.length()) name = server.arg("ssid");
    const String pass = server.arg("pass");
    if (!name.length() || name.length() > 32 || (pass.length() && pass.length() < 8) || !saveMinutes()) {
      server.send(400, "text/html", page("<p>Check the network name, the password (8 characters or more) and the minutes. <a href='/'>Back</a></p>"));
      return;
    }
    store.putString("ssid", name);
    store.putString("pass", pass);
    server.send(200, "text/html", page("<p>Saved. Go back to your home Wi-Fi, then open <b>http://" PRODUCT_HOST ".local</b>.</p><p>If the " PRODUCT_NAME " Wi-Fi returns in a minute, the password was wrong.</p>"));
    restartSoon();
  });
  server.onNotFound([address] {
    server.sendHeader("Location", "http://" + address + "/");
    server.send(302, "text/plain", "");
  });
  server.begin();

  const String passLine = String("Pass ") + password;
  display.lines("Join this Wi-Fi:", PRODUCT_NAME, passLine.c_str(), address.c_str());
  Serial.printf("Setup: join Wi-Fi \"%s\", password %s, then open http://%s\n",
                PRODUCT_NAME, password, address.c_str());
}

static bool joinWifi() {
  WiFi.mode(WIFI_STA);
  WiFi.setHostname(PRODUCT_HOST);
  WiFi.setBandMode(WIFI_BAND_MODE_2G_ONLY);  // the roof unit only uses 2.4 GHz
  WiFi.setSleep(false);                      // otherwise the radio naps and misses messages
  WiFi.setAutoReconnect(true);
  WiFi.begin(wifiName.c_str(), wifiPass.length() ? wifiPass.c_str() : nullptr);
  const uint32_t start = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - start < 40000) delay(200);
  return WiFi.status() == WL_CONNECTED;
}

void setup() {
  Serial.begin(115200);
  pinMode(PIN_BOOT_BUTTON, INPUT_PULLUP);
  delay(1500);
  if (!display.begin()) Serial.println("No screen found");
  loadSettings();
  formToken = String(esp_random(), HEX) + String(esp_random(), HEX);
  inbox = xQueueCreate(8, sizeof(Incoming));

  if (!wifiName.length()) {
    startSetup();
    return;
  }
  display.show("--", "Joining Wi-Fi");
  if (!joinWifi()) {
    startSetup();
    return;
  }
  if (esp_now_init() != ESP_OK) {
    Serial.println("Radio failed to start, restarting");
    delay(1000);
    ESP.restart();
  }
  esp_now_register_recv_cb(onReceive);
  MDNS.begin(PRODUCT_HOST);
  MDNS.addService("http", "tcp", 80);
  startNormalPages();
  server.begin();
  Serial.printf("Open http://%s.local or http://%s\n", PRODUCT_HOST, WiFi.localIP().toString().c_str());
  updateScreen();
}

static void checkButton() {
  static uint32_t heldSince = 0;
  if (digitalRead(PIN_BOOT_BUTTON) == HIGH) {
    heldSince = 0;
  } else if (heldSince == 0) {
    heldSince = millis() | 1;
  } else if (millis() - heldSince > 5000) {
    store.remove("ssid");
    store.remove("pass");
    display.show("--", "Let go of button");
    while (digitalRead(PIN_BOOT_BUTTON) == LOW) delay(20);  // held at start-up, it blocks the program
    ESP.restart();
  }
}

void loop() {
  server.handleClient();
  checkButton();
  if (restartAt != 0 && (int32_t)(millis() - restartAt) > 0) ESP.restart();

  if (setupMode) {
    dns.processNextRequest();
    // After a power cut the router can be slower than this unit, so keep trying the saved Wi-Fi.
    if (WiFi.softAPgetStationNum() > 0) setupStarted = millis();
    if (wifiName.length() && millis() - setupStarted > 180000UL) ESP.restart();
    delay(2);
    return;
  }

  bool fresh = false;
  Incoming in;
  while (xQueueReceive(inbox, &in, 0) == pdTRUE) fresh |= handleIncoming(in);

  static uint32_t drawnAt = 0;
  if (fresh || millis() - drawnAt > 5000) {
    drawnAt = millis();
    updateScreen();
  }
  delay(2);
}
