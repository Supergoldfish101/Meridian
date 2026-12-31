#!/usr/bin/env python3
"""Exercise production relay/selection functions with a host-side GPIO/NVS fake."""
import os
from pathlib import Path
import subprocess
import tempfile

from host_compiler import host_compiler, host_env

ROOT = Path(__file__).parent.parent
source = (ROOT / "src/main.cpp").read_text(encoding="utf-8")


def block(marker):
    start = source.index(marker)
    opening = source.index("{", start)
    depth = 1
    end = opening + 1
    while depth:
        depth += (source[end] == "{") - (source[end] == "}")
        end += 1
    return source[start:end]


functions = "\n".join(block(marker) for marker in (
    "void relaysAllOff() {", "void safetyStop(bool", "void maintenanceStop(bool",
    "void rememberAnt() {", "void applyAnt(uint8_t port) {", "void restoreAnt() {",
    "void applyAux(uint8_t idx, bool on) {"))
profile = block("if ((ports == 1 || ports == 2 || ports == 4)")
settings_route = source[source.index('server.on("/api/settings", HTTP_POST'):source.index('// ---- calibration capture ----')]
assert "maintenanceStop(false)" in settings_route
assert 'if (antPrefsReady) antPrefs.remove("selection");' in source
assert source.index("  loadCfg();") < source.index("  restoreAnt();") < source.index("  wifiStart();")

prefix = r'''
#include <cassert>
#include <cstdint>
#include <string>
#include <cstdio>
using String = std::string;
constexpr int LOW=0, HIGH=1;
struct Aux { String name; };
struct Config { uint8_t antPorts=1; Aux aux[5]; } C;
const uint8_t ANT_PINS[4]={3,4,5,6};
int gpio[7]={};
bool auxOn[4]={};
uint8_t antPort=0;
int writes=0, queueResets=0, coilWrites=0;
bool failNvs=false;
struct Preferences {
  uint16_t selection=0xffff;
  bool begin(const char*,bool) { return true; }
  uint16_t getUShort(const char*,uint16_t) { return selection; }
  size_t putUShort(const char*,uint16_t v) {
    ++writes; if(failNvs) return 0; selection=v; return sizeof(v);
  }
} antPrefs;
bool antPrefsReady=false;
enum {R_IDLE,R_FAULT}; int rst=R_IDLE, jogDir=0;
bool jogRaw=false,hasTgt=false;
String faultMsg;
bool motor=false; void motorAllOff(){motor=false;}
int cmdQ=1;
void xQueueReset(int){++queueResets;}
void digitalWrite(int pin,int level){gpio[pin]=level;++coilWrites;}
void evln(const String&){}
void evf(const char*,...){}
'''
tests = r'''
void configureProfile(int ports) PROFILE
void reboot() {
  antPrefsReady=false; antPort=0;
  for(int i=0;i<4;++i) {gpio[ANT_PINS[i]]=0;auxOn[i]=false;}
  restoreAnt();
}
int main() {
  restoreAnt(); assert(antPort==1 && gpio[3]==LOW);
  applyAnt(2); assert(antPort==2 && gpio[3]==HIGH);
  int savedWrites=writes;
  applyAnt(2); assert(writes==savedWrites);
  applyAux(1,true); assert(gpio[4]==HIGH);
  motor=true; jogDir=1; hasTgt=true;
  maintenanceStop(false);
  assert(!motor && !jogDir && !hasTgt && queueResets==1);
  assert(antPort==2 && gpio[3]==HIGH && gpio[4]==HIGH && auxOn[1]);
  configureProfile(1); assert(antPort==2 && gpio[3]==HIGH && gpio[4]==HIGH);
  savedWrites=coilWrites;
  for(uint8_t p: {0,3,4,255}) applyAnt(p);
  assert(antPort==2 && gpio[3]==HIGH && coilWrites==savedWrites);
  maintenanceStop(); assert(antPort==1 && gpio[3]==LOW && gpio[4]==LOW);
  assert(antPrefs.selection==0x0102);
  reboot(); assert(antPort==2 && gpio[3]==HIGH && !auxOn[1]);
  configureProfile(2); assert(antPort==0 && gpio[3]==LOW && gpio[4]==LOW);
  applyAnt(2); applyAux(2,true);
  maintenanceStop(false); configureProfile(2);
  assert(antPort==2 && gpio[4]==HIGH && gpio[5]==HIGH);
  reboot(); assert(antPort==2 && gpio[4]==HIGH && gpio[5]==LOW);
  applyAnt(0); reboot(); assert(antPort==0 && gpio[3]==LOW && gpio[4]==LOW);
  applyAnt(2); applyAnt(3); assert(antPort==2 && gpio[4]==HIGH);
  configureProfile(4); applyAnt(4); reboot(); assert(antPort==4 && gpio[6]==HIGH);
  // A saved selection from a different wiring profile must not energize outputs.
  C.antPorts=2; reboot(); assert(antPort==0 && gpio[6]==LOW);
  C.antPorts=1; antPrefs.selection=0x0104; reboot(); assert(antPort==1);
  applyAnt(2); failNvs=true; applyAnt(1);
  assert(antPort==1 && gpio[3]==LOW && antPrefs.selection==0x0102);
  puts("Antenna relay, settings, restart and profile regressions passed.");
}
'''.replace("PROFILE", "{ " + profile + " }")

compiler = host_compiler()
if not compiler:
    raise SystemExit("Set MERIDIAN_TEST_CXX to a native g++, clang++, or zig compiler.")
env = host_env(compiler)
with tempfile.TemporaryDirectory(prefix="meridian-antenna-") as tmp:
    cpp = Path(tmp) / "test.cpp"
    exe = Path(tmp) / ("test.exe" if os.name == "nt" else "test")
    cpp.write_text(prefix + functions + tests, encoding="utf-8")
    subprocess.run([*compiler, "-std=c++17", "-Wall", "-Wextra", str(cpp), "-o", str(exe)], env=env, check=True)
    subprocess.run([str(exe)], env=env, check=True)
