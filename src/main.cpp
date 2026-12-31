/* ================================================================
 * MERIDIAN — Yaesu G-450ADC antenna rotator controller
 * Target : Waveshare ESP32-S3-Relay-6CH
 *
 * CH1 = H-bridge CW  (COM = motor A / pin 4; NO = 24 V+, NC = 24 V−)
 * CH2 = H-bridge CCW (COM = motor B / pin 5; NO = 24 V+, NC = 24 V−)
 *        Idle = both off (armature shorted to 24 V−). Never both on.
 * CH3–CH6 = configurable antenna switch and accessory outputs
 * GPIO4 (default) = protected feedback-divider sense node via RC filter
 *
 * © 2026 David Lee — MIT license
 * ================================================================ */
#include <Arduino.h>
#include <WiFi.h>
#include <ESPmDNS.h>
#include <DNSServer.h>
#include <LittleFS.h>
#include <Update.h>
#include <AsyncTCP.h>
#include <ESPAsyncWebServer.h>
#include <ArduinoJson.h>
#include <esp_wifi.h>
#include <esp_task_wdt.h>
#include <esp_system.h>
#include <Preferences.h>
#include "pins.h"
#include "control_math.h"
#include "ota_timing.h"
#include "webui.h"

#define FW_VERSION   "1.6.5"
#define AP_SSID      "MERIDIAN-SETUP"
#define AP_PASS      "meridian"
#define SETTINGS_F   "/settings.json"
#define MAX_PRESETS  16

// ---------------------------------------------------------------
// Settings
// ---------------------------------------------------------------
struct AuxCfg  { bool en = false; String name; };
struct Preset  { String n; float az = 0; };

struct Cfg {
  // wifi
  String ssid, pass, host = "rotor";
  bool   dhcp = true;
  String ip, gw, mask, dns;
  // station
  String call, grid;
  // calibration
  int    adcCcw = 200, adcCw = 3900;
  float  ccwAz = 180.0f, travel = 450.0f;
  bool   invert = false;
  bool   calCcwSet = false, calCwSet = false;
  String feedback = "rheostat";  // rheostat (stock 2-wire + 470 ohm) | linear (3-wire)
  float curveRatio = 0.94f; // rheostat correction; retained when old settings omit it
  String model = "g450adc";
  // motion
  float  deadband = 2.0f, coast = 1.0f, soft = 2.0f;
  int    maxRun = 90, stallS = 5, revMs = 600, dirMs = 150, nretry = 2;
  // hardware
  int    adcPin = PIN_ADC_DEFAULT;
  bool   buzzer = true;
  String head = "off";          // off | yaesu-g450  (optional shack translator)
  uint8_t antPorts = 4;         // 4 = four relays; 2 = two relays + 2 ACC; 1 = CH3 A/B + 3 ACC
  AuxCfg aux[5];                // logical names: up to 4 antennas, or 2 antennas + 3 ACC
  // ui
  bool   clickGo = true;
  float  parkAz = 0;
  bool   parkEnabled = false;
  String theme = "amber", accent = "#f0a63c";
  // security
  String pin;
  bool   controlLocked = false;
  Preset presets[MAX_PRESETS];
  int    nPresets = 0;
} C;

const uint8_t ANT_PINS[4] = { PIN_RELAY_CH3, PIN_RELAY_CH4, PIN_RELAY_CH5, PIN_RELAY_CH6 };

// ---------------------------------------------------------------
// Globals
// ---------------------------------------------------------------
AsyncWebServer server(80);
AsyncWebSocket  ws("/ws");
DNSServer       dnsServer;
bool            apMode = false;
volatile uint32_t rebootAt = 0;
uint32_t        staRetryT = 0;
volatile bool   otaInProgress = false;
uint32_t        otaLastT = 0;
SemaphoreHandle_t stateMx = nullptr;
SemaphoreHandle_t eventMx = nullptr;

// rotor state
enum RSt : uint8_t { R_IDLE, R_MOVE, R_SETTLE, R_FAULT };
volatile RSt rst = R_IDLE;
float    adcFilt = 0;  int adcRaw = 0;  bool adcPrimed = false;
bool     hasTgt = false;  float tgtAz = 0, destTrav = 0;
int      retries = 0;
uint32_t moveT0 = 0, settleT0 = 0, jogT0 = 0;
int8_t   jogDir = 0;  bool jogRaw = false;  uint32_t jogHb = 0;
float    progAdc = 0;  uint32_t progT = 0;
String   faultMsg;
bool     auxOn[4] = { false, false, false, false };
uint8_t  antPort = 0;           // selected antenna; 0 = all off except in the CH3 A/B profile
Preferences antPrefs;
bool antPrefsReady = false;

// motor H-bridge — CH1 = CW half, CH2 = CCW half. Never both on.
int8_t   mCur = 0, mWant = 0, dirArmed = 0;
uint32_t mStopT = 0;

// command queue (web tasks -> control loop)
enum CmdT : uint8_t { CMD_GOTO, CMD_STOP, CMD_JOG, CMD_AUX, CMD_PARK, CMD_CLEAR, CMD_ANT };
struct Cmd { CmdT t; float az; int8_t dir; bool on; bool raw; uint8_t idx; };
QueueHandle_t cmdQ;

// event ring
struct Evt { uint32_t ts; String msg; };
Evt  evts[30];
int  evtHead = 0, evtCount = 0;

// sessions
String sessions[4];
uint32_t sessionMade[4] = {};
int    sessN = 0;
int    loginFails = 0;
uint32_t lastLoginFailT = 0, loginBlockUntil = 0;
volatile bool pinRequired = false;

// ws client auth registry (head = shack translator identified via {c:"hello"})
struct WsA { uint32_t id; bool ok; bool head; };
WsA wsAuth[10];

uint8_t headCount() {
  uint8_t n = 0;
  for (auto &a : wsAuth) if (a.id && a.head) n++;
  return n;
}

uint32_t upSecs() { return (uint32_t)(esp_timer_get_time() / 1000000ULL); }

// ---------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------
static String jesc(const String &s) {
  String o; o.reserve(s.length() + 4);
  for (size_t i = 0; i < s.length(); i++) {
    char c = s[i];
    if (c == '"' || c == '\\') { o += '\\'; o += c; }
    else if ((uint8_t)c >= 0x20) o += c;
  }
  return o;
}
static void sanitize(String &s, size_t maxLen = 32) {
  String o;
  for (size_t i = 0; i < s.length() && o.length() < maxLen; i++) {
    char c = s[i];
    if (c != '"' && c != '\\' && (uint8_t)c >= 0x20) o += c;
  }
  s = o;
}
static bool lockState(uint32_t timeoutMs = 250) {
  return stateMx && xSemaphoreTake(stateMx, pdMS_TO_TICKS(timeoutMs)) == pdTRUE;
}
static void unlockState() { if (stateMx) xSemaphoreGive(stateMx); }

// ---------------------------------------------------------------
// Events
// ---------------------------------------------------------------
void wsSendEvent(const Evt &e, AsyncWebSocketClient *only = nullptr) {
  char b[160];
  snprintf(b, sizeof(b), "{\"t\":\"event\",\"ts\":%u,\"msg\":\"%s\"}",
           (unsigned)e.ts, jesc(e.msg).c_str());
  if (only) only->text(b);
  else if (ws.count()) ws.textAll(b);
}
void evln(const String &msg) {
  Evt copy;
  if (eventMx && xSemaphoreTake(eventMx, pdMS_TO_TICKS(100)) != pdTRUE) {
    Serial.printf("[event dropped] %s\n", msg.c_str());
    return;
  }
  Evt &e = evts[evtHead];
  e.ts = upSecs(); e.msg = msg;
  copy = e;
  evtHead = (evtHead + 1) % 30;
  if (evtCount < 30) evtCount++;
  if (eventMx) xSemaphoreGive(eventMx);
  Serial.printf("[%8u] %s\n", (unsigned)copy.ts, msg.c_str());
  wsSendEvent(copy);
}
void evf(const char *fmt, ...) {
  char b[120];
  va_list ap; va_start(ap, fmt);
  vsnprintf(b, sizeof(b), fmt, ap);
  va_end(ap);
  evln(String(b));
}

// ---------------------------------------------------------------
// Buzzer (non-blocking)
// ---------------------------------------------------------------
struct BeepStep { uint16_t f, ms; };
BeepStep beepQ[4];
int      beepN = 0, beepI = 0;
uint32_t beepT = 0;

void beepPlay(const BeepStep *steps, int n) {
  if (!C.buzzer) return;
  beepN = min(n, 4);
  memcpy(beepQ, steps, beepN * sizeof(BeepStep));
  beepI = 0; beepT = millis();
  ledcWriteTone(0, beepQ[0].f);
}
void beepOk()  { static const BeepStep s[] = {{2400,70},{0,50},{3200,90}};  beepPlay(s,3); }
void beepErr() { static const BeepStep s[] = {{800,350},{0,80},{800,350}};  beepPlay(s,3); }
void beepTick() {
  if (beepI >= beepN) return;
  if (millis() - beepT >= beepQ[beepI].ms) {
    beepI++;
    beepT = millis();
    ledcWriteTone(0, beepI < beepN ? beepQ[beepI].f : 0);
  }
}

