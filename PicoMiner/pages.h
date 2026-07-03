#pragma once
#include <Arduino.h>

// Shared style: token-based, light/dark via prefers-color-scheme.
// Values wear text ink; status is icon + label, never color alone.

static const char PAGE_SETUP[] PROGMEM = R"HTML(<!DOCTYPE html>
<html lang="en"><head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>picominer setup</title>
<style>
:root{
  --page:#f9f9f7;--surface:#fcfcfb;--ink:#0b0b0b;--ink2:#52514e;--muted:#898781;
  --line:#e1e0d9;--border:rgba(11,11,11,.10);--accent:#2a78d6;--good:#006300;
}
@media (prefers-color-scheme:dark){:root{
  --page:#0d0d0d;--surface:#1a1a19;--ink:#fff;--ink2:#c3c2b7;--muted:#898781;
  --line:#2c2c2a;--border:rgba(255,255,255,.10);--accent:#3987e5;--good:#0ca30c;
}}
*{box-sizing:border-box;margin:0}
body{font-family:system-ui,-apple-system,"Segoe UI",sans-serif;background:var(--page);
  color:var(--ink);display:flex;justify-content:center;padding:24px 16px;min-height:100vh}
main{width:100%;max-width:420px}
h1{font-size:20px;font-weight:650;margin-bottom:2px}
.sub{color:var(--ink2);font-size:13px;margin-bottom:20px}
.card{background:var(--surface);border:1px solid var(--border);border-radius:10px;padding:16px;margin-bottom:14px}
h2{font-size:12px;font-weight:600;text-transform:uppercase;letter-spacing:.05em;color:var(--muted);margin-bottom:10px}
.net{display:flex;justify-content:space-between;align-items:center;width:100%;padding:10px 8px;
  border:0;border-bottom:1px solid var(--line);background:none;color:var(--ink);
  font:inherit;font-size:14px;cursor:pointer;text-align:left}
.net:last-child{border-bottom:0}
.net:hover{color:var(--accent)}
.net .rssi{color:var(--muted);font-size:12px}
label{display:block;font-size:13px;color:var(--ink2);margin:12px 0 4px}
input{width:100%;padding:10px;border:1px solid var(--border);border-radius:8px;
  background:var(--page);color:var(--ink);font:inherit;font-size:15px}
input:focus{outline:2px solid var(--accent);outline-offset:-1px}
button.primary{width:100%;margin-top:16px;padding:12px;border:0;border-radius:8px;
  background:var(--accent);color:#fff;font:inherit;font-size:15px;font-weight:600;cursor:pointer}
#msg{margin-top:12px;font-size:14px;color:var(--good);display:none}
</style></head><body><main>
<h1>picominer</h1>
<p class="sub">Duino-Coin miner &middot; first-time setup</p>
<div class="card">
  <h2>Nearby networks</h2>
  <div id="nets"><span class="sub">Scanning&hellip;</span></div>
</div>
<div class="card">
  <h2>Connect to your WiFi</h2>
  <form id="f">
    <label for="ssid">Network name (SSID)</label>
    <input id="ssid" name="ssid" required autocomplete="off">
    <label for="pass">Password</label>
    <input id="pass" name="pass" type="password" autocomplete="off">
    <button class="primary" type="submit">Save &amp; connect</button>
  </form>
  <p id="msg"></p>
</div>
<script>
fetch('/api/scan').then(r=>r.json()).then(list=>{
  const box=document.getElementById('nets');box.innerHTML='';
  if(!list.length){box.innerHTML='<span class="sub">No networks found. Type the name manually below.</span>';return}
  list.forEach(n=>{
    const b=document.createElement('button');b.type='button';b.className='net';
    b.innerHTML='<span></span><span class="rssi"></span>';
    b.firstChild.textContent=n.ssid;
    b.lastChild.textContent=n.rssi+' dBm'+(n.open?' · open':'');
    b.onclick=()=>{document.getElementById('ssid').value=n.ssid;document.getElementById('pass').focus()};
    box.appendChild(b);
  });
}).catch(()=>{document.getElementById('nets').innerHTML='<span class="sub">Scan unavailable.</span>'});
document.getElementById('f').onsubmit=e=>{
  e.preventDefault();
  const d=new URLSearchParams(new FormData(e.target));
  fetch('/save',{method:'POST',body:d}).then(r=>r.text()).then(()=>{
    const m=document.getElementById('msg');m.style.display='block';
    m.textContent='Saved. Rebooting — reconnect to your home WiFi, then open http://picominer.local';
  });
};
</script>
</main></body></html>)HTML";

