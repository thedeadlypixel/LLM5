// LLM5 - captive setup web pages (served from AP mode, English UI)
#pragma once

namespace llm5 {

static const char WEB_SETUP_HTML[] PROGMEM = R"HTML(<!doctype html><html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>LLM5 · setup</title>
<link rel="icon" type="image/png" href="data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAEAAAABACAMAAACdt4HsAAAA/1BMVEX9dgEAAAD9fQT8eQX9dAL9dQH/qgD8dQP7eQT+bQH/VQD9dwT/AAD//wD/fy//hg3/aSv/gQK/fwD/ggb/mQAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAADrW74oAAAAQHRSTlP+AAlOktADqzIKA28BAQ4TBv8EVAUAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAgG9A5AAAAWNJREFUeNrtl9lywyAMRUGgSGaxm7b//60FF2+E2JB0OmnH98F+QcdaMEhCPinxvwAeoMpms24FgIbvmgLAyM4SVsl2C0Es31eiXmomiNmehXiEsACoCYDGuzWg1YHFhQS4NGUgSqeqnYDXA1gYNQzD+O77HpK6rgtPewCgw78Q9wF4ZN8fAIRW+6KdED7OfZAApAuiegCXq6drASTjjssFwL/mQcwB3QrPA6UFoHktha2A/DzgVgA9C5jOxCSm82L5WwDTDLBbAEhoBPAW0N6lTe3uDHD8kAM/16nGPDLW+s+FXjkSoCoPqFyxW69MJCqzmQxWAF9RSrRvcdfJOwPHVAiNteYZIF0uLD8VlcyD5xcndwD623wMkfP7rGieAeiKKlQDpLuE1WBXkYQpp2SeTW2kQfpUIYixhkiukzm447nRbFLkx0gsUXT+jnk+eJpsmUnuvLu6ybWwDMAY8C89O38BFsARsB8PLcwAAAAASUVORK5CYII=">
<style>
:root{color-scheme:dark}
*{box-sizing:border-box}
body{margin:0;background:#0d0f14;color:#e8ecf5;font:15px/1.45 system-ui,-apple-system,"Segoe UI",Roboto,sans-serif}
.wrap{max-width:430px;margin:0 auto;padding:28px 18px 40px}
.brand{display:block;width:220px;height:auto;margin-bottom:22px}
.card{background:#151923;border:1px solid #1e2430;border-radius:14px;padding:18px}
h2{font-size:16px;margin:0 0 4px}
h2 span{color:#f08a2c}
.note{color:#8a94ab;font-size:12.5px;margin:0 0 16px}
label{display:block;font-size:12.5px;color:#8a94ab;margin:14px 0 6px}
input,select{width:100%;padding:11px 12px;border-radius:9px;border:1px solid #222a38;background:#0d0f14;color:#e8ecf5;font:inherit;outline:none}
select{appearance:none;-webkit-appearance:none;background-image:url("data:image/svg+xml;utf8,<svg xmlns='http://www.w3.org/2000/svg' width='12' height='8' viewBox='0 0 12 8'><path d='M1 1l5 5 5-5' stroke='%238a94ab' stroke-width='1.6' fill='none' stroke-linecap='round' stroke-linejoin='round'/></svg>");background-repeat:no-repeat;background-position:right 18px center;background-size:12px 8px;padding-right:40px}
input:focus,select:focus{border-color:#f08a2c}
.row{display:flex;gap:10px;align-items:center;margin-top:8px;font-size:12.5px;color:#8a94ab}
.row input{width:auto}
.row label{margin:0}
.hint{display:flex;gap:8px;align-items:flex-start;font-size:12px;color:#8a94ab;margin-top:14px}
.hint b{color:#7fd1a8;font-weight:600}
button{width:100%;margin-top:18px;padding:13px;border:0;border-radius:10px;background:#f08a2c;color:#0d0f14;font-weight:700;font-size:15px;cursor:pointer}
button:active{transform:translateY(1px)}
.ok{background:#12241f;border:1px solid #7fd1a8;color:#7fd1a8;border-radius:9px;padding:12px;font-size:13.5px}
a{color:#f08a2c}
button:disabled{opacity:.6}
.err{background:#2a1414;border:1px solid #e05c50;color:#ffb4ab;border-radius:9px;padding:10px 12px;font-size:13.5px;margin-top:14px}
#doneView .card{background:linear-gradient(180deg,#14231f 0,#151923 130px);border-color:#274b3f;padding:20px 18px}
.done-top{display:flex;align-items:center;gap:12px;margin-bottom:6px}
.done-badge{flex:none;width:38px;height:38px;border-radius:50%;background:#12241f;border:1px solid #7fd1a8;color:#7fd1a8;display:flex;align-items:center;justify-content:center;font-size:20px;font-weight:700}
#doneView .card h2{color:#7fd1a8;font-size:18px;margin:0}
.done-sub{color:#8a94ab;font-size:12.5px;margin:0 0 16px}
.steps{list-style:none;margin:0 0 16px;padding:0;display:flex;flex-direction:column;gap:8px}
.steps li{display:flex;gap:10px;align-items:flex-start;background:#0d0f14;border:1px solid #1e2430;border-radius:10px;padding:10px 12px}
.steps .ic{flex:none;width:20px;height:20px;border-radius:50%;display:flex;align-items:center;justify-content:center;font-size:12px;font-weight:700;margin-top:1px}
.steps .ok .ic{background:#12241f;border:1px solid #7fd1a8;color:#7fd1a8}
.steps .now{background:#151a24;border-color:#2b3346}
.steps .now .ic{border:1px solid #3a2a18}
.steps b{display:block;font-size:13px;color:#e8ecf5;font-weight:600}
.steps i{display:block;font-style:normal;font-size:12px;color:#8a94ab;margin-top:2px}
.steps em{font-style:normal;color:#e8ecf5}
.spin{width:10px;height:10px;border-radius:50%;border:2px solid #3a2a18;border-top-color:#f08a2c;animation:spin .8s linear infinite}
@keyframes spin{to{transform:rotate(360deg)}}
.dots::after{content:'';animation:dots 1.4s steps(4,end) infinite}
@keyframes dots{0%{content:''}25%{content:'.'}50%{content:'..'}75%{content:'...'}}
.done-foot{font-size:12.5px;color:#8a94ab;border-top:1px solid #1e2430;padding-top:12px}
.done-foot b{color:#e8ecf5;font-weight:600}
.pw{position:relative}
.pw input{padding-right:46px}
.pw input::-ms-reveal,.pw input::-ms-clear{display:none}
.pw button{position:absolute;top:50%;right:6px;transform:translateY(-50%);width:36px;height:36px;margin:0;padding:0;border:0;border-radius:8px;background:transparent;color:#8a94ab;display:flex;align-items:center;justify-content:center;cursor:pointer}
.pw button:hover{color:#e8ecf5}
.pw button:active{transform:translateY(-50%)}
.pw svg{width:20px;height:20px;display:block}
.pw .i-hide{display:none}
.pw button.on .i-show{display:none}
.pw button.on .i-hide{display:block}
</style></head>
<body><div class="wrap">
<img class="brand" src="data:image/png;base64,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" alt="LLM5">
<div id="setupView">
<div class="card">
<h2>Welcome to LLM<span>5</span> setup</h2>
<p class="note">1. Enter your Wi-Fi details and FreeAI API key.<br>2. Press "Save &amp; Connect" when ready.</p>
<form id="setupForm" method="post" action="/check" autocomplete="off">
<label for="ssidSelect">Wi-Fi network</label>
<select id="ssidSelect" name="ssid" required>
<option value="">scanning for networks...</option>
</select>
<button type="button" id="scanBtn" onclick="scan()" style="margin-top:8px;background:#1e2430;color:#e8ecf5;font-weight:600">scan networks</button>
<div class="row"><input id="manual" type="checkbox" onchange="toggleManual()"><label for="manual">enter SSID manually</label></div>
<input id="ssidText" type="text" maxlength="64" placeholder="e.g. HomeWifi" autocapitalize="none" spellcheck="false" style="display:none;margin-top:8px">
<input type="hidden" name="ssid" id="ssidHidden">
<label for="pass">Wi-Fi password</label>
<div class="pw"><input id="pass" name="pass" type="password" maxlength="63" placeholder="Wi-Fi password" required><button type="button" class="eye" aria-label="show or hide password" onclick="togglePw('pass',this)"><svg class="i-show" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"><path d="M1 12s4-7 11-7 11 7 11 7-4 7-11 7S1 12 1 12z"/><circle cx="12" cy="12" r="3"/></svg><svg class="i-hide" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"><path d="M17.94 17.94A10.07 10.07 0 0 1 12 19c-7 0-11-7-11-7a18.45 18.45 0 0 1 5.06-5.94"/><path d="M9.9 4.24A9.12 9.12 0 0 1 12 5c7 0 11 7 11 7a18.5 18.5 0 0 1-2.16 3.19"/><path d="M14.12 14.12a3 3 0 1 1-4.24-4.24"/><line x1="1" y1="1" x2="23" y2="23"/></svg></button></div>
<label for="key">FreeAI API key</label>
<div class="pw"><input id="key" name="key" type="password" maxlength="256" placeholder="fai_..." required autocapitalize="none" spellcheck="false"><button type="button" class="eye" aria-label="show or hide key" onclick="togglePw('key',this)"><svg class="i-show" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"><path d="M1 12s4-7 11-7 11 7 11 7-4 7-11 7S1 12 1 12z"/><circle cx="12" cy="12" r="3"/></svg><svg class="i-hide" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"><path d="M17.94 17.94A10.07 10.07 0 0 1 12 19c-7 0-11-7-11-7a18.45 18.45 0 0 1 5.06-5.94"/><path d="M9.9 4.24A9.12 9.12 0 0 1 12 5c7 0 11 7 11 7a18.5 18.5 0 0 1-2.16 3.19"/><path d="M14.12 14.12a3 3 0 1 1-4.24-4.24"/><line x1="1" y1="1" x2="23" y2="23"/></svg></button></div>
<label for="model">Select Model (Can be changed later)</label>
<select id="model" name="model">
<option value="auto/chat:free">fast (auto/chat:free)</option>
<option value="auto/coding:free">coding (auto/coding:free)</option>
<option value="auto/reasoning:free">reasoning (auto/reasoning:free)</option>
</select>
<div id="err" class="err" style="display:none"></div>
<button type="submit" id="submitBtn">Save &amp; Connect</button>
</form>
<div class="hint" style="font-style:italic"><span>*</span><span>This network is only available during setup!</span></div>
</div>
</div>
<div id="doneView" style="display:none"><div class="card">
<div class="done-top"><div class="done-badge">&#10003;</div><h2>Handshake verified</h2></div>
<p class="done-sub">The device checked and stored your network settings.</p>
<ul class="steps">
<li class="ok"><span class="ic">&#10003;</span><div><b>Wi-Fi credentials saved</b><i>Network: <em id="doneSsid">your network</em></i></div></li>
<li class="ok"><span class="ic">&#10003;</span><div><b>FreeAI API key saved</b><i>Key validated and stored in device settings</i></div></li>
<li class="now"><span class="ic"><span class="spin"></span></span><div><b>LLM5 is joining the Wi-Fi network<span class="dots"></span></b><i>The setup hotspot is closing now. The device is connecting to your router. This takes a few seconds.</i></div></li>
</ul>
<div class="done-foot"><b>You can close this page.</b> LLM5 keeps these settings and starts in chat mode after it connects.</div>
</div></div>
<p class="note" style="text-align:center;margin-top:16px">LLM5 · <a href="https://deadredpixelstudio.com" target="_blank" rel="noopener" style="text-decoration:none">Dead Red Pixel Studio</a></p>
</div>
<script>
function togglePw(id,btn){
  const inp=document.getElementById(id);
  const show=inp.type==='password';
  inp.type=show?'text':'password';
  btn.classList.toggle('on',show);
}
function toggleManual(){
  const m=document.getElementById('manual').checked;
  document.getElementById('ssidSelect').style.display=m?'none':'';
  document.getElementById('scanBtn').style.display=m?'none':'';
  document.getElementById('ssidText').style.display=m?'':'none';
}
async function scan(){
  const btn=document.getElementById('scanBtn');
  const sel=document.getElementById('ssidSelect');
  btn.disabled=true; btn.textContent='scanning...';
  let dots=0;
  sel.innerHTML='<option value="">scanning</option>';
  const timer=setInterval(()=>{dots=(dots+1)%4; sel.innerHTML='<option value="">scanning'+('.'.repeat(dots))+'</option>';},350);
  try{
    const r=await fetch('/scan');
    const nets=await r.json();
    const sel=document.getElementById('ssidSelect');
    sel.innerHTML='';
    if(!nets||nets.length===0){sel.innerHTML='<option value="">no networks found</option>';}else{
      nets.forEach(n=>{const o=document.createElement('option');o.value=n.ssid;o.textContent=n.ssid+' ('+n.rssi+' dBm)';sel.appendChild(o);});
    }
    }catch(e){clearInterval(timer); document.getElementById('ssidSelect').innerHTML='<option value="">scan failed</option>';
  }
  clearInterval(timer);
  btn.disabled=false; btn.textContent='scan networks';
}
const KEY='llm5_form';
let busy=false;
let busyTimer=null;
function setBusy(b){
  busy=b;
  const btn=document.getElementById('submitBtn');
  btn.disabled=b;
  if(busyTimer){clearInterval(busyTimer);busyTimer=null;}
  if(b){
    const label='Checking Wi-Fi and API key';
    let dots=0;
    const paint=()=>{btn.textContent=label+'.'.repeat(dots);dots=(dots+1)%4;};
    paint();
    busyTimer=setInterval(paint,400);
  }else{
    btn.textContent='Save & Connect';
  }
}
function showErr(msg){const e=document.getElementById('err');e.textContent=msg||'';e.style.display=msg?'':'none';}
function showDone(){
  try{const s=JSON.parse(sessionStorage.getItem(KEY)||'null');if(s&&s.ssid)document.getElementById('doneSsid').textContent=s.ssid;sessionStorage.removeItem(KEY);}catch(e){}
  document.getElementById('setupView').style.display='none';
  document.getElementById('doneView').style.display='';
  window.scrollTo(0,0);
}
async function poll(){
  let misses=0;
  for(let i=0;i<90;i++){
    await new Promise(r=>setTimeout(r,400));
    let d=null;
    try{
      const ac=new AbortController();
      const t=setTimeout(()=>ac.abort(),2500);
      const r=await fetch('/status',{cache:'no-store',signal:ac.signal});
      clearTimeout(t);
      d=await r.json();
    }catch(e){}
    if(!d){
      // The setup hotspot only closes when the checks passed. No answer for a
      // few tries means the device left the hotspot and joined the network.
      if(++misses>=5){showDone();return;}
      continue;
    }
    misses=0;
    if(d.state==='ok'){showDone();return;}
    if(d.state==='fail'){setBusy(false);showErr(d.error||'Check failed.');return;}
  }
  setBusy(false);
  if(document.getElementById('setupView').style.display==='none')return;
  showErr('No answer from the device. Try again.');
  scan();
}
document.getElementById('setupForm').addEventListener('submit',async function(ev){
  ev.preventDefault();
  if(busy)return;
  const m=document.getElementById('manual').checked;
  const v=(m?document.getElementById('ssidText').value:document.getElementById('ssidSelect').value).trim();
  const pass=document.getElementById('pass').value;
  const key=document.getElementById('key').value.trim();
  const model=document.getElementById('model').value;
  document.getElementById('ssidHidden').value=v;
  if(!v){showErr('Choose a Wi-Fi network.');return;}
  if(!key){showErr('Enter the FreeAI API key.');return;}
  showErr('');
  try{sessionStorage.setItem(KEY,JSON.stringify({ssid:v,pass:pass,key:key,model:model}));}catch(e){}
  setBusy(true);
  const body=new URLSearchParams({ssid:v,pass:pass,key:key,model:model}).toString();
  try{
    const ac=new AbortController();
    const t=setTimeout(()=>ac.abort(),90000);
    const r=await fetch('/check',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:body,signal:ac.signal});
    clearTimeout(t);
    const d=await r.json();
    if(d.ok&&d.pending){poll();return;}
    if(d.ok){showDone();return;}
    setBusy(false);showErr(d.error||'Check failed.');
  }catch(e){poll();}
});
function restore(){
  let s=null;try{s=JSON.parse(sessionStorage.getItem(KEY));}catch(e){}
  if(!s)return false;
  document.getElementById('manual').checked=true;
  document.getElementById('ssidText').value=s.ssid||'';
  document.getElementById('pass').value=s.pass||'';
  document.getElementById('key').value=s.key||'';
  if(s.model)document.getElementById('model').value=s.model;
  toggleManual();
  return true;
}
async function init(){
  const had=restore();
  let d=null;
  try{const r=await fetch('/status',{cache:'no-store'});d=await r.json();}catch(e){}
  if(d&&d.state==='ok'){showDone();return;}
  if(d&&d.state==='fail'){showErr(d.error||'Check failed.');}
  if(d&&d.state==='pending'){setBusy(true);poll();return;}
  scan();
  if(had){setBusy(true);poll();}
}
window.addEventListener('load',init);
</script></body></html>)HTML";

static const char WEB_SAVED_HTML[] PROGMEM = R"HTML(<!doctype html><html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>LLM5 · saved</title>
<link rel="icon" type="image/png" href="data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAEAAAABACAMAAACdt4HsAAAA/1BMVEX9dgEAAAD9fQT8eQX9dAL9dQH/qgD8dQP7eQT+bQH/VQD9dwT/AAD//wD/fy//hg3/aSv/gQK/fwD/ggb/mQAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAADrW74oAAAAQHRSTlP+AAlOktADqzIKA28BAQ4TBv8EVAUAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAgG9A5AAAAWNJREFUeNrtl9lywyAMRUGgSGaxm7b//60FF2+E2JB0OmnH98F+QcdaMEhCPinxvwAeoMpms24FgIbvmgLAyM4SVsl2C0Es31eiXmomiNmehXiEsACoCYDGuzWg1YHFhQS4NGUgSqeqnYDXA1gYNQzD+O77HpK6rgtPewCgw78Q9wF4ZN8fAIRW+6KdED7OfZAApAuiegCXq6drASTjjssFwL/mQcwB3QrPA6UFoHktha2A/DzgVgA9C5jOxCSm82L5WwDTDLBbAEhoBPAW0N6lTe3uDHD8kAM/16nGPDLW+s+FXjkSoCoPqFyxW69MJCqzmQxWAF9RSrRvcdfJOwPHVAiNteYZIF0uLD8VlcyD5xcndwD623wMkfP7rGieAeiKKlQDpLuE1WBXkYQpp2SeTW2kQfpUIYixhkiukzm447nRbFLkx0gsUXT+jnk+eJpsmUnuvLu6ybWwDMAY8C89O38BFsARsB8PLcwAAAAASUVORK5CYII=">
<style>body{margin:0;background:#0d0f14;color:#e8ecf5;font:15px/1.5 system-ui,-apple-system,"Segoe UI",Roboto,sans-serif}.wrap{max-width:430px;margin:0 auto;padding:36px 18px}.logo{display:block;width:180px;height:auto}.card{background:#151923;border:1px solid #1e2430;border-radius:14px;padding:20px;margin-top:18px}h1{font-size:18px;margin:0 0 8px;color:#7fd1a8}p{color:#8a94ab;margin:0;font-size:14px}.b{color:#e8ecf5}</style></head>
<body><div class="wrap"><img class="logo" src="data:image/png;base64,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" alt="LLM5"><div class="card"><h1>saved</h1><p>The details were written to the SD card. <span class="b">LLM5</span> is now joining the Wi-Fi network and leaving the setup screen. You can close this page.</p></div></div></body></html>)HTML";

}  // namespace llm5