// ---------------------------------------------------------------
// Position
// ---------------------------------------------------------------
float travNow() {
  int span = C.adcCw - C.adcCcw;
  if (span == 0) span = 1;
  float rawFraction = (adcFilt - (float)C.adcCcw) / (float)span;
  float fraction = feedbackTravelFraction(rawFraction, C.feedback == "rheostat", C.curveRatio);
  return fraction * C.travel;
}
bool calibrationReady() {
  return C.calCcwSet && C.calCwSet && calibrationSpanValid(C.adcCcw, C.adcCw);
}
bool adcInCalibratedRange() {
  if (!calibrationReady() || !adcPrimed) return false;
  int lo = min(C.adcCcw, C.adcCw), hi = max(C.adcCcw, C.adcCw);
  int margin = max(50, (hi - lo) / 20);
  return adcFilt >= lo - margin && adcFilt <= hi + margin;
}
float azNow() {
  float t = travNow();
  if (t < 0) t = 0; if (t > C.travel) t = C.travel;
  float a = fmodf(C.ccwAz + t, 360.0f);
  if (a < 0) a += 360.0f;
  return a;
}
void adcInit() {
  analogReadResolution(12);
  analogSetPinAttenuation(C.adcPin, ADC_11db);
  adcPrimed = false;
}
void adcSample() {
  int r[7];
  for (int i = 0; i < 7; i++) {
    int v = analogRead(C.adcPin);
    int j = i;
    while (j > 0 && r[j-1] > v) { r[j] = r[j-1]; j--; }
    r[j] = v;
  }
  adcRaw = r[3];                      // median of 7
  if (!adcPrimed) { adcFilt = adcRaw; adcPrimed = true; }
  // The rotator cannot change position while idle, so heavily reject normal
  // ESP32 ADC/3V3 noise there. Keep the original fast response throughout
  // commanded motion, contact settling, and calibration jogging.
  bool active = mCur != 0 || mWant != 0 || jogDir != 0 ||
                rst == R_MOVE || rst == R_SETTLE;
  adcFilt += (active ? 0.30f : 0.05f) * (adcRaw - adcFilt);
}

// ---------------------------------------------------------------
// Motor H-bridge — CH1 CW half, CH2 CCW half
//
// DC (G-450ADC): 24 V+ on both NO, 24 V− on both NC, COMs to the
// two armature leads. Idle (both off) shorts the armature to 24 V−
// (dynamic brake). CW = CH1 only, CCW = CH2 only.
//
// Form C contacts are break-before-make, so throwing one half cannot
// short the supply through that relay. The only +/− path is through
// the motor. We still drop both halves and wait before reversing so
// the armature is not driven backwards under load (contact arc).
// Both-on is also a brake on DC, but would energise both windings
// on an AC dual-winding motor — firmware never does it.
//
// Sequence on any change of mWant:
//   1. Drop both relays (idle / brake)
//   2. Wait PWR_RELEASE_MS for the opening contacts
//   3. Wait dirMs. On a reverse, wait at least revMs so generative
//      current dies before opposite polarity is applied
//   4. Close exactly one relay
// ---------------------------------------------------------------
static const uint32_t PWR_RELEASE_MS = 50;

void setDriveRelays(int8_t d) {
  if (d == 0) {
    digitalWrite(PIN_R_CW, LOW);
    digitalWrite(PIN_R_CCW, LOW);
    return;
  }
  bool cw = (d > 0) != C.invert;
  // Opposite half first so a GPIO glitch can never leave both on.
  digitalWrite(cw ? PIN_R_CCW : PIN_R_CW, LOW);
  digitalWrite(cw ? PIN_R_CW : PIN_R_CCW, HIGH);
}
void motorAllOff() {
  setDriveRelays(0);
  if (mCur != 0) mStopT = millis();
  mCur = 0; mWant = 0;
  dirArmed = 0;
}
void relaysAllOff() {
  motorAllOff();
  for (uint8_t p : ANT_PINS) digitalWrite(p, LOW);
  // LOW is a real selection (CH3 NC / Antenna 1) in the A/B profile.
  antPort = C.antPorts == 1 ? 1 : 0;
  for (int i = 0; i < 4; i++) auxOn[i] = false;
}
void safetyStop(bool clearFault = false) {
  jogDir = 0;
  jogRaw = false;
  hasTgt = false;
  if (clearFault || rst != R_FAULT) rst = R_IDLE;
  motorAllOff();
}
void maintenanceStop(bool clearOutputs = true) {
  safetyStop(true);
  if (clearOutputs) relaysAllOff();
  faultMsg = "";
  if (cmdQ) xQueueReset(cmdQ);
}
void scheduleReboot(uint32_t delayMs) {
  maintenanceStop();
  rebootAt = millis() + delayMs;
}
void motorReq(int8_t d) { mWant = d; }
void motorTick() {
  // Commands can stamp mStopT after loop() started; use the current clock.
  uint32_t now = millis();
  if (mWant == mCur) return;

  if (mCur != 0) {
    setDriveRelays(0);
    mCur = 0;
    mStopT = now;
    return;
  }

  if (mWant == 0) return;

  uint32_t wait = PWR_RELEASE_MS;
  if ((uint32_t)C.dirMs > wait) wait = (uint32_t)C.dirMs;
  if (dirArmed != 0 && dirArmed != mWant && (uint32_t)C.revMs > wait)
    wait = (uint32_t)C.revMs;
  if (mStopT != 0 && now - mStopT < wait) return;

  setDriveRelays(mWant);
  mCur = mWant;
  dirArmed = mWant;
}

// ---------------------------------------------------------------
// Rotor state machine
// ---------------------------------------------------------------
void fault(const char *msg) {
  motorAllOff();
  rst = R_FAULT;
  hasTgt = false; jogDir = 0;
  faultMsg = msg;
  evf("FAULT: %s", msg);
  beepErr();
}
void startGoto(float az) {
  if (rst == R_FAULT) { evln("Command ignored — fault latched (clear it first)"); return; }
  if (!calibrationReady()) { evln("Command ignored — capture both calibration endpoints first"); beepErr(); return; }
  if (!adcInCalibratedRange()) { fault("feedback outside calibrated range"); return; }
  az = fmodf(az, 360.0f); if (az < 0) az += 360.0f;
  float cur = travNow();
  float t0 = fmodf(az - C.ccwAz, 360.0f); if (t0 < 0) t0 += 360.0f;
  float lo = C.soft, hi = C.travel - C.soft;
  float best = NAN;
  const float cands[2] = { t0, t0 + 360.0f };
  for (int i = 0; i < 2; i++) {
    float cand = cands[i];
    if (cand < lo || cand > hi) continue;
    if (isnan(best) || fabsf(cand - cur) < fabsf(best - cur)) best = cand;
  }
  if (isnan(best)) best = t0 < lo ? lo : (t0 > hi ? hi : t0);
  jogDir = 0; jogRaw = false;
  tgtAz = az; destTrav = best; retries = 0;
  if (fabsf(best - cur) <= C.deadband) {
    // A near-target command also cancels any previous goto, settle, or jog.
    motorReq(0);
    rst = R_IDLE;
    hasTgt = false;
    evf("Already on %03d°", (int)roundf(az));
    return;
  }
  hasTgt = true;
  rst = R_MOVE; moveT0 = millis();
  progAdc = adcFilt; progT = moveT0;
  evf("Rotate to %03d°", (int)roundf(az));
}
void doStop(bool quiet = false) {
  jogDir = 0; hasTgt = false;
  motorReq(0);
  if (rst == R_MOVE || rst == R_SETTLE) rst = R_IDLE;
  if (!quiet) evln("STOP");
}
void applyAnt(uint8_t port);
void applyAux(uint8_t idx, bool on);
void processCmd(const Cmd &c) {
  if (C.controlLocked && (c.t == CMD_GOTO || c.t == CMD_PARK || (c.t == CMD_JOG && c.on))) {
    static uint32_t lastNotice = 0;
    uint32_t now = millis();
    if (!lastNotice || now - lastNotice > 2000) {
      lastNotice = now;
      evln("Motor command rejected — control lock is on");
    }
    return;
  }
  switch (c.t) {
    case CMD_GOTO:  startGoto(c.az); break;
    case CMD_STOP:  doStop(); break;
    case CMD_PARK:
      if (!C.parkEnabled) { evln("Park ignored — enable Park in Settings first"); break; }
      evf("Parking at %03d°", (int)roundf(C.parkAz)); startGoto(C.parkAz); break;
    case CMD_CLEAR:
      if (rst == R_FAULT) { rst = R_IDLE; faultMsg = ""; motorAllOff(); mStopT = millis(); evln("Fault cleared"); }
      break;
    case CMD_JOG:
      if (rst == R_FAULT) break;
      if (c.on) {
        if (!c.raw && !calibrationReady()) { evln("Jog ignored — calibration required (use raw jog to calibrate)"); beepErr(); break; }
        if (!c.raw && !adcInCalibratedRange()) { fault("feedback outside calibrated range"); break; }
        if (jogDir == 0) jogT0 = millis();
        if (jogDir != c.dir) { hasTgt = false; rst = R_IDLE; }
        jogDir = c.dir; jogRaw = c.raw; jogHb = millis();
      } else if (jogDir == c.dir) {
        jogDir = 0; motorReq(0);
      }
      break;
    case CMD_AUX:
      applyAux(c.idx, c.on);
      break;
    case CMD_ANT:
      applyAnt(c.idx);
      break;
  }
}