static const char PAGE_DASH[] PROGMEM = R"HTML(<!DOCTYPE html>
<html lang="en"><head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>picominer</title>
<style>
:root{
  --page:#f9f9f7;--surface:#fcfcfb;--ink:#0b0b0b;--ink2:#52514e;--muted:#898781;
  --line:#e1e0d9;--border:rgba(11,11,11,.10);--accent:#2a78d6;
  --good:#0ca30c;--goodtext:#006300;--warn:#fab219;--crit:#d03b3b;
}
@media (prefers-color-scheme:dark){:root{
  --page:#0d0d0d;--surface:#1a1a19;--ink:#fff;--ink2:#c3c2b7;--muted:#898781;
  --line:#2c2c2a;--border:rgba(255,255,255,.10);--accent:#3987e5;--goodtext:#0ca30c;
}}
*{box-sizing:border-box;margin:0}
body{font-family:system-ui,-apple-system,"Segoe UI",sans-serif;background:var(--page);
  color:var(--ink);display:flex;justify-content:center;padding:24px 16px}
main{width:100%;max-width:640px}
header{display:flex;justify-content:space-between;align-items:baseline;margin-bottom:4px}
h1{font-size:20px;font-weight:650}
#state{font-size:13px;color:var(--ink2)}
#state .dot{font-size:11px;margin-right:4px}
.sub{color:var(--muted);font-size:12px;margin-bottom:18px}
.banner{background:var(--surface);border:1px solid var(--warn);border-radius:10px;
  padding:12px 14px;font-size:14px;margin-bottom:14px;display:none}
.tiles{display:grid;grid-template-columns:repeat(auto-fill,minmax(140px,1fr));gap:10px;margin-bottom:14px}
.tile{background:var(--surface);border:1px solid var(--border);border-radius:10px;padding:12px 14px}
.tile .k{font-size:11px;font-weight:600;text-transform:uppercase;letter-spacing:.05em;color:var(--muted)}
.tile .v{font-size:22px;font-weight:650;margin-top:4px;color:var(--ink)}
.tile .u{font-size:12px;font-weight:400;color:var(--ink2);margin-left:2px}
.card{background:var(--surface);border:1px solid var(--border);border-radius:10px;padding:16px;margin-bottom:14px}
h2{font-size:12px;font-weight:600;text-transform:uppercase;letter-spacing:.05em;color:var(--muted);margin-bottom:10px}
table{width:100%;border-collapse:collapse;font-size:13px}
td{padding:6px 4px;border-bottom:1px solid var(--line);color:var(--ink2)}
td:last-child{text-align:right;color:var(--ink);font-variant-numeric:tabular-nums}
tr:last-child td{border-bottom:0}
label{display:block;font-size:13px;color:var(--ink2);margin:12px 0 4px}
input,select{width:100%;padding:10px;border:1px solid var(--border);border-radius:8px;
  background:var(--page);color:var(--ink);font:inherit;font-size:15px}
