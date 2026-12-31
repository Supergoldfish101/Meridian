/* ================================================================
 * MERIDIAN HEAD — optional Yaesu G-450ADC shack translator
 * Target : ESP32-C3 SuperMini
 *
 * Senses LEFT/RIGHT (22 V polarity) on the factory box, jogs the
 * garage MERIDIAN controller over Wi-Fi. Analog-meter emulation is
 * intentionally not driven: the factory circuit is not logic-level.
 *
 * Does not drive the motor. Config A (garage + app) works without
 * this firmware ever being flashed.
 *
 * © 2026 David Lee — MIT license
 * ================================================================ */
#include <Arduino.h>
#include <WiFi.h>
#include <ESPmDNS.h>
#include <DNSServer.h>
#include <LittleFS.h>
#include <HTTPClient.h>
#include <AsyncTCP.h>
#include <ESPAsyncWebServer.h>
#include <ArduinoJson.h>
#include <WebSocketsClient.h>
#include "pins.h"
#include "webui.h"

#define FW_VERSION  "1.2.0"
#define AP_SSID     "MERIDIAN-HEAD"
#define AP_PASS     "meridian"
#define SETTINGS_F  "/head.json"

struct Cfg {
  String ssid, pass;
  String garage = "rotor.local";
  String pin;
  bool   invert = false;
} C;

AsyncWebServer server(80);
DNSServer      dns;
WebSocketsClient ws;

bool     apMode = false;
bool     linked = false;
bool     wsBegun = false;
uint32_t rebootAt = 0, staRetryT = 0, hbT = 0, ledT = 0;
int8_t   jogDir = 0;          // -1 CCW, +1 CW, 0 idle (after invert)
int8_t   lastSent = 0;
bool     optoCw = false, optoCcw = false;
uint32_t optoCwT = 0, optoCcwT = 0;
String   token;
String   garageIp;
float    az = NAN, trav = NAN, travel = 450;
uint32_t lastStateT = 0;
bool     needGarageReconnect = false;

void ledWrite(bool on) { digitalWrite(PIN_LED, on ? LOW : HIGH); }

static String jesc(const String &s) {
  String o;
  for (size_t i = 0; i < s.length(); i++) {
    char c = s[i];
    if (c == '"' || c == '\\') o += '\\';
    if ((uint8_t)c >= 0x20) o += c;
  }
  return o;
}
static void sanitize(String &s, size_t maxLen = 48) {
  String o;
  for (size_t i = 0; i < s.length() && o.length() < maxLen; i++) {
    char c = s[i];
    if (c != '"' && c != '\\' && (uint8_t)c >= 0x20) o += c;
  }
  s = o;
}

// ---------------------------------------------------------------
// Settings
// ---------------------------------------------------------------
bool saveCfg() {
  JsonDocument d;
  d["ssid"] = C.ssid; d["pass"] = C.pass;
  d["garage"] = C.garage; d["pin"] = C.pin;
  d["invert"] = C.invert;
  const char *tmp = "/head.tmp";
  LittleFS.remove(tmp);
  File f = LittleFS.open(tmp, "w");
  if (!f) return false;
  size_t written = serializeJson(d, f);
  f.flush();
  f.close();
  if (!written || !LittleFS.rename(tmp, SETTINGS_F)) { LittleFS.remove(tmp); return false; }
  return true;
}
void loadCfg() {
  File f = LittleFS.open(SETTINGS_F, "r");
  if (!f) return;
  JsonDocument d;
  if (deserializeJson(d, f) == DeserializationError::Ok) {
    if (!d["ssid"].isNull())   C.ssid = d["ssid"].as<String>();
    if (!d["pass"].isNull())   C.pass = d["pass"].as<String>();
    if (!d["garage"].isNull()) C.garage = d["garage"].as<String>();
    if (!d["pin"].isNull())    C.pin = d["pin"].as<String>();
    if (!d["invert"].isNull()) C.invert = d["invert"].as<bool>();
    sanitize(C.ssid, 32); sanitize(C.pass, 64);
    sanitize(C.garage, 48); sanitize(C.pin, 8);
  }
  f.close();
}

// ---------------------------------------------------------------
// Garage WebSocket
// ---------------------------------------------------------------
void sendJog(int8_t dir, bool on) {
  if (!linked) return;
  char b[64];
  snprintf(b, sizeof(b), "{\"c\":\"jog\",\"d\":%d,\"on\":%s}",
           (int)dir, on ? "true" : "false");
  ws.sendTXT(b);
  lastSent = on ? dir : 0;
}