// Antenna switch. In the single-relay A/B profile, de-energized CH3 selects
// Antenna 1 through NC and energized CH3 selects Antenna 2 through NO.
// Store profile and port together so a different wiring profile cannot restore
// an unrelated relay. Maintenance shutdowns must never overwrite this choice.
void rememberAnt() {
  if (!antPrefsReady) return;
  uint16_t selection = ((uint16_t)C.antPorts << 8) | antPort;
  if (antPrefs.getUShort("selection", 0xffff) == selection) return;
  if (antPrefs.putUShort("selection", selection) != sizeof(selection))
    evln("Antenna selection save failed — restart may lose selection");
}
void applyAnt(uint8_t port) {
  if (C.antPorts == 1) {
    if (port != 1 && port != 2) return; // reject all-off / invalid A/B commands
    antPort = port;
    bool on = port == 2;
    digitalWrite(ANT_PINS[0], on ? HIGH : LOW);
    auxOn[0] = on;
    rememberAnt();
    const char *nm = C.aux[port - 1].name.length()
                   ? C.aux[port - 1].name.c_str() : "ANT";
    evf("Antenna %u (%s)", (unsigned)port, nm);
    return;
  }
  if (port > C.antPorts) return;
  antPort = port;
  for (int i = 1; i <= C.antPorts; i++) {
    if (i != (int)port) {
      digitalWrite(ANT_PINS[i - 1], LOW);
      auxOn[i - 1] = false;
    }
  }
  for (int i = 1; i <= C.antPorts; i++) {
    bool on = i == (int)port;
    digitalWrite(ANT_PINS[i - 1], on ? HIGH : LOW);
    auxOn[i - 1] = on;
  }
  rememberAnt();
  if (port == 0) evln("Antenna: all off");
  else {
    const char *nm = C.aux[port - 1].name.length()
                   ? C.aux[port - 1].name.c_str() : "ANT";
    evf("Antenna %u (%s)", (unsigned)port, nm);
  }
}

void restoreAnt() {
  antPrefsReady = antPrefs.begin("meridian-ant", false);
  if (!antPrefsReady) evln("Antenna selection storage unavailable");
  uint16_t selection = antPrefsReady ? antPrefs.getUShort("selection", 0xffff) : 0xffff;
  uint8_t port = C.antPorts == 1 ? 1 : 0;
  uint8_t savedPort = selection & 0xff;
  if ((selection >> 8) == C.antPorts &&
      (C.antPorts == 1 ? (savedPort == 1 || savedPort == 2) : savedPort <= C.antPorts))
    port = savedPort;
  applyAnt(port);
}

// Accessory command indexes are physical relay offsets: 1 = CH4 ... 3 = CH6.
void applyAux(uint8_t idx, bool on) {
  bool ab = C.antPorts == 1;
  if ((!ab && C.antPorts != 2) || idx < (ab ? 1 : 2) || idx > 3) return;
  digitalWrite(ANT_PINS[idx], on ? HIGH : LOW);
  auxOn[idx] = on;
  uint8_t nameIdx = ab ? idx + 1 : idx;
  uint8_t accNum = ab ? idx : idx - 1;
  const char *nm = C.aux[nameIdx].name.length()
                 ? C.aux[nameIdx].name.c_str() : nullptr;
  char fallback[8];
  if (!nm) { snprintf(fallback, sizeof(fallback), "ACC %u", (unsigned)accNum); nm = fallback; }
  evf("%s: %s", nm, on ? "on" : "off");
}
void rotorTick() {
  // startGoto/jog commands just stamped their timers while draining the queue.
  // A loop-start timestamp may be older and underflow the elapsed-time checks.
  uint32_t now = millis();
  // --- jog ---
  if (jogDir != 0) {
    if (now - jogHb > 1200) { jogDir = 0; motorReq(0); }
    else {
      float cur = travNow();
      bool stopIt = false;
      if (!jogRaw) {
        if (jogDir > 0 && cur >= C.travel - C.soft) stopIt = true;
        if (jogDir < 0 && cur <= C.soft) stopIt = true;
      }
      if (stopIt) { jogDir = 0; motorReq(0); evln("Soft limit reached"); }
      else motorReq(jogDir);
    }
  }
  // --- auto goto ---
  else if (rst == R_MOVE) {
    float cur = travNow();
    float rem = destTrav - cur;
    if (fabsf(rem) <= max(C.coast, 0.2f)) {
      motorReq(0);
      rst = R_SETTLE; settleT0 = now;
    } else {
      motorReq(rem > 0 ? 1 : -1);
      if (now - moveT0 > (uint32_t)C.maxRun * 1000UL) { fault("max run time exceeded"); return; }
    }
  }
  else if (rst == R_SETTLE) {
    motorReq(0);
    if (mCur == 0 && now - settleT0 > 800) {
      float err = destTrav - travNow();
      if (fabsf(err) <= C.deadband) {
        evf("On target %03d°", (int)roundf(azNow()));
        beepOk();
        hasTgt = false; rst = R_IDLE;
      } else if (retries < C.nretry) {
        retries++;
        rst = R_MOVE; moveT0 = now;
        progAdc = adcFilt; progT = now;
      } else {
        evf("Stopped %.1f° short of target", fabsf(err));
        hasTgt = false; rst = R_IDLE;
      }
    }
  }
  // Do not evaluate stale position after a jog release/heartbeat stop.
  // motorTick drops the relays immediately after this tick when mWant is zero.
  // --- watchdogs while drive is requested and energized ---
  if (mCur != 0 && mWant != 0) {
    int spanSign = C.adcCw >= C.adcCcw ? 1 : -1;
    float progress = (adcFilt - progAdc) * (float)(mCur * spanSign);
    // Raw calibration must not trust stale endpoints or their direction.
    bool rawCalibration = jogDir != 0 && jogRaw;
    if ((rawCalibration && fabsf(adcFilt - progAdc) > 10.0f) ||
        (!rawCalibration && progress > 10.0f)) {
      progAdc = adcFilt; progT = now;
    }
    else if (now - progT > (uint32_t)C.stallS * 1000UL) { fault("stall — no rotation sensed"); return; }
    if (jogDir != 0 && now - jogT0 > (uint32_t)C.maxRun * 1000UL) { fault("max run time exceeded"); return; }
    // Old endpoints cannot constrain raw jogging while replacing calibration.
    // Stall, heartbeat, run-time limits, and the control lock still apply.
    if (!rawCalibration && calibrationReady()) {
      float cur = travNow();
      if (cur < -8 || cur > C.travel + 8) { fault("position out of range — check calibration"); return; }
    }
  } else {
    progAdc = adcFilt; progT = now;
  }
}

