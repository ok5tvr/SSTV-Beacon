#pragma once
const char WEB_PAGE[] PROGMEM=R"HTML(<!doctype html><html lang="cs"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>OK0BPL • SSTV</title>
<style>body{background:#101820;color:#e5edf0;font:16px system-ui;margin:auto;max-width:780px;padding:20px}h1{margin-bottom:4px}small{color:#a9c1cd}section{background:#1b2933;border:1px solid #354952;border-radius:12px;padding:16px;margin:12px 0}button,input,select{font:inherit;padding:10px;border:1px solid #53707c;border-radius:6px;background:#233d4a;color:white;margin:4px}button{cursor:pointer}button:disabled{opacity:.4}label{display:block;margin:5px 0}img{width:100%;max-width:640px;image-rendering:auto;display:block;margin:auto}pre{white-space:pre-wrap}#notice{color:#efba74}.green{color:#91d6ad}.camgrid{display:grid;grid-template-columns:repeat(auto-fit,minmax(210px,1fr));gap:8px 14px}.camgrid label{display:flex;align-items:center;justify-content:space-between;gap:8px}.camgrid input,.camgrid select{max-width:125px;min-width:0;box-sizing:border-box}.camgrid input[type=number]{width:90px}#camnotice{color:#efba74}.camgrid label[hidden]{display:none}</style>
<h1>OK0BPL · Radyně</h1><small>JN69RQ / Robot 36 / FEI DTMF / v0.2</small>
<section><strong id="state">Připojuji…</strong><pre id="info"></pre><div id="notice"></div><button onclick="act('capture')">Pořídit snímek</button><button id="send" onclick="act('send')">Vyslat snímek</button><button id="test" onclick="act('test')">Testovací obrazec TX</button><button id="arm" onclick="act('arm')">Povolit TX</button><button onclick="act('disarm')">Zakázat TX</button></section>
<section><img id="image" alt="Zatím nebyl pořízen snímek"></section>
<section><h3>Kamera OV5640</h3><pre id="camdiag">Čekám na diagnostiku…</pre><div id="camnotice" role="status"></div><form id="camera"><div class="camgrid">
<label id="cam_format">Formát snímání<select name="format"><option value="0">RGB565</option><option value="1">JPEG</option></select></label>
<label id="cam_xclk">XCLK<select name="xclk"><option value="10">10 MHz</option><option value="20">20 MHz</option></select></label>
<label id="cam_quality">JPEG kvalita (nižší = lepší)<input type="number" name="quality" min="10" max="40" step="1" required></label>
<label id="cam_brightness">Jas<input type="number" name="brightness" min="-2" max="2" step="1" required></label>
<label id="cam_contrast">Kontrast<input type="number" name="contrast" min="-2" max="2" step="1" required></label>
<label id="cam_saturation">Saturace<input type="number" name="saturation" min="-2" max="2" step="1" required></label>
<label id="cam_wb">Vyvážení bílé<select name="wb"><option value="0">Automaticky</option><option value="1">Slunce</option><option value="2">Zataženo</option><option value="3">Kancelář</option><option value="4">Žárovka</option></select></label>
<label id="cam_aec">Automatická expozice<select name="aec"><option value="0">Vypnuto</option><option value="1">Zapnuto</option></select></label>
<label id="cam_aeLevel">Korekce autoexpozice<input type="number" name="aeLevel" min="-2" max="2" step="1" required></label>
<label id="cam_exposure">Ruční expozice (jednotky senzoru)<input type="number" name="exposure" min="0" max="1200" step="1" required></label>
<label id="cam_agc">Automatický zisk<select name="agc"><option value="0">Vypnuto</option><option value="1">Zapnuto</option></select></label>
<label id="cam_gain">Ruční zisk<input type="number" name="gain" min="0" max="30" step="1" required></label>
<label id="cam_mirror">Zrcadlení vodorovně<select name="mirror"><option value="0">Vypnuto</option><option value="1">Zapnuto</option></select></label>
<label id="cam_flip">Převrácení svisle<select name="flip"><option value="0">Vypnuto</option><option value="1">Zapnuto</option></select></label>
<label id="cam_rotation">Otočení výsledku<select name="rotation"><option value="0">0°</option><option value="90">90°</option><option value="180">180°</option><option value="270">270°</option></select></label>
<label id="cam_swapRB">Prohodit červenou/modrou<select name="swapRB"><option value="0">Vypnuto</option><option value="1">Zapnuto</option></select></label>
<label id="cam_af">Autofocus (experimentální)<select name="af"><option value="0">Vypnuto</option><option value="1">Zapnuto</option></select></label>
</div><button id="camsave" disabled>Uložit a použít</button><button type="button" id="camreset">Výchozí hodnoty</button><button type="button" id="camtest" onclick="act('capture')">Test kamery (bez TX)</button></form>
<small>RGB565 i JPEG se převedou na stejný SSTV snímek 320 × 240. Otočení 90°/270° přidá boční černé pruhy. Při ukládání musí být TX zakázán a kanál volný; reinicializace včetně AF může trvat několik sekund. AF vyžaduje napájený motor objektivu. Test pouze pořídí fotografii do náhledu.</small></section>
<section><h3>Konfigurace rádia</h3><form id="cfg"><label>Frekvence (kHz) <input name="freq" type="number" min="430000" max="440000" required></label><label>RSSI práh (dBm) <input name="rssi" type="number" min="-125" max="-40" required></label><label>Min. interval TX (s) <input name="cooldown" type="number" min="60" max="3600" required></label><button>Uložit</button></form><small>Aktivační DTMF: *36#; nosná musí skončit. TX se po restartu nepovoluje automaticky.</small></section>
<section><h3>Wi-Fi klient / UTC</h3><form id="wifi"><label>SSID <input name="ssid" maxlength="32"></label><label>Heslo <input name="password" type="password" maxlength="63"></label><button>Uložit pro příští restart</button></form><small>AP zůstává aktivní. NTP funguje jen s přístupem k internetu. Rozhraní používej v místní síti.</small></section>
<script>
const token='__TOKEN__', el=id=>document.getElementById(id);let rev=-1, loaded=false, camLoaded=false, camPending=false, camPoll=0;
async function post(path,data){try{let b=new URLSearchParams(data);b.set('csrf',token);let r=await fetch(path,{method:'POST',body:b});el('notice').textContent=await r.text();}catch(e){el('notice').textContent='Spojení přerušeno';}}
function act(a){post('/api/action',{action:a});}
for(let id of ['cfg','wifi'])el(id).onsubmit=e=>{e.preventDefault();post('/api/'+id,new FormData(e.target));};
const camForm=el('camera'), camDefaults={format:0,xclk:20,quality:12,brightness:0,contrast:0,saturation:0,wb:0,aec:1,aeLevel:0,exposure:300,agc:1,gain:8,mirror:0,flip:0,rotation:0,af:0,swapRB:0};
function camFields(){
  for(const [name,show] of Object.entries({quality:camForm.elements.format.value==='1',aeLevel:camForm.elements.aec.value==='1',exposure:camForm.elements.aec.value==='0',gain:camForm.elements.agc.value==='0'}))el('cam_'+name).hidden=!show;
}
function fillCam(values){for(const [k,v] of Object.entries(values))if(camForm.elements[k])camForm.elements[k].value=v;camFields();}
fillCam(camDefaults);camForm.onchange=camFields;
el('camreset').onclick=()=>{fillCam(camDefaults);el('camnotice').textContent='Výchozí hodnoty připraveny, potvrď uložení.';};
async function readCam(){
  const r=await fetch('/api/camera',{cache:'no-store'});if(!r.ok)throw Error('camera status');const s=await r.json();
  if(!camLoaded){fillCam(s.settings);camLoaded=true;}
  el('camdiag').textContent=(s.ready?'Kamera připravena':'Kamera není připravena')+' | PID 0x'+s.pid.toString(16).padStart(4,'0')+'\n'+s.diag+'\nAF: '+s.afState+(s.afRaw>=0?' / 0x'+s.afRaw.toString(16):'')+'\nSnímky: '+s.frames+' | Chyby: '+s.errors+' | Poslední data: '+s.bytes+' B / '+s.ms+' ms\nVolná PSRAM: '+Math.round(s.psram/1024)+' KiB';
}
camForm.onsubmit=async e=>{
  e.preventDefault();if(camPending)return;camPending=true;el('camsave').disabled=true;el('camnotice').textContent='Nastavuji kameru…';
  try{const b=new URLSearchParams(new FormData(camForm));b.set('csrf',token);const r=await fetch('/api/camera',{method:'POST',body:b});el('camnotice').textContent=await r.text();camLoaded=false;await readCam();}
  catch(e){el('camnotice').textContent='Spojení přerušeno; ověř stav kamery.';camLoaded=false;}
  finally{camPending=false;}
};
async function poll(){try{let r=await fetch('/api/status',{cache:'no-store'});let s=await r.json();el('state').textContent=s.state+' | '+(s.armed?'TX povolen':'TX zakázán');el('info').textContent='RSSI: '+s.rssi+' dBm | DTMF: '+s.key+' | Příkazy: '+s.requests+'\nTeplota: '+s.temp+' | Ztracené vzorky: '+s.drops+'\n'+s.message;for(let id of ['send','test'])el(id).disabled=!s.tx||!s.armed||s.busy;el('arm').disabled=!s.tx||s.armed||camPending;el('camsave').disabled=camPending||!camLoaded||s.busy||s.armed;el('camtest').disabled=camPending||s.busy; if(!loaded){for(let k of ['freq','rssi','cooldown'])el('cfg').elements[k].value=s[k==='rssi'?'threshold':k];loaded=true;}if(s.rev&&rev!==s.rev){rev=s.rev;el('image').src='/image.bmp?v='+rev;}if(!camPending&&(!camLoaded||++camPoll%3===0))await readCam();}catch(e){el('state').textContent='Čekám na zařízení…';}finally{setTimeout(poll,1200);}}poll();
</script></html>)HTML";