bool garageLogin() {
  token = "";
  if (!C.pin.length() || !garageIp.length()) return true;
  WiFiClient cl;
  HTTPClient http;
  http.setTimeout(4000);
  String url = "http://" + garageIp + "/api/login";
  http.begin(cl, url);
  http.addHeader("Content-Type", "application/json");
  String body = "{\"pin\":\"" + jesc(C.pin) + "\"}";
  int code = http.POST(body);
  if (code == 200) {
    JsonDocument d;
    if (deserializeJson(d, http.getString()) == DeserializationError::Ok)
      token = d["token"].as<String>();
  }
  http.end();
  return token.length() > 0;
}

bool resolveGarage() {
  garageIp = "";
  String h = C.garage;
  h.trim();
  if (!h.length()) return false;
  IPAddress ip;
  if (ip.fromString(h)) { garageIp = h; return true; }
  if (WiFi.hostByName(h.c_str(), ip) == 1) {
    garageIp = ip.toString();
    return true;
  }
  return false;
}

void wsEvent(WStype_t type, uint8_t *payload, size_t length) {
  if (type == WStype_CONNECTED) {
    linked = true;
    ws.sendTXT("{\"c\":\"hello\",\"role\":\"head\",\"model\":\"yaesu-g450\"}");
    Serial.println("WS linked");
  } else if (type == WStype_DISCONNECTED) {
    linked = false;
    if (lastSent) { lastSent = 0; jogDir = 0; }
    Serial.println("WS dropped");
  } else if (type == WStype_TEXT) {
    JsonDocument d;
    if (deserializeJson(d, payload, length) != DeserializationError::Ok) return;
    const char *t = d["t"];
    if (t && strcmp(t, "auth") == 0) {
      linked = false;
      needGarageReconnect = true;
      ws.disconnect();
      return;
    }
    if (t && strcmp(t, "state") == 0) {
      if (!d["az"].isNull())    az = d["az"].as<float>();
      if (!d["trav"].isNull())  trav = d["trav"].as<float>();
      if (!d["cal"]["travel"].isNull()) travel = d["cal"]["travel"].as<float>();
      lastStateT = millis();
    }
  }
}

void garageConnect() {
  if (apMode || WiFi.status() != WL_CONNECTED) return;
  if (!resolveGarage()) { Serial.println("garage DNS fail"); return; }
  if (C.pin.length() && !garageLogin()) { Serial.println("garage login fail"); return; }
  String path = "/ws";
  if (token.length()) path += "?tk=" + token;
  if (wsBegun) ws.disconnect();
  ws.begin(garageIp, 80, path);
  ws.onEvent(wsEvent);
  ws.setReconnectInterval(2500);
  wsBegun = true;
  Serial.printf("WS → %s%s\n", garageIp.c_str(), path.c_str());
}

// ---------------------------------------------------------------
// HTTP (setup page)
// ---------------------------------------------------------------
void onBody(AsyncWebServerRequest *r, uint8_t *data, size_t len, size_t index, size_t total) {
  if (index == 0) {
    if (total == 0 || total > 4096) return;
    r->_tempObject = calloc(total + 1, 1);
  }
  char *body = (char *)r->_tempObject;
  if (body && index + len <= total && total <= 4096) memcpy(body + index, data, len);
}
String getBody(AsyncWebServerRequest *r) {
  String out;
  char *body = (char *)r->_tempObject;
  if (body) { out = String(body); free(body); r->_tempObject = nullptr; }
  return out;
}
bool validPin(const String &p) {
  if (!p.length()) return true;
  if (p.length() < 4 || p.length() > 8) return false;
  for (size_t i = 0; i < p.length(); i++) if (!isDigit(p[i])) return false;
  return true;
}

void sendCfg(AsyncWebServerRequest *r) {
  JsonDocument d;
  d["ssid"] = C.ssid; d["garage"] = C.garage;
  d["invert"] = C.invert;
  d["pinSet"] = C.pin.length() > 0;
  String s; serializeJson(d, s);
  r->send(200, "application/json", s);
}