// ---------------------------------------------------------------
// Settings persistence
// ---------------------------------------------------------------
void cfgToJson(JsonDocument &d, bool secrets) {
  JsonObject w = d["wifi"].to<JsonObject>();
  w["ssid"] = C.ssid; w["pass"] = secrets ? C.pass : "";
  w["host"] = C.host; w["dhcp"] = C.dhcp;
  w["ip"] = C.ip; w["gw"] = C.gw; w["mask"] = C.mask; w["dns"] = C.dns;
  JsonObject st = d["station"].to<JsonObject>();
  st["call"] = C.call; st["grid"] = C.grid;
  JsonObject cal = d["cal"].to<JsonObject>();
  cal["adcCcw"] = C.adcCcw; cal["adcCw"] = C.adcCw;
  cal["ccwAz"] = C.ccwAz; cal["travel"] = C.travel; cal["invert"] = C.invert;
  cal["ccwSet"] = C.calCcwSet; cal["cwSet"] = C.calCwSet;
  cal["feedback"] = C.feedback; cal["curveRatio"] = C.curveRatio;
  cal["model"] = C.model;
  JsonObject m = d["motion"].to<JsonObject>();
  m["deadband"] = C.deadband; m["coast"] = C.coast; m["soft"] = C.soft;
  m["maxRun"] = C.maxRun; m["stall"] = C.stallS; m["revMs"] = C.revMs;
  m["dirMs"] = C.dirMs; m["retry"] = C.nretry;
  JsonObject h = d["hw"].to<JsonObject>();
  h["adcPin"] = C.adcPin;
  h["buzzer"] = C.buzzer; h["head"] = C.head; h["sw"] = "antsw";
  h["antPorts"] = C.antPorts;
  JsonArray ax = d["aux"].to<JsonArray>();
  for (int i = 0; i < 5; i++) {
    JsonObject a = ax.add<JsonObject>();
    a["en"] = true; a["name"] = C.aux[i].name;
  }
  JsonObject u = d["ui"].to<JsonObject>();
  u["clickGo"] = C.clickGo; u["parkAz"] = C.parkAz; u["parkEnabled"] = C.parkEnabled;
  u["theme"] = C.theme; u["accent"] = C.accent;
  JsonObject sec = d["sec"].to<JsonObject>();
  sec["pinSet"] = C.pin.length() > 0;
  sec["locked"] = C.controlLocked;
  if (secrets) sec["pin"] = C.pin;
  JsonArray pr = d["presets"].to<JsonArray>();
  for (int i = 0; i < C.nPresets; i++) {
    JsonObject p = pr.add<JsonObject>();
    p["n"] = C.presets[i].n; p["az"] = C.presets[i].az;
  }
}
// returns true if wifi settings were touched (=> reboot required)
bool applyJson(JsonVariantConst j) {
  bool wifiChanged = false;
  JsonObjectConst w = j["wifi"];
  if (!w.isNull()) {
    if (!w["ssid"].isNull()) {
      String ns = w["ssid"].as<String>(); sanitize(ns, 32);
      if (ns != C.ssid) { C.ssid = ns; wifiChanged = true; }
      String np = w["pass"].isNull() ? "" : w["pass"].as<String>();
      if (np.length()) { C.pass = np; wifiChanged = true; }
      else if (wifiChanged) C.pass = "";       // new network, empty pass = open
    }
    if (!w["host"].isNull()) { String h = w["host"].as<String>(); sanitize(h, 24); if (h.length() && h != C.host) { C.host = h; wifiChanged = true; } }
    if (!w["dhcp"].isNull()) { bool d = w["dhcp"].as<bool>(); if (d != C.dhcp) { C.dhcp = d; wifiChanged = true; } }
    if (!w["ip"].isNull())   { String v = w["ip"].as<String>();   if (v != C.ip)   { C.ip = v;   wifiChanged = true; } }
    if (!w["gw"].isNull())   { String v = w["gw"].as<String>();   if (v != C.gw)   { C.gw = v;   wifiChanged = true; } }
    if (!w["mask"].isNull()) { String v = w["mask"].as<String>(); if (v != C.mask) { C.mask = v; wifiChanged = true; } }
    if (!w["dns"].isNull())  { String v = w["dns"].as<String>();  if (v != C.dns)  { C.dns = v;  wifiChanged = true; } }
  }
  JsonObjectConst st = j["station"];
  if (!st.isNull()) {
    if (!st["call"].isNull()) { C.call = st["call"].as<String>(); C.call.toUpperCase(); sanitize(C.call, 12); }
    if (!st["grid"].isNull()) { C.grid = st["grid"].as<String>(); C.grid.toUpperCase(); sanitize(C.grid, 6); }
  }
  JsonObjectConst cal = j["cal"];
  if (!cal.isNull()) {
    if (!cal["adcCcw"].isNull()) {
      C.adcCcw = constrain(cal["adcCcw"].as<int>(), 0, 4095);
      if (cal["ccwSet"].isNull()) C.calCcwSet = false;
    }
    if (!cal["adcCw"].isNull()) {
      C.adcCw = constrain(cal["adcCw"].as<int>(), 0, 4095);
      if (cal["cwSet"].isNull()) C.calCwSet = false;
    }
    if (!cal["ccwSet"].isNull()) C.calCcwSet = cal["ccwSet"].as<bool>();
    if (!cal["cwSet"].isNull())  C.calCwSet  = cal["cwSet"].as<bool>();
    if (!cal["ccwAz"].isNull())  C.ccwAz  = constrain(cal["ccwAz"].as<float>(), 0.0f, 359.0f);
    if (!cal["travel"].isNull()) C.travel = constrain(cal["travel"].as<float>(), 360.0f, 500.0f);
    if (!cal["invert"].isNull()) C.invert = cal["invert"].as<bool>();
    if (cal["curveRatio"].is<float>() && feedbackCurveRatioValid(cal["curveRatio"].as<float>()))
      C.curveRatio = cal["curveRatio"].as<float>();
    if (!cal["feedback"].isNull()) {
      String f = cal["feedback"].as<String>(); sanitize(f, 12);
      if (f == "linear" || f == "rheostat") C.feedback = f;
    }
    if (!cal["model"].isNull())  { C.model = cal["model"].as<String>(); sanitize(C.model, 16); }
  }
  JsonObjectConst m = j["motion"];
  if (!m.isNull()) {
    if (!m["deadband"].isNull()) C.deadband = constrain(m["deadband"].as<float>(), 0.5f, 10.0f);
    if (!m["coast"].isNull())    C.coast    = constrain(m["coast"].as<float>(), 0.0f, 10.0f);
    if (!m["soft"].isNull())     C.soft     = constrain(m["soft"].as<float>(), 0.0f, 20.0f);
    if (!m["maxRun"].isNull())   C.maxRun   = constrain(m["maxRun"].as<int>(), 10, 300);
    if (!m["stall"].isNull())    C.stallS   = constrain(m["stall"].as<int>(), 2, 30);
    if (!m["revMs"].isNull())    C.revMs    = constrain(m["revMs"].as<int>(), 100, 3000);
    if (!m["dirMs"].isNull())    C.dirMs    = constrain(m["dirMs"].as<int>(), 50, 1000);
    if (!m["retry"].isNull())    C.nretry   = constrain(m["retry"].as<int>(), 0, 5);
  }
  JsonObjectConst h = j["hw"];
  if (!h.isNull()) {
    if (!h["adcPin"].isNull()) {
      int p = constrain(h["adcPin"].as<int>(), 3, 10);
      if (p != C.adcPin) { C.adcPin = p; adcInit(); }
    }
    if (!h["buzzer"].isNull())  C.buzzer = h["buzzer"].as<bool>();
    if (!h["antPorts"].isNull()) {
      int ports = h["antPorts"].as<int>();
      if ((ports == 1 || ports == 2 || ports == 4) && ports != C.antPorts) {
        // Only a wiring-profile change clears the output bank.
        relaysAllOff();
        C.antPorts = (uint8_t)ports;
        antPort = ports == 1 ? 1 : 0;
        rememberAnt();
      }
    }
    if (!h["head"].isNull()) {
      String r = h["head"].as<String>(); sanitize(r, 16);
      if (r == "off" || r == "yaesu-g450") C.head = r;
    }
    // ch3 / brakeMs / sw accepted from old backups and ignored
  }
  JsonArrayConst ax = j["aux"];
  if (!ax.isNull()) {
    for (int i = 0; i < 5 && i < (int)ax.size(); i++) {
      JsonObjectConst a = ax[i];
      if (!a["name"].isNull()) { C.aux[i].name = a["name"].as<String>(); sanitize(C.aux[i].name, 20); }
    }
  }
  JsonObjectConst u = j["ui"];
  if (!u.isNull()) {
    if (!u["clickGo"].isNull()) C.clickGo = u["clickGo"].as<bool>();
    if (!u["parkEnabled"].isNull()) C.parkEnabled = u["parkEnabled"].as<bool>();
    if (!u["parkAz"].isNull())  C.parkAz  = constrain(u["parkAz"].as<float>(), 0.0f, 359.0f);
    if (!u["theme"].isNull())   { C.theme = u["theme"].as<String>();  sanitize(C.theme, 12); }
    if (!u["accent"].isNull())  { C.accent = u["accent"].as<String>(); sanitize(C.accent, 9); }
  }
  JsonObjectConst sec = j["sec"];
  if (!sec.isNull() && !sec["locked"].isNull()) C.controlLocked = sec["locked"].as<bool>();
  if (!sec.isNull() && !sec["pin"].isNull()) {
    String p = sec["pin"].as<String>(); sanitize(p, 8);
    bool valid = p.length() == 0;
    if (!valid && p.length() >= 4) {
      valid = true;
      for (size_t i = 0; i < p.length(); i++) if (!isDigit(p[i])) { valid = false; break; }
    }
    if (valid && p != C.pin) {
      C.pin = p;
      pinRequired = C.pin.length() > 0;
      for (int i = 0; i < 4; i++) { sessions[i] = ""; sessionMade[i] = 0; }
      memset(wsAuth, 0, sizeof(wsAuth));
      ws.closeAll(1008, "authentication changed");
    }
  }
  // A lock without a configured PIN could not be securely released.
  if (!C.pin.length()) C.controlLocked = false;
  JsonArrayConst pr = j["presets"];
  if (!pr.isNull()) {
    C.nPresets = 0;
    for (JsonObjectConst p : pr) {
      if (C.nPresets >= MAX_PRESETS) break;
      Preset &q = C.presets[C.nPresets++];
      q.n = p["n"].as<String>(); sanitize(q.n, 10);
      q.az = fmodf(p["az"].as<float>(), 360.0f);
      if (q.az < 0) q.az += 360.0f;
    }
  }
  return wifiChanged;
}
bool pinFieldValid(JsonVariantConst j) {
  JsonVariantConst v = j["sec"]["pin"];
  if (v.isNull()) return true;
  String p = v.as<String>();
  if (!p.length()) return true;
  if (p.length() < 4 || p.length() > 8) return false;
  for (size_t i = 0; i < p.length(); i++) if (!isDigit(p[i])) return false;
  return true;
}
bool saveCfg() {
  JsonDocument d;
  cfgToJson(d, true);
  const char *tmp = "/settings.tmp";
  LittleFS.remove(tmp);
  File f = LittleFS.open(tmp, "w");
  if (!f) { evln("settings save failed"); return false; }
  size_t written = serializeJson(d, f);
  f.flush();
  f.close();
  if (!written || !LittleFS.rename(tmp, SETTINGS_F)) {
    LittleFS.remove(tmp);
    evln("settings save failed");
    return false;
  }
  return true;
}
void loadCfg() {
  File f = LittleFS.open(SETTINGS_F, "r");
  if (!f) return;
  JsonDocument d;
  if (deserializeJson(d, f) == DeserializationError::Ok) {
    applyJson(d.as<JsonVariantConst>());
  }
  f.close();
}

