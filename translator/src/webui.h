#pragma once
// Compact setup page for the shack translator. Served at /.
static const char SETUP_HTML[] PROGMEM = R"HTML(
<!DOCTYPE html><html lang="en"><head>
<meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>MERIDIAN Head</title>
<style>
:root{--bg:#0d0f12;--panel:#15181d;--line:#262c35;--ink:#dde2ea;--ink2:#98a2b1;--ink3:#5f6a79;--amber:#f0a63c;--green:#3ecf8e;--red:#e5484d}
*{box-sizing:border-box}body{margin:0;background:var(--bg);color:var(--ink);font:14px/1.45 system-ui,sans-serif}
header{padding:16px 20px;border-bottom:1px solid var(--line);display:flex;align-items:center;gap:12px}
header b{letter-spacing:.18em;font-size:13px}
.chip{font-size:11px;letter-spacing:.08em;text-transform:uppercase;border:1px solid var(--line);border-radius:6px;padding:3px 8px;color:var(--ink2)}
.chip.on{color:var(--green);border-color:#2a6}
main{max-width:520px;margin:0 auto;padding:16px;display:flex;flex-direction:column;gap:14px}
.card{background:var(--panel);border:1px solid var(--line);border-radius:12px;padding:16px}
h2{margin:0 0 12px;font-size:11px;letter-spacing:.16em;text-transform:uppercase;color:var(--ink3)}
label{display:block;font-size:11px;color:var(--ink3);margin:8px 0 4px}
input,select{width:100%;background:#0a0c0f;border:1px solid var(--line);color:var(--ink);border-radius:8px;padding:8px 10px}
.row{display:flex;gap:10px}.row>*{flex:1}
button{background:#1b1f26;border:1px solid var(--line);color:var(--ink);border-radius:8px;padding:8px 12px;cursor:pointer}
button.pri{background:var(--amber);border-color:var(--amber);color:#1a1208;font-weight:700}
.kv{display:grid;grid-template-columns:140px 1fr;gap:6px 12px;font-size:13px;color:var(--ink2)}
.kv b{color:var(--ink);font-weight:600}
.hint{font-size:12px;color:var(--ink3);margin-top:8px}
#scan{margin-top:8px}#scan button{display:block;width:100%;text-align:left;margin-top:4px}
</style></head><body>
<header>
  <b>MERIDIAN HEAD</b>
  <span class="chip" id="link">…</span>
  <span class="chip" id="wifi">…</span>
</header>
<main>
  <div class="card">
    <h2>Status</h2>
    <div class="kv">
      <span>Garage</span><b id="stHost">—</b>
      <span>Azimuth</span><b id="stAz">—</b>
      <span>Travel</span><b id="stTrav">—</b>
      <span>Buttons</span><b id="stBtn">idle</b>
    </div>
  </div>
  <div class="card">
    <h2>Network</h2>
    <label>Wi-Fi SSID</label><input id="ssid">
    <label>Password</label><input id="pass" type="password" placeholder="unchanged">
    <div class="row" style="margin-top:10px"><button id="scanBtn">Scan</button><button class="pri" id="saveNet">Save &amp; join</button></div>
    <div id="scan"></div>
  </div>
  <div class="card">
    <h2>Garage controller</h2>
    <label>Hostname or IP</label><input id="garage" placeholder="rotor.local">
    <label>Control PIN (if set on garage)</label><input id="pin" inputmode="numeric" maxlength="8" placeholder="unchanged">
    <label style="display:flex;gap:8px;align-items:center;margin-top:10px">
      <input type="checkbox" id="invert" style="width:auto"> Invert LEFT/RIGHT
    </label>
    <div class="hint">Same network as the Waveshare. Default mDNS name is rotor.local.</div>
    <div class="row" style="margin-top:10px"><button class="pri" id="saveGar">Save garage</button><button id="clearPin">Clear stored PIN</button></div>
  </div>
  <div class="card"><h2>Analog meter</h2>
    <div class="hint">Not electrically driven by this revision. Pins 2–3 of the Yaesu box must remain disconnected from the ESP; see WIRING.md. The web dashboard remains the heading display.</div>
  </div>
</main>
<script>
const $=id=>document.getElementById(id);
async function api(p,opt){const r=await fetch(p,opt);if(!r.ok)throw 0;return r.json();}
function fill(c){
  $("ssid").value=c.ssid||"";$("garage").value=c.garage||"rotor.local";
  $("invert").checked=!!c.invert;
}
function st(s){
  $("link").textContent=s.linked?"linked":"offline";
  $("link").classList.toggle("on",!!s.linked);
  $("wifi").textContent=s.ap?"setup AP":(s.ip||"wifi");
  $("stHost").textContent=s.garage||"—";
  $("stAz").textContent=s.az==null?"—":s.az.toFixed(1)+"°";
  $("stTrav").textContent=s.trav==null?"—":s.trav.toFixed(1)+"°";
  $("stBtn").textContent=s.btn||"idle";
}
async function boot(){const c=await api("/api/settings");fill(c);poll();}
async function poll(){try{st(await api("/api/status"));}catch(e){}$("link");setTimeout(poll,800);}
$("scanBtn").onclick=async()=>{
  $("scan").innerHTML="Scanning…";
  try{let r=await api("/api/scan");let n=0;
    while(r.status==="scanning"&&n++<12){await new Promise(x=>setTimeout(x,700));r=await api("/api/scan");}
    $("scan").innerHTML="";
    (r.nets||[]).forEach(x=>{const b=document.createElement("button");
      b.textContent=x.ssid+"  "+x.rssi+" dBm";b.onclick=()=>$("ssid").value=x.ssid;
      $("scan").appendChild(b);});
  }catch(e){$("scan").textContent="scan failed";}};
$("saveNet").onclick=async()=>{
  await api("/api/settings",{method:"POST",headers:{"Content-Type":"application/json"},
    body:JSON.stringify({ssid:$("ssid").value,pass:$("pass").value})});
  alert("Saved — joining Wi-Fi");};
$("saveGar").onclick=async()=>{
  const body={garage:$("garage").value,invert:$("invert").checked};if($("pin").value)body.pin=$("pin").value;
  await api("/api/settings",{method:"POST",headers:{"Content-Type":"application/json"},
    body:JSON.stringify(body)});$("pin").value="";alert("Garage saved");};
$("clearPin").onclick=async()=>{await api("/api/settings",{method:"POST",headers:{"Content-Type":"application/json"},
  body:JSON.stringify({pin:""})});$("pin").value="";alert("Stored garage PIN cleared");};
boot();
</script></body></html>
)HTML";