void setupHttp() {
  server.on("/", HTTP_GET, [](AsyncWebServerRequest *r) {
    r->send(200, "text/html", SETUP_HTML);
  });
  server.on("/api/status", HTTP_GET, [](AsyncWebServerRequest *r) {
    const char *btn = "idle";
    if (jogDir > 0) btn = "RIGHT / CW";
    else if (jogDir < 0) btn = "LEFT / CCW";
    JsonDocument d;
    d["linked"] = linked;
    d["ap"] = apMode;
    d["ip"] = apMode ? WiFi.softAPIP().toString() : WiFi.localIP().toString();
    d["garage"] = C.garage;
    if (!isnan(az)) d["az"] = az;
    if (!isnan(trav)) d["trav"] = trav;
    d["btn"] = btn;
    d["ver"] = FW_VERSION;
    String s; serializeJson(d, s);
    r->send(200, "application/json", s);
  });
  server.on("/api/settings", HTTP_GET, [](AsyncWebServerRequest *r) { sendCfg(r); });
  server.on("/api/settings", HTTP_POST,
    [](AsyncWebServerRequest *r) {
      String body = getBody(r);
      JsonDocument d;
      if (deserializeJson(d, body) != DeserializationError::Ok) {
        r->send(400, "application/json", "{\"err\":\"json\"}"); return;
      }
      if (lastSent && linked) sendJog(lastSent, false);
      jogDir = 0;
      bool wifiChanged = false;
      bool garageChanged = false;
      if (!d["ssid"].isNull()) {
        String ns = d["ssid"].as<String>(); sanitize(ns, 32);
        if (ns != C.ssid) { C.ssid = ns; wifiChanged = true; }
        if (!d["pass"].isNull()) {
          String np = d["pass"].as<String>();
          if (np.length()) { C.pass = np; wifiChanged = true; }
          else if (wifiChanged) C.pass = "";
        }
      }
      if (!d["garage"].isNull()) {
        String g = d["garage"].as<String>(); sanitize(g, 48);
        if (g != C.garage) { C.garage = g; garageChanged = true; }
      }
      if (!d["pin"].isNull()) {
        String p = d["pin"].as<String>(); sanitize(p, 8);
        if (!validPin(p)) { r->send(422, "application/json", "{\"err\":\"PIN must be 4-8 digits\"}"); return; }
        if (p != C.pin) { C.pin = p; garageChanged = true; }
      }
      if (!d["invert"].isNull()) C.invert = d["invert"].as<bool>();
      if (!saveCfg()) { r->send(500, "application/json", "{\"err\":\"settings write failed\"}"); return; }
      sendCfg(r);
      if (wifiChanged) rebootAt = millis() + 800;
      else if (garageChanged) { needGarageReconnect = true; ws.disconnect(); }
    }, nullptr, onBody);
  server.on("/api/scan", HTTP_GET, [](AsyncWebServerRequest *r) {
    int n = WiFi.scanComplete();
    if (n == WIFI_SCAN_FAILED) { WiFi.scanNetworks(true); r->send(200, "application/json", "{\"status\":\"scanning\"}"); return; }
    if (n == WIFI_SCAN_RUNNING) { r->send(200, "application/json", "{\"status\":\"scanning\"}"); return; }
    JsonDocument d;
    JsonArray nets = d["nets"].to<JsonArray>();
    for (int i = 0; i < n && i < 16; i++) {
      JsonObject o = nets.add<JsonObject>();
      o["ssid"] = WiFi.SSID(i);
      o["rssi"] = WiFi.RSSI(i);
    }
    WiFi.scanDelete();
    String s; serializeJson(d, s);
    r->send(200, "application/json", s);
  });
  server.onNotFound([](AsyncWebServerRequest *r) {
    if (apMode) r->redirect("http://" + WiFi.softAPIP().toString() + "/");
    else r->send(404, "text/plain", "not found");
  });
  server.begin();
}

// ---------------------------------------------------------------
// Wi-Fi
// ---------------------------------------------------------------
void startAP() {
  apMode = true;
  WiFi.mode(WIFI_AP_STA);
  WiFi.softAP(AP_SSID, AP_PASS);
  dns.start(53, "*", WiFi.softAPIP());
  staRetryT = millis();
  Serial.printf("Setup AP %s  password %s  http://%s\n",
                AP_SSID, AP_PASS, WiFi.softAPIP().toString().c_str());
}
void wifiStart() {
  WiFi.persistent(false);
  WiFi.setSleep(false);
  WiFi.setHostname("meridian-head");
  if (C.ssid.length() == 0) { startAP(); return; }
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(C.ssid.c_str(), C.pass.c_str());
  Serial.printf("Joining %s", C.ssid.c_str());
  uint32_t t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < 20000) {
    delay(250); Serial.print(".");
  }
  Serial.println();
  if (WiFi.status() == WL_CONNECTED) {
    apMode = false;
    MDNS.begin("meridian-head");
    Serial.printf("Wi-Fi %s\n", WiFi.localIP().toString().c_str());
    garageConnect();
  } else {
    startAP();
    WiFi.begin(C.ssid.c_str(), C.pass.c_str());
  }
}