// ---------------------------------------------------------------
// Auth
// ---------------------------------------------------------------
bool originOK(AsyncWebServerRequest *r) {
  if (!r->hasHeader("Origin")) return true;  // native clients do not send Origin
  String origin = r->getHeader("Origin")->value();
  String host = r->host();
  return origin == "http://" + host || origin == "https://" + host;
}
String makeTokenUnlocked() {
  String t; t.reserve(16);
  for (int i = 0; i < 16; i++) t += "0123456789abcdef"[esp_random() & 15];
  sessions[sessN] = t;
  sessionMade[sessN] = millis();
  sessN = (sessN + 1) % 4;
  return t;
}
bool tokenOKUnlocked(const String &t) {
  if (!pinRequired) return true;
  if (t.length() != 16) return false;
  uint32_t now = millis();
  for (int i = 0; i < 4; i++) {
    if (sessions[i] == t && sessionMade[i] && now - sessionMade[i] < 24UL * 60UL * 60UL * 1000UL)
      return true;
  }
  return false;
}
bool authOK(AsyncWebServerRequest *r) {
  if (!originOK(r)) return false;
  String token;
  if (r->hasHeader("X-Auth")) token = r->getHeader("X-Auth")->value();
  else if (r->hasParam("tk")) token = r->getParam("tk")->value();
  if (!lockState(100)) return false;
  bool ok = !pinRequired || tokenOKUnlocked(token);
  unlockState();
  return ok;
}
void send401(AsyncWebServerRequest *r) { r->send(401, "application/json", "{\"err\":\"auth\"}"); }

bool wsClientOK(AsyncWebSocketClient *c) {
  if (!lockState(50)) return false;
  bool ok = !pinRequired;
  if (!ok) for (auto &a : wsAuth) if (a.id == c->id()) { ok = a.ok; break; }
  unlockState();
  return ok;
}

// ---------------------------------------------------------------
// State broadcast
// ---------------------------------------------------------------
const char *restartReason() {
  switch (esp_reset_reason()) {
    case ESP_RST_POWERON: return "power on";
    case ESP_RST_EXT: return "external reset";
    case ESP_RST_SW: return "software restart";
    case ESP_RST_PANIC: return "crash";
    case ESP_RST_INT_WDT: return "interrupt watchdog";
    case ESP_RST_TASK_WDT: return "task watchdog";
    case ESP_RST_WDT: return "watchdog";
    case ESP_RST_DEEPSLEEP: return "deep sleep wake";
    case ESP_RST_BROWNOUT: return "brownout";
    case ESP_RST_SDIO: return "SDIO reset";
    default: return "unknown";
  }
}
int currentWifiRssi() {
  // In setup mode WiFi.RSSI() describes only the upstream STA interface,
  // not the phone/laptop connected directly to our SoftAP. Read associated
  // AP clients instead so the header indicator remains useful in both modes.
  if (apMode) {
    wifi_sta_list_t clients{};
    if (esp_wifi_ap_get_sta_list(&clients) == ESP_OK && clients.num) {
      int strongest = -127;
      for (int i = 0; i < clients.num; i++) strongest = max(strongest, (int)clients.sta[i].rssi);
      return strongest;
    }
  }
  return WiFi.status() == WL_CONNECTED ? (int)WiFi.RSSI() : -127;
}

size_t buildState(char *buf, size_t n) {
  float az = azNow();
  float tv = travNow();
  if (tv < -9) tv = -9; if (tv > C.travel + 9) tv = C.travel + 9;
  const char *st = rst == R_FAULT ? "fault"
                 : (mCur != 0 || rst == R_MOVE) ? "move"
                 : rst == R_SETTLE ? "settle" : "idle";
  char tgtS[16];
  if (hasTgt) snprintf(tgtS, sizeof(tgtS), "%.0f", tgtAz);
  else strcpy(tgtS, "null");
  String ips = apMode ? WiFi.softAPIP().toString() : WiFi.localIP().toString();
  int rssi = currentWifiRssi();
  return snprintf(buf, n,
    "{\"t\":\"state\",\"az\":%.1f,\"tgt\":%s,\"trav\":%.1f,\"mov\":%d,\"st\":\"%s\","
    "\"fault\":\"%s\",\"aux\":[%d,%d,%d,%d],\"adc\":%d,\"rssi\":%d,\"heap\":%u,\"up\":%u,"
    "\"ip\":\"%s\",\"host\":\"%s\",\"ap\":%s,\"cs\":\"%s\",\"ver\":\"%s\",\"clients\":%u,"
    "\"head\":\"%s\",\"heads\":%u,\"sw\":\"antsw\",\"antPorts\":%u,\"ant\":%u,\"locked\":%s,\"reset\":\"%s\","
    "\"cal\":{\"ccwAz\":%.0f,\"travel\":%.0f,\"ready\":%s,\"feedback\":\"%s\"}}",
    az, tgtS, tv, (int)mCur, st,
    jesc(faultMsg).c_str(), auxOn[0], auxOn[1], auxOn[2], auxOn[3], adcRaw,
    rssi, (unsigned)ESP.getFreeHeap(), (unsigned)upSecs(),
    ips.c_str(), C.host.c_str(), apMode ? "true" : "false",
    jesc(C.call).c_str(), FW_VERSION, (unsigned)ws.count(),
    C.head.c_str(), (unsigned)headCount(), (unsigned)C.antPorts, (unsigned)antPort, C.controlLocked ? "true" : "false",
    restartReason(),
    C.ccwAz, C.travel, calibrationReady() ? "true" : "false", C.feedback.c_str());
}
void broadcastState() {
  if (!ws.count()) return;
  char buf[768];
  if (!lockState(5)) return;
  buildState(buf, sizeof(buf));
  unlockState();
  ws.textAll(buf);
}

// ---------------------------------------------------------------
// WebSocket
// ---------------------------------------------------------------
void queueCmd(const Cmd &c) {
  if (!cmdQ || otaInProgress || rebootAt) return;
  if (c.t == CMD_STOP) {
    if (xQueueSendToFront(cmdQ, &c, 0) != pdTRUE) {
      Cmd dropped;
      xQueueReceive(cmdQ, &dropped, 0);
      xQueueSendToFront(cmdQ, &c, 0);
    }
  } else {
    xQueueSend(cmdQ, &c, 0);
  }
}

void onWsEvent(AsyncWebSocket *s, AsyncWebSocketClient *client,
               AwsEventType type, void *arg, uint8_t *data, size_t len) {
  if (type == WS_EVT_CONNECT) {
    AsyncWebServerRequest *req = (AsyncWebServerRequest *)arg;
    if (!originOK(req)) { client->close(1008, "origin rejected"); return; }
    String presented;
    if (req->hasParam("tk")) presented = req->getParam("tk")->value();
    if (!lockState()) { client->close(1013, "busy"); return; }
    bool ok = !pinRequired || tokenOKUnlocked(presented);
    bool registered = false;
    for (auto &a : wsAuth) if (a.id == 0 || a.id == client->id()) {
      a.id = client->id(); a.ok = ok; a.head = false; registered = true; break;
    }
    char buf[768];
    buildState(buf, sizeof(buf));
    unlockState();
    if (!registered) { client->close(1013, "too many clients"); return; }
    client->text(buf);
    // replay recent events
    if (!eventMx || xSemaphoreTake(eventMx, pdMS_TO_TICKS(100)) == pdTRUE) {
      int n = min(evtCount, 12);
      for (int i = n; i > 0; i--) {
        int idx = (evtHead - i + 30) % 30;
        wsSendEvent(evts[idx], client);
      }
      if (eventMx) xSemaphoreGive(eventMx);
    }
    if (!ok) client->text("{\"t\":\"auth\"}");
  }
  else if (type == WS_EVT_DISCONNECT) {
    bool wasHead = false;
    bool stopJog = false;
    if (lockState(50)) {
      for (auto &a : wsAuth) if (a.id == client->id()) {
        wasHead = a.head; a.id = 0; a.ok = false; a.head = false;
      }
      stopJog = ws.count() == 0 && jogDir != 0;
      unlockState();
    }
    if (wasHead) evln("Shack translator disconnected");
    // stop an in-progress jog only when *every* WS client is gone — a browser
    // tab closing must not kill a LEFT/RIGHT hold from the shack translator
    if (stopJog) { Cmd c{CMD_STOP, 0, 0, false, false, 0}; queueCmd(c); }
  }
  else if (type == WS_EVT_DATA) {
    AwsFrameInfo *info = (AwsFrameInfo *)arg;
    if (!(info->final && info->index == 0 && info->len == len && info->opcode == WS_TEXT)) return;
    JsonDocument d;
    if (deserializeJson(d, data, len) != DeserializationError::Ok) return;
    const char *cs = d["c"];
    if (!cs) return;
    if (!wsClientOK(client)) { client->text("{\"t\":\"auth\"}"); return; }
    String cmd(cs);
    if (cmd == "hello") {
      String role = d["role"].as<String>();
      if (role == "head") {
        if (lockState(50)) {
          for (auto &a : wsAuth) if (a.id == client->id()) { a.head = true; break; }
          unlockState();
        }
        evln("Shack translator linked");
      }
      return;
    }
    Cmd c{};
    if      (cmd == "goto") {
      if (!d["az"].is<float>() && !d["az"].is<int>()) return;
      c.t = CMD_GOTO; c.az = d["az"].as<float>();
    }
    else if (cmd == "stop")  c.t = CMD_STOP;
    else if (cmd == "park")  c.t = CMD_PARK;
    else if (cmd == "clear") c.t = CMD_CLEAR;
    else if (cmd == "jog")  {
                              int dir = d["d"].as<int>(); if (dir != -1 && dir != 1) return;
                              c.t = CMD_JOG; c.dir = dir;
                              c.on = d["on"].as<bool>(); c.raw = d["raw"].as<bool>(); }
    else if (cmd == "aux")  {
      int idx = d["i"].as<int>(); if (idx < 0 || idx > 3) return;
      c.t = CMD_AUX; c.idx = (uint8_t)idx; c.on = d["on"].as<bool>(); }
    else if (cmd == "ant")  {
      int port = d["p"].as<int>(); if (port < 0 || port > 4) return;
      c.t = CMD_ANT; c.idx = (uint8_t)port; }
    else return;
    queueCmd(c);
  }
}