input:focus,select:focus{outline:2px solid var(--accent);outline-offset:-1px}
button{padding:10px 16px;border:0;border-radius:8px;font:inherit;font-size:14px;font-weight:600;cursor:pointer}
button.primary{background:var(--accent);color:#fff;width:100%;margin-top:16px;padding:12px}
button.ghost{background:none;border:1px solid var(--border);color:var(--ink2)}
button.danger{background:none;border:1px solid var(--crit);color:var(--crit)}
.row{display:flex;gap:10px;margin-top:6px}
#saved{font-size:13px;color:var(--goodtext);margin-top:10px;display:none}
</style></head><body><main>
<header><h1>picominer</h1><span id="state"><span class="dot">&#9679;</span><span id="stateTxt">&hellip;</span></span></header>
<p class="sub" id="meta">&nbsp;</p>
<div class="banner" id="banner">&#9888;&#65039; Mining is idle &mdash; set your Duino-Coin username in Settings below to start.</div>
<div class="tiles">
  <div class="tile"><div class="k">Hashrate</div><div class="v"><span id="hr">&ndash;</span><span class="u">kH/s</span></div></div>
  <div class="tile"><div class="k">Accepted</div><div class="v" id="acc">&ndash;</div></div>
  <div class="tile"><div class="k">Rejected</div><div class="v" id="rej">&ndash;</div></div>
  <div class="tile"><div class="k">Difficulty</div><div class="v" id="diff">&ndash;</div></div>
</div>
<div class="card"><h2>Device</h2><table>
  <tr><td>Pool</td><td id="pool">&ndash;</td></tr>
  <tr><td>Per-core hashrate</td><td id="cores">&ndash;</td></tr>
  <tr><td>Last share</td><td id="last">&ndash;</td></tr>
  <tr><td>Blocks found</td><td id="blocks">&ndash;</td></tr>
  <tr><td>Uptime</td><td id="up">&ndash;</td></tr>
  <tr><td>WiFi signal</td><td id="rssi">&ndash;</td></tr>
  <tr><td>Chip temperature</td><td id="temp">&ndash;</td></tr>
  <tr><td>IP address</td><td id="ip">&ndash;</td></tr>
</table></div>
<div class="card"><h2>Settings</h2>
<form id="f">
  <label for="username">Duino-Coin username</label>
  <input id="username" name="username" autocomplete="off" placeholder="your wallet username">
  <label for="mining_key">Mining key (only if set on your account)</label>
  <input id="mining_key" name="mining_key" type="password" autocomplete="off">
  <label for="rig_name">Rig name (shown in the wallet)</label>
  <input id="rig_name" name="rig_name" autocomplete="off" placeholder="PicoMiner">
  <label for="tier">Difficulty tier</label>
  <select id="tier" name="tier">
    <option>AVR</option><option>ESP8266</option><option>ESP8266H</option>
    <option>ESP32S</option><option selected>ESP32</option><option>LOW</option><option>MID</option>
  </select>
  <label for="cpu_mhz">CPU frequency &mdash; overclock</label>
  <select id="cpu_mhz" name="cpu_mhz">
    <option value="150">150 MHz (stock, coolest)</option>
    <option value="200">200 MHz</option>
    <option value="250" selected>250 MHz (default)</option>
    <option value="300">300 MHz (overclock, raises core voltage)</option>
    <option value="330">330 MHz (max overclock)</option>
  </select>
  <button class="primary" type="submit">Save settings</button>
</form>
<p id="saved">&#10003; Saved &mdash; miner restarted with new settings.</p>
</div>
<div class="card"><h2>Maintenance</h2>
<div class="row">
  <button class="ghost" id="reboot">Reboot</button>
  <button class="danger" id="resetwifi">Reset WiFi (back to setup)</button>
</div></div>
<script>
const $=id=>document.getElementById(id);
let formTouched=false, formLoaded=false;
document.querySelectorAll('#f input,#f select').forEach(el=>el.addEventListener('input',()=>formTouched=true));
function fmtUp(s){const d=Math.floor(s/86400),h=Math.floor(s%86400/3600),m=Math.floor(s%3600/60);
  return (d?d+'d ':'')+h+'h '+m+'m'}
function refresh(){
  fetch('/api/stats').then(r=>r.json()).then(s=>{
    $('stateTxt').textContent=s.mining?'Mining':'Idle';
    $('state').firstElementChild.style.color=s.mining?'var(--good)':'var(--muted)';
    $('banner').style.display=s.hasUser?'none':'block';
    $('meta').textContent=s.rig+' · '+s.tier+' tier · '+s.mhz+' MHz';
    $('hr').textContent=(s.hashrate/1000).toFixed(1);
    $('acc').textContent=s.accepted;
    $('rej').textContent=s.rejected;
    $('diff').textContent=s.diff;
    $('pool').textContent=s.pool||'–';
    $('cores').textContent=(s.h0/1000).toFixed(1)+' + '+(s.h1/1000).toFixed(1)+' kH/s';
    $('last').textContent=s.last;
    $('blocks').textContent=s.blocks;
    $('up').textContent=fmtUp(s.uptime);
    $('rssi').textContent=s.rssi+' dBm';
    $('temp').textContent=s.temp.toFixed(1)+' °C';
    $('ip').textContent=s.ip;
    if(!formLoaded||!formTouched){
      $('username').value=s.username;$('rig_name').value=s.rig;
      $('tier').value=s.tier;$('cpu_mhz').value=s.cpumhz;formLoaded=true;
    }
  }).catch(()=>{$('stateTxt').textContent='Offline';
    $('state').firstElementChild.style.color='var(--crit)'});
}
refresh();setInterval(refresh,2000);
$('f').onsubmit=e=>{e.preventDefault();
  fetch('/api/settings',{method:'POST',body:new URLSearchParams(new FormData(e.target))})
  .then(r=>r.text()).then(t=>{formTouched=false;
    $('saved').textContent=t==='REBOOT'
      ?'✓ Saved — rebooting to apply the new CPU clock…'
      :'✓ Saved — miner restarted with new settings.';
    $('saved').style.display='block';
    setTimeout(()=>$('saved').style.display='none',6000)});
};
$('reboot').onclick=()=>{if(confirm('Reboot the miner?'))fetch('/api/reboot',{method:'POST'})};
$('resetwifi').onclick=()=>{if(confirm('Forget WiFi and return to the "picominer" setup network?'))
  fetch('/api/resetwifi',{method:'POST'})};
</script>
</main></body></html>)HTML";