// ---------------------------------------------------------------
// Optos
// ---------------------------------------------------------------
void pollOptos() {
  uint32_t now = millis();
  bool rawCw  = digitalRead(PIN_OPTO_CW)  == LOW;
  bool rawCcw = digitalRead(PIN_OPTO_CCW) == LOW;
  if (rawCw  != optoCw)  { if (!optoCwT) optoCwT = now; else if (now - optoCwT > 30) { optoCw = rawCw; optoCwT = 0; } }
  else optoCwT = 0;
  if (rawCcw != optoCcw) { if (!optoCcwT) optoCcwT = now; else if (now - optoCcwT > 30) { optoCcw = rawCcw; optoCcwT = 0; } }
  else optoCcwT = 0;

  int8_t dir = 0;
  if (optoCw && !optoCcw) dir = 1;
  else if (optoCcw && !optoCw) dir = -1;
  if (C.invert) dir = (int8_t)(-dir);

  if (!linked) {
    if (jogDir || lastSent) { jogDir = 0; lastSent = 0; }
    return;
  }
  if (dir != jogDir) {
    if (dir == 0) sendJog(jogDir, false);
    else sendJog(dir, true);
    jogDir = dir;
    hbT = now;
  } else if (dir != 0 && now - hbT > 400) {
    sendJog(dir, true);
    hbT = now;
  }
}

void pulseLed() {
  uint32_t now = millis();
  if (linked) { ledWrite(true); return; }
  uint32_t per = apMode ? 200 : 800;
  if (now - ledT > per) { ledT = now; digitalWrite(PIN_LED, !digitalRead(PIN_LED)); }
}

// ---------------------------------------------------------------
void setup() {
  Serial.begin(115200);
  pinMode(PIN_LED, OUTPUT); ledWrite(false);
  pinMode(PIN_OPTO_CW, INPUT_PULLUP);
  pinMode(PIN_OPTO_CCW, INPUT_PULLUP);
  LittleFS.begin(true);
  loadCfg();
  wifiStart();
  setupHttp();
  Serial.printf("MERIDIAN HEAD v%s\n", FW_VERSION);
}

void loop() {
  if (apMode) dns.processNextRequest();
  ws.loop();
  if (rebootAt) {
    if (lastSent && linked) sendJog(lastSent, false);
    jogDir = 0;
    if ((int32_t)(millis() - rebootAt) > 0) ESP.restart();
    pulseLed();
    return;
  }
  pollOptos();
  pulseLed();

  if (!apMode && WiFi.status() != WL_CONNECTED) {
    if (millis() - staRetryT > 90000) { staRetryT = millis(); startAP(); }
  }
  if (apMode && C.ssid.length() && WiFi.status() != WL_CONNECTED &&
      millis() - staRetryT > 90000) {
    staRetryT = millis();
    WiFi.begin(C.ssid.c_str(), C.pass.c_str());
  }
  if (apMode && WiFi.status() == WL_CONNECTED && C.ssid.length()) {
    dns.stop();
    WiFi.softAPdisconnect(true);
    WiFi.mode(WIFI_STA);
    apMode = false;
    staRetryT = 0;
    MDNS.begin("meridian-head");
    wsBegun = false;
    needGarageReconnect = false;
    garageConnect();
  }
  if (needGarageReconnect && !apMode && WiFi.status() == WL_CONNECTED) {
    needGarageReconnect = false;
    linked = false;
    wsBegun = false;
    token = "";
    garageIp = "";
    garageConnect();
  }
  // if we have Wi-Fi but never got a socket, retry DNS/login
  if (!apMode && WiFi.status() == WL_CONNECTED && !linked && !wsBegun) {
    static uint32_t retry = 0;
    if (millis() - retry > 8000) { retry = millis(); garageConnect(); }
  }
}