// ---------------------------------------------------------------
// HTTP API
// ---------------------------------------------------------------
typedef std::function<void(AsyncWebServerRequest *, JsonVariantConst)> JsonHandler;

void onJsonBody(AsyncWebServerRequest *r, uint8_t *data, size_t len, size_t index, size_t total) {
  if (index == 0) {
    if (total == 0 || total > 4096) return;
    r->_tempObject = calloc(total + 1, 1);
  }
  char *body = (char *)r->_tempObject;
  if (body && index + len <= total && total <= 4096)
    memcpy(body + index, data, len);
}
// takes ownership: returns accumulated body and frees the request buffer
String getBody(AsyncWebServerRequest *r) {
  String out;
  char *b = (char *)r->_tempObject;
  if (b) { out = String(b); free(b); r->_tempObject = nullptr; }
  return out;
}

struct OtaCtx {
  bool authorized;
  bool busy;
  bool begun;
  bool ended;
  bool writeOk;
  size_t written;
};

void sendCfg(AsyncWebServerRequest *r, bool okWrap) {
  if (!lockState()) { r->send(503, "application/json", "{\"err\":\"busy\"}"); return; }
  JsonDocument out;
  if (okWrap) {
    out["ok"] = 1;
    JsonDocument cfg;
    cfgToJson(cfg, false);
    out["cfg"] = cfg;
  } else {
    cfgToJson(out, false);
  }
  String s;
  serializeJson(out, s);
  unlockState();
  r->send(200, "application/json", s);
}

