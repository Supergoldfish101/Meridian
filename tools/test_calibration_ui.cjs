// Regression: calibration recovery remains reachable with stale endpoints.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const vm = require('node:vm');
const path = require('node:path');
const html = fs.readFileSync(path.join(__dirname, '../web/index.html'), 'utf8');
const firmware = fs.readFileSync(path.join(__dirname, '../src/main.cpp'), 'utf8');
const stateHandler = html.match(/function onState\(m\)\{[\s\S]*?\n\}/)[0];
const clearHandler = html.match(/\$\("clearBtn"\)\.onclick=.*?;\};/)[0];
const elements = new Map();
const $ = id => {
  if (!elements.has(id)) elements.set(id, {
    disabled: false, style: {}, textContent: '', classList: {toggle() {}}
  });
  return elements.get(id);
};
const calls = [];
const chimes = [];
const context = {S: {}, CFG: null, $, document: {body: {classList: {toggle() {}}}},
  stateSeen: false, playArrivalChime: () => chimes.push('arrival'),
  stopAllJog: value => calls.push(['stop', value]), send: command => calls.push(command)};
for (const name of ['updChrome', 'updChip', 'updTravel', 'updAux', 'updAnt', 'updDiag']) context[name] = () => {};
vm.createContext(context);
vm.runInContext(html.slice(html.indexOf('function parkEnabled()'), html.indexOf('$("parkBtn").onclick=requestPark;')) + '\n' + stateHandler + '\n' + clearHandler, context);
context.onState({adc: 1717, cal: {ready: true}, locked: false, mov: 0, trav: 450,
  st: 'fault', fault: 'feedback outside calibrated range'});
assert.equal($('calClearBtn').style.display, '');
assert.match($('calFault').textContent, /feedback outside calibrated range/);
for (const id of ['rawCw', 'rawCcw', 'goBtn', 'cwBtn']) assert.equal($(id).disabled, true);
for (const id of ['capCcw', 'capCw']) assert.equal($(id).disabled, false);
$('calClearBtn').onclick();
assert.equal(JSON.stringify(calls), JSON.stringify([['stop', true], {c: 'clear'}]));
context.onState({st: 'idle', fault: ''});
for (const id of ['rawCw', 'rawCcw']) assert.equal($(id).disabled, false);
assert.equal($('calClearBtn').style.display, 'none');
context.onState({locked: true});
for (const id of ['rawCw', 'rawCcw']) assert.equal($(id).disabled, true);
console.log('Calibration fault recovery UI regression passed.');

// Browser arrival audio fires only for a completed settle, never initial state or STOP.
assert.equal(chimes.length, 0);
Object.assign(context.S, {st: 'settle', tgt: 123, locked: false, mov: 0, trav: 200,
  cal: {ready: true}});
context.stateSeen = true;
context.onState({st: 'idle', tgt: null});
assert.equal(chimes.length, 1);
Object.assign(context.S, {st: 'move', tgt: 200});
context.onState({st: 'idle', tgt: null});
assert.equal(chimes.length, 1);
assert.match(html, /function playArrivalChime\(\)/);
assert.match(html, /prevSt==="settle"&&prevTgt!=null&&S\.st==="idle"&&S\.tgt==null/);
console.log('Browser arrival chime regression passed.');

// ADC response remains fast while active and is strongly smoothed while idle.
assert.match(firmware, /bool active = mCur != 0 \|\| mWant != 0 \|\| jogDir != 0/);
assert.match(firmware, /active \? 0\.30f : 0\.05f/);
console.log('Adaptive ADC filtering regression passed.');