void setupRoutes() {
  // ---- UI ----
  server.on("/", HTTP_GET, [](AsyncWebServerRequest *r) {
    AsyncWebServerResponse *res = r->beginResponse(200, "text/html", WEBUI_GZ, WEBUI_GZ_LEN);
    res->addHeader("Content-Encoding", "gzip");
    res->addHeader("Cache-Control", "no-cache");
    r->send(res);
  });
  server.on("/manifest.webmanifest", HTTP_GET, [](AsyncWebServerRequest *r) {
    AsyncWebServerResponse *res = r->beginResponse(200, "application/manifest+json", PWA_MANIFEST, PWA_MANIFEST_LEN);
    res->addHeader("Cache-Control", "no-cache");
    r->send(res);
  });
  server.on("/sw.js", HTTP_GET, [](AsyncWebServerRequest *r) {
    AsyncWebServerResponse *res = r->beginResponse(200, "application/javascript", PWA_SERVICE_WORKER, PWA_SERVICE_WORKER_LEN);
    res->addHeader("Cache-Control", "no-cache");
    res->addHeader("Service-Worker-Allowed", "/");
    r->send(res);
  });
  server.on("/icon.svg", HTTP_GET, [](AsyncWebServerRequest *r) {
    AsyncWebServerResponse *res = r->beginResponse(200, "image/svg+xml", PWA_ICON, PWA_ICON_LEN);
    res->addHeader("Cache-Control", "public, max-age=86400");
    r->send(res);
  });
  server.on("/icon-192.png", HTTP_GET, [](AsyncWebServerRequest *r) {
    AsyncWebServerResponse *res = r->beginResponse(200, "image/png", PWA_ICON_192, PWA_ICON_192_LEN);
    res->addHeader("Cache-Control", "public, max-age=86400");
    r->send(res);
  });
  server.on("/icon-512.png", HTTP_GET, [](AsyncWebServerRequest *r) {
    AsyncWebServerResponse *res = r->beginResponse(200, "image/png", PWA_ICON_512, PWA_ICON_512_LEN);
    res->addHeader("Cache-Control", "public, max-age=86400");
    r->send(res);
  });
  // ---- status / settings ----
  server.on("/api/status", HTTP_GET, [](AsyncWebServerRequest *r) {
    char buf[768];
    if (!lockState()) { r->send(503, "application/json", "{\"err\":\"busy\"}"); return; }
    buildState(buf, sizeof(buf));
    unlockState();
    r->send(200, "application/json", buf);
  });
  server.on("/api/settings", HTTP_GET, [](AsyncWebServerRequest *r) { sendCfg(r, false); });
  server.on("/api/settings", HTTP_POST,
    [](AsyncWebServerRequest *r) {
      String body = getBody(r);
      if (!authOK(r)) { send401(r); return; }
      JsonDocument d;
      if (deserializeJson(d, body) != DeserializationError::Ok) {
        r->send(400, "application/json", "{\"err\":\"bad json\"}"); return;
      }
      JsonVariantConst curveRatio = d["cal"]["curveRatio"];
      if (!curveRatio.isNull() && (!curveRatio.is<float>() || !feedbackCurveRatioValid(curveRatio.as<float>()))) {
        r->send(422, "application/json", "{\"err\":\"Curve ratio must be a number from 0.10 to 10.00\"}"); return;
      }
      if (!pinFieldValid(d.as<JsonVariantConst>())) {
        r->send(422, "application/json", "{\"err\":\"PIN must be 4-8 digits\"}"); return;
      }
      if (!lockState()) { r->send(503, "application/json", "{\"err\":\"busy\"}"); return; }
      if (otaInProgress || rebootAt) { unlockState(); r->send(423, "application/json", "{\"err\":\"maintenance in progress\"}"); return; }
      maintenanceStop(false); // ordinary settings saves preserve antenna/accessories
      bool wifiChanged = applyJson(d.as<JsonVariantConst>());
      if (!saveCfg()) { unlockState(); r->send(500, "application/json", "{\"err\":\"settings write failed\"}"); return; }
      if (wifiChanged) {
        evln("Network settings changed — rebooting");
        scheduleReboot(1200);
      } else {
        evln("Settings saved");
      }
      unlockState();
      sendCfg(r, true);
    }, nullptr, onJsonBody);
  // ---- calibration capture ----
  server.on("/api/cal", HTTP_POST,
    [](AsyncWebServerRequest *r) {
      String body = getBody(r);
      if (!authOK(r)) { send401(r); return; }
      JsonDocument d;
      if (deserializeJson(d, body) != DeserializationError::Ok) {
        r->send(400, "application/json", "{\"err\":\"bad json\"}"); return;
      }
      String pt = d["point"].as<String>();
      if (pt != "ccw" && pt != "cw") { r->send(400, "application/json", "{\"err\":\"point\"}"); return; }
      if (!lockState()) { r->send(503, "application/json", "{\"err\":\"busy\"}"); return; }
      if (otaInProgress || rebootAt) { unlockState(); r->send(423, "application/json", "{\"err\":\"maintenance in progress\"}"); return; }
      if (!adcPrimed || mCur != 0 || mWant != 0 || jogDir != 0 || rst == R_MOVE || rst == R_SETTLE) {
        unlockState();
        r->send(409, "application/json", "{\"err\":\"rotator must be stopped\"}");
        return;
      }
      int raw = constrain((int)roundf(adcFilt), 0, 4095);
      if (pt == "ccw") { C.adcCcw = raw; C.calCcwSet = true; }
      else             { C.adcCw  = raw; C.calCwSet  = true; }
      if (C.calCcwSet && C.calCwSet && !calibrationSpanValid(C.adcCcw, C.adcCw)) {
        if (pt == "ccw") C.calCcwSet = false; else C.calCwSet = false;
        unlockState();
        r->send(422, "application/json", "{\"err\":\"calibration span too small\"}");
        return;
      }
      if (!saveCfg()) { unlockState(); r->send(500, "application/json", "{\"err\":\"calibration write failed\"}"); return; }
      bool ready = calibrationReady();
      unlockState();
      evf("Calibration: %s end = %d", pt.c_str(), raw);
      char buf[64];
      snprintf(buf, sizeof(buf), "{\"ok\":1,\"raw\":%d,\"ready\":%s}", raw, ready ? "true" : "false");
      r->send(200, "application/json", buf);
    }, nullptr, onJsonBody);
  // ---- wifi scan ----
  server.on("/api/scan", HTTP_GET, [](AsyncWebServerRequest *r) {
    if (!authOK(r)) { send401(r); return; }
    int n = WiFi.scanComplete();
    if (n == WIFI_SCAN_FAILED) { WiFi.scanNetworks(true); r->send(200, "application/json", "{\"status\":\"scanning\"}"); return; }
    if (n == WIFI_SCAN_RUNNING) { r->send(200, "application/json", "{\"status\":\"scanning\"}"); return; }
    JsonDocument d;
    JsonArray nets = d["nets"].to<JsonArray>();
    for (int i = 0; i < n && i < 20; i++) {
      JsonObject o = nets.add<JsonObject>();
      o["ssid"] = WiFi.SSID(i);
      o["rssi"] = WiFi.RSSI(i);
      o["sec"]  = WiFi.encryptionType(i) != WIFI_AUTH_OPEN;
    }
    WiFi.scanDelete();
    String s; serializeJson(d, s);
    r->send(200, "application/json", s);
  });
  // ---- login ----
  server.on("/api/login", HTTP_POST,
    [](AsyncWebServerRequest *r) {
      String body = getBody(r);
      if (!originOK(r)) { r->send(403, "application/json", "{\"err\":\"origin\"}"); return; }
      JsonDocument d;
      if (deserializeJson(d, body) != DeserializationError::Ok) {
        r->send(400, "application/json", "{\"err\":\"bad json\"}"); return;
      }
      if (!lockState()) { r->send(503, "application/json", "{\"err\":\"busy\"}"); return; }
      uint32_t now = millis();
      if (lastLoginFailT && now - lastLoginFailT > 60000) loginFails = 0;
      if (loginBlockUntil && (int32_t)(loginBlockUntil - now) > 0) {
        unlockState();
        r->send(429, "application/json", "{\"err\":\"locked; retry in one minute\"}");
        return;
      }
      if (pinRequired && d["pin"].as<String>() == C.pin) {
        loginFails = 0; lastLoginFailT = 0; loginBlockUntil = 0;
        String t = makeTokenUnlocked();
        unlockState();
        r->send(200, "application/json", "{\"token\":\"" + t + "\"}");
        return;
      }
      loginFails++;
      lastLoginFailT = now;
      if (loginFails >= 10) { loginBlockUntil = now + 60000; loginFails = 0; }
      unlockState();
      send401(r);
    }, nullptr, onJsonBody);
  // ---- events ----
  server.on("/api/events", HTTP_GET, [](AsyncWebServerRequest *r) {
    JsonDocument d;
    JsonArray a = d["events"].to<JsonArray>();
    if (eventMx && xSemaphoreTake(eventMx, pdMS_TO_TICKS(100)) != pdTRUE) {
      r->send(503, "application/json", "{\"err\":\"busy\"}"); return;
    }
    for (int i = evtCount; i > 0; i--) {
      int idx = (evtHead - i + 30) % 30;
      JsonObject o = a.add<JsonObject>();
      o["ts"] = evts[idx].ts; o["msg"] = evts[idx].msg;
    }
    String s; serializeJson(d, s);
    if (eventMx) xSemaphoreGive(eventMx);
    r->send(200, "application/json", s);
  });
  // ---- system ----
  server.on("/api/lock", HTTP_POST,
    [](AsyncWebServerRequest *r) {
      String body = getBody(r);
      if (!authOK(r)) { send401(r); return; }
      JsonDocument d;
      if (deserializeJson(d, body) != DeserializationError::Ok || !d["locked"].is<bool>()) {
        r->send(400, "application/json", "{\"err\":\"locked must be boolean\"}"); return;
      }
      if (!lockState()) { r->send(503, "application/json", "{\"err\":\"busy\"}"); return; }
      if (!pinRequired) {
        unlockState();
        r->send(409, "application/json", "{\"err\":\"set a control PIN first\"}");
        return;
      }
      if (otaInProgress || rebootAt) {
        unlockState();
        r->send(423, "application/json", "{\"err\":\"maintenance in progress\"}");
        return;
      }
      bool locked = d["locked"].as<bool>();
      C.controlLocked = locked;
      if (locked) {
        safetyStop(false);
        if (cmdQ) xQueueReset(cmdQ);
      }
      bool saved = saveCfg();
      unlockState();
      if (!saved) { r->send(500, "application/json", "{\"err\":\"lock state write failed\"}"); return; }
      r->send(200, "application/json", locked ? "{\"ok\":1,\"locked\":true}" : "{\"ok\":1,\"locked\":false}");
      evln(locked ? "Motor control locked" : "Motor control unlocked");
    }, nullptr, onJsonBody);
  server.on("/api/reboot", HTTP_POST, [](AsyncWebServerRequest *r) {
    if (!authOK(r)) { send401(r); return; }
    if (!lockState()) { r->send(503, "application/json", "{\"err\":\"busy\"}"); return; }
    if (otaInProgress) { unlockState(); r->send(423, "application/json", "{\"err\":\"update in progress\"}"); return; }
    scheduleReboot(600);
    unlockState();
    r->send(200, "application/json", "{\"ok\":1}");
    evln("Reboot requested");
  });
  server.on("/api/factory", HTTP_POST, [](AsyncWebServerRequest *r) {
    if (!authOK(r)) { send401(r); return; }
    if (!lockState()) { r->send(503, "application/json", "{\"err\":\"busy\"}"); return; }
    if (otaInProgress) { unlockState(); r->send(423, "application/json", "{\"err\":\"update in progress\"}"); return; }
    maintenanceStop();
    if (antPrefsReady) antPrefs.remove("selection");
    LittleFS.remove(SETTINGS_F);
    scheduleReboot(600);
    unlockState();
    r->send(200, "application/json", "{\"ok\":1}");
    evln("Factory reset");
  });
  server.on("/api/backup", HTTP_GET, [](AsyncWebServerRequest *r) {
    if (!authOK(r)) { send401(r); return; }
    if (!lockState()) { r->send(503, "application/json", "{\"err\":\"busy\"}"); return; }
    JsonDocument d;
    cfgToJson(d, true);
    String s; serializeJson(d, s);
    unlockState();
    AsyncWebServerResponse *res = r->beginResponse(200, "application/json", s);
    res->addHeader("Content-Disposition", "attachment; filename=meridian-backup.json");
    r->send(res);
  });
  server.on("/api/restore", HTTP_POST,
    [](AsyncWebServerRequest *r) {
      String body = getBody(r);
      if (!authOK(r)) { send401(r); return; }
      JsonDocument d;
      if (deserializeJson(d, body) != DeserializationError::Ok) {
        r->send(400, "application/json", "{\"err\":\"bad json\"}"); return;
      }
      JsonVariantConst curveRatio = d["cal"]["curveRatio"];
      if (!curveRatio.isNull() && (!curveRatio.is<float>() || !feedbackCurveRatioValid(curveRatio.as<float>()))) {
        r->send(422, "application/json", "{\"err\":\"Curve ratio must be a number from 0.10 to 10.00\"}"); return;
      }
      if (!pinFieldValid(d.as<JsonVariantConst>())) {
        r->send(422, "application/json", "{\"err\":\"PIN must be 4-8 digits\"}"); return;
      }
      if (!lockState()) { r->send(503, "application/json", "{\"err\":\"busy\"}"); return; }
      if (otaInProgress || rebootAt) { unlockState(); r->send(423, "application/json", "{\"err\":\"maintenance in progress\"}"); return; }
      maintenanceStop();
      applyJson(d.as<JsonVariantConst>());
      if (!saveCfg()) { unlockState(); r->send(500, "application/json", "{\"err\":\"settings write failed\"}"); return; }
      scheduleReboot(1200);
      unlockState();
      r->send(200, "application/json", "{\"ok\":1}");
      evln("Settings restored — rebooting");
    }, nullptr, onJsonBody);
  // ---- OTA ----
  server.on("/api/update", HTTP_POST,
    [](AsyncWebServerRequest *r) {
      OtaCtx *ctx = (OtaCtx *)r->_tempObject;
      if (!ctx) { r->send(400, "text/plain", "No firmware data"); return; }
      bool authorized = ctx->authorized;
      bool busy = ctx->busy;
      bool ok = authorized && !busy && ctx->begun && ctx->writeOk && ctx->ended &&
                ctx->written > 0 && !Update.hasError();
      String err = Update.hasError() ? String(Update.errorString()) : String("Invalid or incomplete firmware image");
      free(ctx);
      r->_tempObject = nullptr;
      if (!authorized) { send401(r); return; }
      if (busy) { r->send(423, "text/plain", "Another update or reboot is in progress"); return; }
      if (!ok) {
        if (lockState()) {
          if (Update.isRunning()) Update.abort();
          otaInProgress = false;
          maintenanceStop();
          unlockState();
        }
        evf("OTA failed: %s", err.c_str());
        r->send(400, "text/plain", err);
        return;
      }
      r->send(200, "text/plain", "OK");
      evln("Firmware updated — rebooting");
      if (lockState()) { scheduleReboot(800); unlockState(); }
      else rebootAt = millis() + 800;  // OTA start already forced every relay off
    },
    [](AsyncWebServerRequest *r, String filename, size_t index, uint8_t *data, size_t len, bool final) {
      if (index == 0) {
        OtaCtx *ctx = (OtaCtx *)calloc(1, sizeof(OtaCtx));
        r->_tempObject = ctx;
        if (!ctx) return;
        ctx->authorized = authOK(r);
        if (!ctx->authorized) return;
        if (!lockState()) { ctx->busy = true; return; }
        if (otaInProgress || rebootAt) { ctx->busy = true; unlockState(); return; }
        otaInProgress = true;
        otaLastT = millis();
        maintenanceStop();
        ctx->begun = Update.begin(UPDATE_SIZE_UNKNOWN, U_FLASH);
        ctx->writeOk = ctx->begun;
        unlockState();
        evf("OTA start: %s", filename.c_str());
      }
      OtaCtx *ctx = (OtaCtx *)r->_tempObject;
      if (!ctx || !ctx->authorized || ctx->busy || !ctx->begun) return;
      if (!lockState(1000)) { ctx->writeOk = false; return; }
      otaLastT = millis();
      if (ctx->writeOk) {
        size_t n = Update.write(data, len);
        ctx->written += n;
        if (n != len) ctx->writeOk = false;
      }
      if (final && ctx->writeOk) ctx->ended = Update.end(true);
      unlockState();
    });
  // ---- captive portal / 404 ----
  server.onNotFound([](AsyncWebServerRequest *r) {
    String h = r->host();
    // only captive-redirect requests aimed at foreign hosts while in setup-AP mode;
    // never hijack clients reaching us by LAN IP or hostname
    if (apMode && h != WiFi.softAPIP().toString() &&
        h != WiFi.localIP().toString() && !h.startsWith(C.host)) {
      r->redirect("http://" + WiFi.softAPIP().toString() + "/");
      return;
    }
    r->send(404, "application/json", "{\"err\":\"not found\"}");
  });
}