// Wi-Fi signal bars use real station RSSI; AP/disconnected mode is unavailable.
assert.match(firmware, /esp_wifi_ap_get_sta_list\(&clients\)/);
assert.match(firmware, /clients\.sta\[i\]\.rssi/);
assert.match(firmware, /int rssi = currentWifiRssi\(\)/);
assert.match(html, /function wifiSignal\(rssi\)/);
assert.match(html, /id="rssiLbl"/);
assert.match(html, /#rssiSvg rect\.on\{fill:var\(--green\)\}/);
const signalBody = html.match(/function wifiSignal\(rssi\)\{[\s\S]*?\n\}/)[0];
vm.runInContext(signalBody, context);
assert.deepEqual({...context.wifiSignal(-50)}, {bars: 4, label: 'Excellent', dbm: -50});
assert.equal(context.wifiSignal(-60).bars, 3);
assert.equal(context.wifiSignal(-70).bars, 2);
assert.equal(context.wifiSignal(-80).bars, 1);
assert.equal(context.wifiSignal(-95).bars, 1);
assert.equal(context.wifiSignal(0).bars, 0);
assert.equal(context.wifiSignal(-127).bars, 0);
console.log('Wi-Fi RSSI indicator regression passed.');

// Regression: online idle is green; disconnect and fault never retain idle styling.
const chipHandler = html.slice(html.indexOf('function updChip()'), html.indexOf('function updTravel()'));
const linkHandler = html.match(/function setLink\(on\)\{[^\n]+/)[0];
const chips = new Map();
const chipElement = id => {
  if (!chips.has(id)) {
    const el = {className: '', style: {}, textContent: ''};
    el.classList = {add(name) { el.className += ' ' + name; }, toggle() {}};
    chips.set(id, el);
  }
  return chips.get(id);
};
const status = {S: {st: 'idle', mov: 0, locked: false, tgt: null}, CFG: null,
  linked: true, SIM: false, $: chipElement};
vm.createContext(status);
vm.runInContext(chipHandler + '\n' + linkHandler, status);
status.updChip();
assert.match(chipElement('stChip').className, /\bidle\b/);
assert.equal(chipElement('stTxt').textContent, 'Idle');
status.linked = false; status.setLink(false);
assert.equal(chipElement('stChip').className, 'stchip');
assert.equal(chipElement('stTxt').textContent, 'Offline');
status.linked = true; status.setLink(true);
assert.match(chipElement('stChip').className, /\bidle\b/);
for (const [state, style] of [
  [{st:'fault', fault:'test'}, 'fault'],
  [{st:'idle', mov:1}, 'move'],
  [{mov:0, st:'settle'}, 'move'],
  [{st:'idle', locked:true}, 'locked']
]) {
  Object.assign(status.S, state); status.updChip();
  assert.match(chipElement('stChip').className, new RegExp('\\b' + style + '\\b'));
  assert.doesNotMatch(chipElement('stChip').className, /\bidle\b/);
}
console.log('Connection and idle-status regression passed.');

// Park is opt-in; hidden controls and the keyboard handler share the same gate.
calls.length = 0;
context.CFG = {ui: {parkAz: 180}};
context.updateParkControl(); context.requestPark();
assert.equal($('parkBtn').style.display, 'none');
assert.equal(calls.length, 0);
context.CFG.ui.parkEnabled = true;
context.updateParkControl(); context.requestPark();
assert.equal($('parkBtn').style.display, '');
assert.equal(JSON.stringify(calls), JSON.stringify([['stop', false], {c:'park'}]));
context.CFG.ui.parkEnabled = false;
calls.length = 0; context.updateParkControl(); context.requestPark();
assert.equal($('parkBtn').style.display, 'none');
assert.equal(calls.length, 0);
console.log('Optional Park control regression passed.');

// Antenna buttons are true toggles; no separate all-off control is needed.
assert.doesNotMatch(html, />\s*(?:All off|Antennas off)\s*</i);
assert.match(html, /b\.onclick=\(\)=>send\(\{c:"ant",p:isAbProfile\(\)\?p:\(S\.ant\|\|0\)===p\?0:p\}\)/);
assert.match(html, /b\.setAttribute\("aria-pressed",on\?"true":"false"\)/);
console.log('Antenna toggle regression passed.');

// A single Form C relay offers two antenna states and leaves CH4-CH6 as accessories.
assert.match(html, /<option value="1">A\/B selector on CH3 \+ 3 accessories<\/option>/);
assert.match(html, /function antPortCount\(\)\{return outputProfile\(\)===4\?4:2;\}/);
assert.match(html, /const first=profile===1\?1:2/);
assert.match(html, /nameIdx=profile===1\?i\+1:i/);
assert.match(html, /id="outField4" style="display:none"/);
assert.match(firmware, /if \(C\.antPorts == 1\)[\s\S]*?bool on = port == 2;[\s\S]*?digitalWrite\(ANT_PINS\[0\], on \? HIGH : LOW\)/);
assert.match(firmware, /idx < \(ab \? 1 : 2\)/);
console.log('A/B selector profile regression passed.');

// Wiring guide filters at the ADC pin and keeps configurable output wiring neutral.
assert.match(html, /100 nF · IO4 SIDE/);
assert.match(html, /100 nF ceramic<\/td><td>IO4 → GND/);
assert.match(html, /CONFIGURABLE LOADS/);
assert.match(html, /CH3–CH6 are intentionally shown without fixed external wiring/);
assert.doesNotMatch(html, /12 V\+ · CH3–CH6 COM/);
assert.doesNotMatch(html, />P1<\/text>/);
console.log('Generic output and ADC-filter wiring regression passed.');

// Accessories share the antenna button treatment and sit inside its card.
assert.doesNotMatch(html, /id="auxCard"/);
assert.match(html, /id="antCard"[\s\S]*id="auxSection"[\s\S]*id="auxRows"/);
assert.match(html, /const b=document\.createElement\("button"\);b\.className="btn";b\.dataset\.i=i/);
assert.match(html, /name=configuredOutputName\(nameIdx\);if\(!name\)continue/);
assert.match(html, /section\.style\.display=rows\.children\.length\?"":"none"/);
console.log('Accessory button layout regression passed.');

// PIN presence is reported without returning or displaying the secret PIN.
const pinStatusHandler = html.match(/function syncPinStatus\(\)\{[\s\S]*?\n\}/)[0];
vm.runInContext(pinStatusHandler, context);
context.CFG = {sec: {pinSet: true}}; context.syncPinStatus();
assert.equal($('pinStatus').textContent, 'PIN set');
assert.match($('pinSet').placeholder, /PIN set/);
assert.equal($('pinSave').textContent, 'Change PIN');
assert.equal($('pinClear').disabled, false);
context.CFG.sec.pinSet = false; context.syncPinStatus();
assert.equal($('pinStatus').textContent, 'Not set');
assert.equal($('pinClear').disabled, true);
console.log('PIN status regression passed.');

// Preset tiles track the jog control height at desktop and mobile breakpoints.
assert.match(html, /\.pre\{[^}]*height:48px;[^}]*display:flex/);
assert.match(html, /\.jog-row \.btn\{height:50px\}[\s\S]*\.pre\{height:50px\}/);
console.log('Preset height regression passed.');

// Lock shares the target row with Go; the optional lower row collapses when unused.
assert.match(html, /id="tgtIn"[\s\S]*id="goBtn"[\s\S]*id="lockBtn"[\s\S]*<\/div>\s*<div class="jog-row">/);
assert.match(html, /id="secondaryActions" style="display:none"/);
assert.match(html, /secondaryActions"\)\.style\.display=parkEnabled\(\)\|\|S\.st==="fault"\?"flex":"none"/);
console.log('Compact lock placement regression passed.');

// Restart diagnostics remain useful with current and older firmware.
const diagContext = {S: {up: 3661, reset: 'brownout'}};
vm.createContext(diagContext);
vm.runInContext(html.slice(html.indexOf('const DIAG='), html.indexOf('function buildDiag()')), diagContext);
assert.equal(vm.runInContext('DIAG.find(([name])=>name==="Uptime")[1]()', diagContext), '1h 1m 1s');
assert.equal(vm.runInContext('DIAG.find(([name])=>name==="Last restart")[1]()', diagContext), 'brownout');
delete diagContext.S.reset;
assert.equal(vm.runInContext('DIAG.find(([name])=>name==="Last restart")[1]()', diagContext), 'unavailable');
console.log('Restart diagnostics regression passed.');

// Header menu can collapse, exposes its state, and remembers the preference.
assert.match(html, /id="navToggle"[^>]*aria-controls="tabs"[^>]*aria-expanded="true"/);
assert.match(html, /body\.nav-collapsed nav\{display:none\}/);
assert.match(html, /setNavCollapsed\(localStorage\.getItem\("mnav"\)==="1"\)/);
assert.match(html, /localStorage\.setItem\("mnav",collapsed\?"1":"0"\)/);
console.log('Collapsible header navigation regression passed.');

// Hiding or minimizing the window releases a held jog but never stops a heading move.
const jogContext = {sent: [], linked: true, document: {querySelectorAll: () => []}};
jogContext.send = m => jogContext.sent.push(m.c);
vm.createContext(jogContext);
vm.runInContext(html.slice(html.indexOf('let pointerJog=null'), html.indexOf('function holdBtn(')), jogContext);
vm.runInContext(html.match(/function releaseHeldJog\(\)\{[^\n]*\}/)[0], jogContext);
vm.runInContext('releaseHeldJog()', jogContext);
assert.deepEqual(jogContext.sent, []);
vm.runInContext('pointerJog={dir:1};releaseHeldJog()', jogContext);
assert.deepEqual(jogContext.sent, ['stop']);
vm.runInContext('kJog=-1;releaseHeldJog()', jogContext);
assert.deepEqual(jogContext.sent, ['stop', 'stop']);
for (const event of ['addEventListener("blur",releaseHeldJog)', 'addEventListener("pagehide",releaseHeldJog)',
  'if(document.hidden)releaseHeldJog()']) assert.ok(html.includes(event), event);
console.log('Hidden-window heading move regression passed.');