// ---------------------------------------------------------------
// Wi-Fi
// ---------------------------------------------------------------
void startAP() {
  apMode = true;
  WiFi.mode(WIFI_AP_STA);          // STA stays up so Wi-Fi scanning works in setup mode
  WiFi.softAP(AP_SSID, AP_PASS);
  dnsServer.start(53, "*", WiFi.softAPIP());
  evf("Setup AP \"%s\" (password \"%s\") — http://%s",
      AP_SSID, AP_PASS, WiFi.softAPIP().toString().c_str());
}
void wifiStart() {
  WiFi.persistent(false);
  WiFi.setSleep(false);
  WiFi.setHostname(C.host.c_str());
  if (C.ssid.length() == 0) { startAP(); return; }
  WiFi.mode(WIFI_STA);
  if (!C.dhcp && C.ip.length()) {
    IPAddress ip, gw, mask, dns;
    if (ip.fromString(C.ip) && gw.fromString(C.gw) && mask.fromString(C.mask)) {
      dns.fromString(C.dns.length() ? C.dns : C.gw);
      WiFi.config(ip, gw, mask, dns);
    }
  }
  WiFi.setAutoReconnect(true);
  WiFi.begin(C.ssid.c_str(), C.pass.c_str());
  Serial.printf("Connecting to %s", C.ssid.c_str());
  uint32_t t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < 20000) {
    delay(250);
    Serial.print(".");
  }
  Serial.println();
  if (WiFi.status() == WL_CONNECTED) {
    evf("Wi-Fi connected · %s (%d dBm)", WiFi.localIP().toString().c_str(), (int)WiFi.RSSI());
  } else {
    evln("Wi-Fi join failed — starting setup AP (will keep retrying)");
    startAP();
    WiFi.begin(C.ssid.c_str(), C.pass.c_str());
    staRetryT = millis();
  }
  if (MDNS.begin(C.host.c_str())) MDNS.addService("http", "tcp", 80);
}

// ---------------------------------------------------------------
// Status LED
// ---------------------------------------------------------------
void ledTick(uint32_t now) {
  static uint32_t last = 0;
  if (now - last < 100) return;
  last = now;
  bool blink = (now / 400) & 1;
  if (rst == R_FAULT)                 neopixelWrite(PIN_RGB_LED, blink ? 60 : 4, 0, 0);
  else if (mCur != 0)                 neopixelWrite(PIN_RGB_LED, blink ? 50 : 8, blink ? 30 : 5, 0);
  else if (apMode)                    neopixelWrite(PIN_RGB_LED, 40, 22, 0);
  else if (WiFi.status() == WL_CONNECTED) neopixelWrite(PIN_RGB_LED, 0, 12, 2);
  else                                neopixelWrite(PIN_RGB_LED, 0, 0, blink ? 30 : 4);
}

// ---------------------------------------------------------------
// Setup / loop
// ---------------------------------------------------------------
void setup() {
  Serial.begin(115200);
  const uint8_t outs[] = { PIN_RELAY_CH1, PIN_RELAY_CH2, PIN_RELAY_CH3,
                           PIN_RELAY_CH4, PIN_RELAY_CH5, PIN_RELAY_CH6 };
  // Load a known-low output latch before enabling each relay GPIO.
  for (uint8_t p : outs) { digitalWrite(p, LOW); pinMode(p, OUTPUT); }

  ledcSetup(0, 2700, 10);
  ledcAttachPin(PIN_BUZZER, 0);
  ledcWriteTone(0, 0);

  stateMx = xSemaphoreCreateMutex();
  eventMx = xSemaphoreCreateMutex();
  cmdQ = xQueueCreate(8, sizeof(Cmd));
  if (!stateMx || !eventMx || !cmdQ) {
    relaysAllOff();
    Serial.println("FATAL: RTOS resource allocation failed");
    while (true) delay(1000);
  }

  if (!LittleFS.begin(true)) Serial.println("LittleFS mount failed");
  loadCfg();
  pinRequired = C.pin.length() > 0;
  adcInit();

  memset(wsAuth, 0, sizeof(wsAuth));

  evf("MERIDIAN v%s started · %s%s%s", FW_VERSION, C.call.c_str(), C.call.length() ? " · " : "", restartReason());
  restoreAnt();
  wifiStart();

  ws.onEvent(onWsEvent);
  server.addHandler(&ws);
  setupRoutes();
  server.begin();
  evln("Web server ready");

  // Arduino-ESP32 2.x watchdog: reboot if the main control task stops feeding it.
  esp_task_wdt_init(10, true);
  esp_task_wdt_add(nullptr);
}

void loop() {
  uint32_t now = millis();

  // control loop cadence
  static uint32_t tickT = 0;
  if (lockState(5)) {
    if (otaInProgress || rebootAt) {
      // This is intentionally repeated: no asynchronous route can re-arm motion
      // while flash or reboot maintenance owns the controller.
      safetyStop(true);
      setDriveRelays(0);
    } else {
      if (now - tickT >= 20) {
        tickT = now;
        adcSample();
        Cmd c;
        while (xQueueReceive(cmdQ, &c, 0) == pdTRUE) processCmd(c);
        rotorTick();
      }
      motorTick();
    }
    unlockState();
  }

  // housekeeping
  static uint32_t bcastT = 0;
  if (now - bcastT >= 250) { bcastT = now; broadcastState(); }
  static uint32_t cleanT = 0;
  if (now - cleanT >= 1000) { cleanT = now; ws.cleanupClients(); }

  if (apMode) dnsServer.processNextRequest();

  // in AP fallback keep retrying the configured network
  if (apMode && WiFi.status() != WL_CONNECTED && staRetryT && now - staRetryT > 90000) {
    String ssid, pass;
    if (lockState(20)) { ssid = C.ssid; pass = C.pass; unlockState(); }
    if (ssid.length()) {
      staRetryT = now;
      WiFi.begin(ssid.c_str(), pass.c_str());
    }
  }
  if (apMode && WiFi.status() == WL_CONNECTED && staRetryT) {
    String ssid;
    if (lockState(20)) { ssid = C.ssid; unlockState(); }
    staRetryT = 0;
    evf("Joined \"%s\" · %s; closing setup AP", ssid.c_str(), WiFi.localIP().toString().c_str());
    dnsServer.stop();
    WiFi.softAPdisconnect(true);
    WiFi.mode(WIFI_STA);
    apMode = false;
    MDNS.end();
    if (lockState(20)) {
      String host = C.host;
      unlockState();
      if (MDNS.begin(host.c_str())) MDNS.addService("http", "tcp", 80);
    }
  }

  // Read activity and a fresh clock together under the upload callback's lock.
  // The loop-start timestamp may predate a chunk and underflow an unsigned age.
  bool otaTimedOut = false;
  if (lockState(0)) {
    if (otaInProgress && !rebootAt && otaTimeoutExpired(millis(), otaLastT)) {
      if (Update.isRunning()) Update.abort();
      otaInProgress = false;
      otaLastT = 0;
      maintenanceStop();
      otaTimedOut = true;
    }
    unlockState();
  }
  if (otaTimedOut) evln("OTA timed out; controller remains stopped");

  beepTick();
  ledTick(now);

  esp_task_wdt_reset();
  if (rebootAt && (int32_t)(now - rebootAt) > 0) { relaysAllOff(); delay(50); ESP.restart(); }
}
