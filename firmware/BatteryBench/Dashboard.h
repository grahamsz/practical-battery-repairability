#pragma once
// Generated from firmware/web/dashboard.html.
static const char DASHBOARD_HTML[] = R"DASHBOARD(<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Battery bench</title>
<meta name="referrer" content="no-referrer">
<link rel="preconnect" href="https://fonts.googleapis.com">
<link rel="preconnect" href="https://fonts.gstatic.com" crossorigin>
<!-- Optional, nonblocking fonts. All controls/charts work with local fallbacks. -->
<link rel="stylesheet" href="https://fonts.googleapis.com/css2?family=Michroma&amp;family=Quicksand:wght@400;500;600;700&amp;display=swap" media="print" onload="this.media='all'">
<style>
:root{color-scheme:dark;--bg:#080b13;--panel:#101622;--line:#283547;--ink:#eef8ff;--muted:#a0b3c9;--mint:#bcff48;--blue:#44e6ff;--amber:#ff73df;--red:#ff7a8c;--display:'Michroma','Trebuchet MS',sans-serif;--body:'Quicksand',system-ui,sans-serif}
*{box-sizing:border-box}body{margin:0;min-width:300px;background:radial-gradient(ellipse at 95% 0,#552b532e,transparent 36%),radial-gradient(ellipse at 0 25%,#11566c24,transparent 45%),linear-gradient(#44e6ff06 1px,transparent 1px),linear-gradient(90deg,#44e6ff06 1px,transparent 1px),var(--bg);background-size:auto,auto,40px 40px,40px 40px,auto;color:var(--ink);font:600 14px var(--body)}
body::before{content:'';display:block;height:3px;background:linear-gradient(90deg,var(--blue) 0 35%,var(--mint) 35% 65%,var(--amber) 65%);box-shadow:0 0 22px #44e6ff55}main{max-width:1400px;margin:auto;padding:36px 32px 40px}
header,.row,.controls,.legend{display:flex;align-items:center;gap:12px;flex-wrap:wrap}header{justify-content:space-between;margin-bottom:30px;padding-bottom:23px;border-bottom:1px solid var(--line)}.eyebrow{font-size:10px;letter-spacing:.21em;text-transform:uppercase;color:var(--blue);font-weight:700}h1{font:400 clamp(22px,3vw,34px)/1.45 var(--display);text-transform:uppercase;letter-spacing:.015em;margin:7px 0 0;text-shadow:2px 2px 0 #ff73df35}h1 span{color:var(--blue)}h2{font:400 12px/1.6 var(--display);text-transform:uppercase;letter-spacing:.055em;margin:0}p{line-height:1.65}.muted{color:var(--muted);font-size:12px}
button,select{font:700 13px var(--body);color:var(--ink);background:#152132;border:1px solid #466078;border-radius:2px;padding:12px 17px;cursor:pointer;transition:background .15s,border-color .15s,box-shadow .15s}button{letter-spacing:.055em;text-transform:uppercase}button:hover:enabled{background:#20354b;border-color:var(--blue);box-shadow:0 0 16px #44e6ff22}button:focus-visible,select:focus-visible{outline:2px solid var(--blue);outline-offset:4px}button:disabled{opacity:.38;cursor:not-allowed}.start{background:var(--mint);color:#111b05;border-color:var(--mint);box-shadow:0 0 18px #bcff4818}.start:hover:enabled{background:#d4ff94;color:#111b05;border-color:var(--mint)}.stop{background:#351925;color:#ffb4c6;border-color:#bf476c}.stop:hover:enabled{background:#582037;border-color:#ff7a8c}.subtle{background:transparent;color:var(--muted)}
.badge{display:flex;align-items:center;gap:9px;padding:9px 12px;border:1px solid #bcff4850;background:#152217;color:var(--mint);font-size:12px;letter-spacing:.035em}.badge::before{content:'';width:6px;height:6px;background:currentColor;box-shadow:0 0 9px currentColor}.badge.offline{background:#2c1a2d;color:#ffafe9;border-color:#ff73df55}
.battery{position:relative;background:linear-gradient(105deg,#142738ee,#121824 65%);border:1px solid #37677a;border-left:3px solid var(--blue);padding:25px;margin-bottom:16px;box-shadow:inset 0 1px #44e6ff12}.battery::after{content:'';position:absolute;right:-1px;top:-1px;width:17px;height:17px;background:linear-gradient(45deg,transparent 47%,var(--blue) 48% 52%,var(--bg) 53%)}.battery .row{justify-content:space-between}.packname{font:400 clamp(14px,1.9vw,22px)/1.6 var(--display);text-transform:uppercase;letter-spacing:.035em}.metadata{display:flex;gap:22px 36px;flex-wrap:wrap;margin-top:24px}.metadata span{display:block;color:var(--muted);font-size:10px;text-transform:uppercase;letter-spacing:.15em;margin-bottom:7px}.metadata strong{font-size:16px;font-weight:700;font-variant-numeric:tabular-nums}.state{font-size:11px;font-weight:700;letter-spacing:.1em;background:#1c2b3b;padding:9px 12px;border:1px solid #3a536f}.state.running{background:#20321b;color:var(--mint);border-color:#bcff4877}.state.fault{background:#3a1b2b;color:#ffb5be;border-color:#ff7a8c99}
.metrics{display:grid;grid-template-columns:repeat(5,minmax(0,1fr));gap:12px}.metric{position:relative;background:var(--panel);border:1px solid var(--line);border-top:2px solid #44e6ff99;padding:19px 16px;min-width:0}.metric.energy{border-top-color:#bcff4888}.label{font-size:10px;letter-spacing:.11em;text-transform:uppercase;color:var(--muted)}.number{font:400 clamp(19px,1.9vw,26px)/1.45 var(--display);letter-spacing:-.035em;margin:11px 0;white-space:nowrap;font-variant-numeric:tabular-nums}.number small{font:700 12px var(--body);letter-spacing:0;color:var(--muted);margin-left:6px}.metric.energy .number{color:var(--mint)}.foot{font-size:11px;font-weight:500;color:var(--muted);line-height:1.65}
.controls{margin:22px 0 12px;padding:14px;border:1px solid var(--line);background:#0d141f}.controls .spacer{flex:1}.controls button{min-width:136px}#message{min-height:23px;color:#becbdd;margin:0 0 20px;font-size:13px;padding-left:2px}#alert{display:none;border:1px solid #bf5878;border-left:3px solid var(--red);background:#311a29;color:#ffd4df;padding:14px 17px;margin:0 0 16px;line-height:1.7}.chart-grid{display:grid;grid-template-columns:1fr 1fr;gap:16px}.panel{position:relative;background:linear-gradient(135deg,#111925,#0d131e);border:1px solid var(--line);padding:22px;min-width:0}.panel::before{content:'';position:absolute;left:-1px;top:-1px;width:30px;height:2px;background:var(--blue)}.panel.wide{grid-column:1/-1}.panel-head{display:flex;align-items:center;justify-content:space-between;flex-wrap:wrap;gap:10px;margin-bottom:17px}.estimate-panel{margin-bottom:18px;border-color:#593d5d}.estimate-panel::before{background:var(--amber)}.estimate-panel h2,.estimate-panel .readings strong{color:#ffafe9}.estimate-panel .readings{justify-content:space-between}.legend{gap:10px 17px;font-size:11px;color:#b5c5d7;margin-bottom:12px}.legend span{display:flex;align-items:center;gap:7px}.dot{display:inline-block;flex-shrink:0;width:7px;height:7px;background:var(--color);box-shadow:0 0 7px color-mix(in srgb,var(--color),transparent 60%)}.dot.empty{border:1px dashed var(--muted);background:none;box-shadow:none}
canvas{width:100%;height:245px;display:block}.wide canvas{height:260px}.readings{display:flex;gap:18px 25px;flex-wrap:wrap;padding:15px 0 0;border-top:1px solid var(--line);font-size:11px;color:var(--muted)}.readings strong{display:block;color:var(--ink);font-size:19px;font-weight:700;margin-top:6px;font-variant-numeric:tabular-nums}.cells{display:grid;grid-template-columns:repeat(7,minmax(0,1fr));gap:9px;margin-top:18px}.cell{background:#0a111d;border:1px solid var(--line);border-left:2px solid #447087;padding:12px 10px}.cell.min{border-color:#bcff4870;border-left-color:var(--mint)}.cell.min strong{color:var(--mint)}.cell.stale{opacity:.5}.cell span{font-size:9px;letter-spacing:.12em;color:var(--muted)}.cell strong{font:400 12px/1.8 var(--display);display:block;margin:7px 0;white-space:nowrap}.cell small{display:block;font-size:10px;line-height:1.6;color:var(--muted)}#groupLegend{margin-top:14px}
footer{color:var(--muted);font-size:11px;line-height:1.8;margin-top:24px;padding-top:20px;border-top:1px solid var(--line);display:flex;justify-content:space-between;gap:20px}#device{flex-shrink:0;color:var(--blue)}.warning{color:#ffb0e8}dialog{max-width:440px;border:1px solid var(--blue);padding:25px;background:var(--panel);color:var(--ink);box-shadow:0 0 60px #44e6ff22}dialog::backdrop{background:#02050cdd}dialog .row{justify-content:flex-end;margin-top:24px}.range{padding:7px 10px;font-size:12px}.sr{position:absolute;clip:rect(0,0,0,0);width:1px;height:1px;overflow:hidden}
@media(max-width:1100px){.cells{grid-template-columns:repeat(4,minmax(0,1fr))}.number{font-size:19px}.metadata{gap:20px}.metrics{gap:9px}.metric{padding:17px 12px}.cell strong{font-size:14px}}
@media(max-width:800px){main{padding:24px 18px}.metrics{grid-template-columns:repeat(3,minmax(0,1fr))}.chart-grid{grid-template-columns:1fr}.number{font-size:23px}.panel{padding:18px}.packname{font-size:17px}footer{display:block}#device{margin-top:12px}.controls .spacer{display:none}.controls button{flex:1;min-width:110px}.battery{padding:20px}.metadata{gap:18px 27px}}
@media(max-width:480px){main{padding:23px 12px}header{gap:16px;margin-bottom:22px}h1{font-size:23px}.eyebrow{font-size:9px;letter-spacing:.14em}.metrics{grid-template-columns:repeat(2,minmax(0,1fr))}.metric:first-child{grid-column:1/-1}.metric{padding:14px}.number{font-size:20px}.panel{padding:15px}.cells{grid-template-columns:repeat(2,minmax(0,1fr))}.cell strong{font-size:14px}.metadata strong{font-size:14px}.controls{padding:11px;gap:10px}.controls .subtle{flex-basis:100%}.packname{font-size:14px}h2{font-size:10px;letter-spacing:.015em}.readings{gap:16px}.estimate-panel .readings>div{flex:1 1 40%}.badge{font-size:11px}canvas,.wide canvas{height:230px}}
@media(prefers-reduced-motion:reduce){button,select{transition:none}}
</style>
</head>
<body><main>
<header><div><div class="eyebrow">Discharge // Recovery // Energy</div><h1>Battery <span>bench</span></h1></div><span id="connection" class="badge offline" role="status">Connecting…</span></header>
<section class="battery" aria-label="Battery metadata"><div class="row"><div class="packname" id="packName">Waiting for battery</div><span class="state" id="state">Connecting</span></div><div class="metadata"><div><span>Topology</span><strong id="topology">—</strong></div><div><span>Nominal capacity</span><strong id="nominal">—</strong></div><div><span>Lowest group</span><strong id="minimum">—</strong></div><div><span>Group spread</span><strong id="spread">—</strong></div><div><span>Run time</span><strong id="elapsed">00:00:00</strong></div><div><span>Load command</span><strong id="load">—</strong></div></div></section>
<div id="alert" role="alert"></div>
<section class="metrics" aria-label="Live measurements"><div class="metric"><div class="label">Pack voltage</div><div class="number"><span id="voltage">—</span><small>V</small></div><div class="foot">Independent terminal reading</div></div><div class="metric"><div class="label">Load current</div><div class="number"><span id="current">—</span><small>A</small></div><div class="foot" id="currentNote">Measured, including after OFF</div></div><div class="metric"><div class="label">Branch power</div><div class="number"><span id="power">—</span><small>W</small></div><div class="foot">Display floor: 0 W</div></div><div class="metric energy"><div class="label">Branch session energy</div><div class="number"><span id="wh">—</span><small>Wh</small></div><div class="foot quality">Software integration</div></div><div class="metric energy"><div class="label">Branch session charge</div><div class="number"><span id="ah">—</span><small>Ah</small></div><div class="foot quality">Software integration</div></div></section>
<section class="controls" aria-label="Load controls"><label>Test identifier <input id="testId" maxlength="32" placeholder="Pack-A-001" autocomplete="off" style="font:inherit;padding:10px;max-width:180px"></label><button id="start" class="start" disabled>Start discharge</button><button id="stop" class="stop" disabled>Load OFF</button><span class="spacer"></span><button id="newSession" class="subtle" disabled>New session</button></section><p id="message" role="status" aria-live="polite">Connecting to the tester…</p>
<article class="panel"><div class="panel-head"><h2>Named discharge run</h2><span id="runName" class="muted">No run started</span></div><div class="readings"><div>Measured charge<strong id="runAh">—</strong></div><div>Measured energy<strong id="runWh">—</strong></div><div>Elapsed, including cooling<strong id="runElapsed">—</strong></div></div><p class="foot" id="runStatus">Requires the resistor sensor. Pauses at 80°C; resumes below 65°C after at least 60 seconds off. Pack cutoff: 42 V.</p></article>
<article class="panel"><div class="panel-head"><h2>Saved runs</h2><button id="refreshRuns" class="subtle">Refresh</button></div><p class="foot" id="storageStatus">Reading storage…</p><div id="savedRuns"></div></article>
<article class="panel estimate-panel"><div class="panel-head"><h2>Estimated whole-pack consumption</h2><span class="muted">Includes tester overhead</span></div><div class="readings"><div>Estimated current<strong id="estimatedCurrent">—</strong></div><div>Estimated power<strong id="estimatedPower">—</strong></div><div>Estimated session energy<strong id="estimatedWh">—</strong></div><div>Estimated session charge<strong id="estimatedAh">—</strong></div></div><p class="foot" id="overheadNote">Uncalibrated estimate · assumes the tester is powered from the pack being measured.</p></article>
<section class="chart-grid" aria-label="Session charts"><article class="panel wide"><div class="panel-head"><h2>Voltage & current</h2><label><span class="sr">Chart time range</span><select id="range" class="range"><option value="300000">Last 5 minutes</option><option value="1800000">Last 30 minutes</option><option value="0">Session</option></select></label></div><div class="legend"><span><i class="dot" style="--color:#44e6ff"></i>Voltage · left / V</span><span><i class="dot" style="--color:#bcff48"></i>Branch current · right / A</span><span><i class="dot" style="--color:#ff73df"></i>Estimated pack current · right / A</span></div><canvas id="electrical" aria-label="Measured voltage and current over time"></canvas><div class="foot" id="historyNote">One-second chart samples · device keeps up to four hours in RAM</div></article>
<article class="panel wide"><div class="panel-head"><h2>Power draw</h2><span class="muted">W</span></div><div class="legend"><span><i class="dot" style="--color:#bcff48"></i>Measured load branch</span><span><i class="dot" style="--color:#ff73df"></i>Estimated whole pack</span><span><i class="dot" style="--color:#44e6ff"></i>Assumed tester overhead</span></div><canvas id="powerChart" aria-label="Measured branch power and estimated total pack power with tester overhead"></canvas></article>
<article class="panel"><div class="panel-head"><h2>Temperatures</h2><span class="muted">°C</span></div><div class="legend"><span><i class="dot" style="--color:#bcff48"></i>Pack 1</span><span><i class="dot" style="--color:#44e6ff"></i>Pack 2</span><span><i class="dot" style="--color:#ff73df"></i>Board</span><span><i class="dot" style="--color:#ffad71"></i>Resistor</span></div><canvas id="temperatures" aria-label="Pack, board and resistor temperatures"></canvas><div class="readings"><div>Pack 1<strong id="temp0">—</strong></div><div>Pack 2<strong id="temp1">—</strong></div><div>Board · INA238 die<strong id="board">—</strong></div><div>Resistor<strong id="resistor">—</strong></div></div></article>
<article class="panel"><div class="panel-head"><h2>Delivered this session</h2></div><div class="legend"><span><i class="dot" style="--color:#bcff48"></i>Energy · left / Wh</span><span><i class="dot" style="--color:#44e6ff"></i>Charge · right / Ah</span><span>Solid: measured branch · dashed: estimated whole pack</span></div><canvas id="energy" aria-label="Integrated delivered watt-hours and amp-hours over time"></canvas><div class="readings"><div>Coverage<strong id="coverage">—</strong></div><div>Accounting<strong id="quality">Waiting for samples</strong></div></div></article>
<article class="panel wide"><div class="panel-head"><h2>Series groups</h2><span class="muted" id="cellNote">Waiting for EGO</span></div><div class="row"><label class="foot">Plot <select id="groupSelect" class="range" aria-label="Series group to plot"><option value="all">All 14 groups</option></select></label><label class="foot"><input type="checkbox" id="cellJitter" checked style="accent-color:var(--blue)"> Visual jitter ±0.0005 V</label><label class="foot"><input type="checkbox" id="cellSmooth" checked style="accent-color:var(--mint)"> Smooth small changes</label></div><div class="legend" id="groupLegend"></div><canvas id="groups" aria-label="Series group voltages with load ON and OFF markers"></canvas><p class="foot">Jitter adds visual separation, not measured variation. Optional smoothing calms small fluctuations; changes of 20 mV or more and load transitions pass directly through. Smaller changes can lag by a few seconds. Disable both options for exact sample values. Lime lines mark load ON; white lines mark load OFF. All transitions in the visible session history appear on every chart; labels are spaced to avoid crowding. History timestamps are sampled to about one second, with the latest ON/OFF edges shown at their recorded times · about 10 mV voltage resolution. Rebound is relative to each group's last loaded reading; the readings are not simultaneous.</p><div class="cells" id="cells"></div><p class="foot">Polling continues after Load OFF. Stale values are dimmed. Resistance is the last steady-load estimate, with its age; it includes slow sag and drift and is not instantaneous ESR.</p></article></section>
<footer><div>Measured Ah/Wh cover the load branch. Estimated whole-pack values add assumed board and buck consumption, which bypass the shunt.<br>Named runs record with the browser closed and survive power loss. Live session charts clear on reset; saved runs are retained. Disconnect the pack after testing.</div><div id="device">Battery tester · local dashboard</div></footer>
<dialog id="resetDialog"><h2>Start a new session?</h2><p>This turns the load OFF and clears session totals, chart history, and battery observations. Saved runs are retained. Wake the pack again for a fresh handshake. A discharge requires READY.</p><div class="row"><button id="cancelReset">Keep session</button><button id="confirmReset">New session</button></div></dialog>
</main>
<script>
'use strict';
const $=id=>document.getElementById(id),fmt=(v,n=2)=>Number.isFinite(v)?v.toFixed(n):'—';
let savedRunsAt=0,storage=null;
let snapshot=null,points=[],boot='',generation=0,session=0,after=0,lastContact=0,pending=0,pendingAt=0,busy=false,historyBusy=false,reduced=false,historyAt=0,messageUntil=0;
const colors={mint:'#bcff48',blue:'#44e6ff',amber:'#ff73df'};
const groupColors=['#44e6ff','#bcff48','#ff73df','#ff8b91','#c6a0ff','#66d9e8','#ffad71','#c2dd74','#e894d8','#a5b9ce','#73baf0','#e7d4a2','#a3dfc2','#d3b4b4'];
const valid=v=>typeof v==='number'&&Number.isFinite(v);
// Display only. Raw JSON/history, accounting and controller safety stay signed.
const displayFloor=v=>valid(v)?Math.max(0,v):v;
const duration=seconds=>{seconds=Math.max(0,Math.floor(seconds||0));return [Math.floor(seconds/3600),Math.floor(seconds/60)%60,seconds%60].map(v=>String(v).padStart(2,'0')).join(':');};
const message=(text,hold=0)=>{$('message').textContent=text;messageUntil=performance.now()+hold;};
async function request(url,options={}){const controller=new AbortController(),timer=setTimeout(()=>controller.abort(),2500);try{const r=await fetch(url,{cache:'no-store',...options,signal:controller.signal});const text=await r.text();let body;try{body=JSON.parse(text);}catch{body={message:text};}if(!r.ok)throw new Error(body.message||`HTTP ${r.status}`);return body;}finally{clearTimeout(timer);}}
function inaFaultNote(s){
  if(s.state!=='FAULT'||!s.reason.startsWith('INA238'))return '';
  const info=[];
  if(['INA238 I2C read failed','INA238 ID/init failed'].includes(s.reason)&&Number.isInteger(s.detail)&&s.detail>0){
    const reg=s.detail>>>8,stage=s.detail&0xF0,status=s.detail&15;
    const why={16:`register select status ${status}`,32:`read returned ${status} bytes`,48:`read buffer ended at byte ${status}`,64:`write status ${status}`,80:'unexpected device ID',96:'bus initialization failed'}[stage];
    if(why)info.push(`${reg===255?'I2C bus':`register 0x${reg.toString(16).padStart(2,'0').toUpperCase()}`} · ${why}`);
  }
  info.push(valid(s.inaAge)?`fault is latched; newest valid reading is now ${fmt(s.inaAge,2)}s old`:'fault is latched; no valid INA reading yet');
  if(valid(s.inaReadUs))info.push(`latest read attempt ${fmt(s.inaReadUs/1000,1)}ms`);
  if(s.inaLastError&&s.inaLastError!=='none'&&s.inaLastError!==s.reason)info.push(`last sensor error: ${s.inaLastError}`);
  info.push('Load ON is locked; New session reinitializes the sensor');return info.join(' · ');
}
function update(s){
  const userSession=s.sessionId??s.generation;
  if(boot!==s.boot||session!==userSession){points=[];after=0;reduced=false;boot=s.boot;session=userSession;pending=0;historyAt=performance.now();}
  if(generation!==s.generation)pending=0;generation=s.generation;
  snapshot=s;lastContact=performance.now();$('connection').textContent='Live · local Wi-Fi';$('connection').className='badge';
  $('packName').textContent=s.profile==='BENCH'?'Bench supply':(s.series?`EGO ${s.series}S battery`:'EGO · waiting for pack');
  $('topology').textContent=s.series?`${s.series}S × ${s.parallel}P`:'—';$('nominal').textContent=valid(s.nominalAh)?`${fmt(s.nominalAh)} Ah`:'—';
  $('state').textContent=s.state.replaceAll('_',' ');$('state').className='state'+(s.state==='FAULT'?' fault':s.load?' running':'');
  $('load').textContent=s.load?'ON':'OFF';$('elapsed').textContent=duration(s.run.seconds);
  for(const [key,n] of [['voltage',2],['current',3],['power',1]])$(key).textContent=fmt(key==='voltage'?s[key]:displayFloor(s[key]),n);
  const estimate=s.estimate;
  $('estimatedCurrent').textContent=estimate&&valid(estimate.current)?`${fmt(displayFloor(estimate.current),3)} A`:'—';
  $('estimatedPower').textContent=estimate&&valid(estimate.power)?`${fmt(displayFloor(estimate.power),2)} W`:'—';
  $('estimatedWh').textContent=estimate&&s.energy.started?`${fmt(estimate.wh,3)} Wh${estimate.incomplete?' · partial':''}`:'—';
  $('estimatedAh').textContent=estimate&&s.energy.started?`${fmt(estimate.ah,4)} Ah${estimate.incomplete?' · partial':''}`:'—';
  $('overheadNote').textContent=estimate?.enabled?`Uncalibrated model: ${fmt(estimate.board5VW,2)} W at the 5 V rail ÷ ${fmt(estimate.buckEfficiency*100,0)}% buck efficiency = ${fmt(estimate.board5VW/estimate.buckEfficiency,2)} W overhead. Assumes power from this pack/supply. Estimates continue after Load OFF; missing measurement intervals are excluded.`:'Tester overhead estimate disabled.';
  $('wh').textContent=s.energy.started?fmt(s.energy.wh,3):'—';$('ah').textContent=s.energy.started?fmt(s.energy.ah,4):'—';
  $('temp0').textContent=valid(s.pack0)?`${fmt(s.pack0,1)} °C`:'—';$('temp1').textContent=valid(s.pack1)?`${fmt(s.pack1,1)} °C`:'—';$('board').textContent=valid(s.board)?`${fmt(s.board,1)} °C`:'—';
  const gapInfo=`${s.energy.gaps||0} gap${s.energy.gaps===1?'':'s'} · ${fmt(s.energy.missingSeconds||0,1)}s unmeasured`;
  $('coverage').textContent=duration(s.energy.coveredSeconds);$('quality').textContent=s.energy.incomplete?`Partial · ${gapInfo}`:'Continuous · software estimate';
  $('currentNote').textContent='Display floor: 0 A';
  $('currentNote').title=`Raw current: ${fmt(s.current,4)} A · shunt: ${fmt(valid(s.shuntV)?s.shuntV*1e6:null,1)} µV. Signed measurements remain in the API and safety checks.`;
  document.querySelectorAll('.quality').forEach(el=>{el.textContent=s.energy.incomplete?`Partial · ${fmt(s.energy.missingSeconds||0,1)}s unmeasured`:'Software integration';el.className='foot quality'+(s.energy.incomplete?' warning':'');});
  $('resistor').textContent=valid(s.loadTemperature)?`${fmt(s.loadTemperature,2)} °C`:'Unavailable';
  const d=s.discharge;if(d){$('runName').textContent=d.name||'No run started';$('runAh').textContent=d.id?`${fmt(d.ah,4)} Ah${d.incomplete?' · partial':''}`:'—';$('runWh').textContent=d.id?`${fmt(d.wh,3)} Wh${d.incomplete?' · partial':''}`:'—';$('runElapsed').textContent=d.id?duration(d.seconds):'—';$('runStatus').textContent=s.state==='COOLING'?`Cooling · ${fmt(s.loadTemperature,1)}°C. Resume below 65°C with fresh pack data; minimum off time remaining ${Math.ceil(d.coolMinSeconds)}s.`:d.active&&s.linkRecovering?`Pack replies missing · ${Math.ceil(d.packGraceSeconds)}s remaining before shutdown. Independent protection remains active.`:d.active?'Recording discharge. Stop ends the run and cancels automatic resume.':d.saving?'Saving final measurements…':d.id?`Run ended: ${s.reason}. CSV appears below after saving.`:'Requires the resistor sensor. Pause at 80°C; resume below 65°C after 60 seconds off. Total pack cutoff: 42 V.';}
  $('testId').disabled=!!d?.active||busy||!!pending;
  $('start').disabled=busy||!!pending||!s.canStart||(s.profile==='EGO'&&!!s.discharge&&(!s.loadSensorFitted||s.loadTemperature>=80||!storage?.available||storage?.busy));$('stop').disabled=false;$('newSession').disabled=busy||s.switchOffLatched;
  const cells=s.cells.filter(c=>valid(c.v)&&!c.stale),min=cells.length?Math.min(...cells.map(c=>c.v)):null,max=cells.length?Math.max(...cells.map(c=>c.v)):null;
  const idx=s.cells.findIndex(c=>c.v===min&&!c.stale);
  $('minimum').textContent=idx>=0?`G${String(idx+1).padStart(2,'0')} · ${fmt(min)} V`:'—';$('spread').textContent=cells.length===14?`${fmt((max-min)*1000,0)} mV`:'—';
  $('cellNote').textContent=s.profile==='BENCH'?'Pack interface paused':`${cells.length}/14 fresh groups`;
  $('cells').replaceChildren(...s.cells.map((c,i)=>{const box=document.createElement('div');box.className='cell'+(c.stale?' stale':'')+(i===idx?' min':'');
    const label=document.createElement('span');label.textContent=`GROUP ${String(i+1).padStart(2,'0')}`;const v=document.createElement('strong');v.textContent=valid(c.v)?`${fmt(c.v)} V`:'—';
    const info=document.createElement('small');info.textContent=c.stale?'Stale / unavailable':`${fmt(c.age,1)}s old`;
    const recovery=document.createElement('small');recovery.textContent=valid(c.reboundMV)?`${c.reboundMV>=0?'+':''}${fmt(c.reboundMV,0)} mV at ${fmt(c.reboundSeconds,1)}s after OFF`:'';
    recovery.title=valid(c.beforeOffAge)?`Reference read ${fmt(c.beforeOffAge,2)}s before OFF`:'';
    const resistance=document.createElement('small');resistance.textContent=valid(c.mohm)?`${fmt(c.mohm,0)} mΩ · ${s.load?'loaded':'last loaded'} · ${fmt(c.resistanceAge,1)}s old`:'';
    box.append(label,v,info,recovery,resistance);return box;}));
  const alerts=[];if(s.state==='FAULT')alerts.push(`${s.reason}${s.detail?' · detail '+s.detail:''}`);else if(s.state==='COMPLETE')alerts.push(`Test stopped: ${s.reason}${s.detail?' · group/detail '+s.detail:''}. New session is required before another start.`);
  if(s.energy.incomplete)alerts.push(`Accounting: ${gapInfo}${s.energy.readErrors?`; ${s.energy.readErrors} read error(s), last: ${s.energy.lastError}`:''}. Missing intervals are excluded; fresh readings do not erase earlier gaps.`);
  if(s.linkRecovering)alerts.push(s.discharge?.active?`Pack telemetry unavailable. ${Math.ceil(s.discharge.packGraceSeconds)}s grace remaining; load is ${s.load?'ON':'OFF'}.`:s.retryAt?`Pack link interrupted (${s.lastLinkFault}). Fresh handshake retry in ${Math.max(0,(s.retryAt-s.now)/1000).toFixed(1)}s; load remains OFF.`:`Recovering pack data after ${s.lastLinkFault}. Wake the pack if it is asleep; a new START/ADJUST handshake is required. Load will stay OFF until an explicit Load ON.`);
  const inaNote=inaFaultNote(s);if(inaNote)alerts.push(inaNote);
  if(s.voltage===null)alerts.push('INA measurements are unavailable or stale.');
  $('alert').style.display=alerts.length?'block':'none';$('alert').textContent=alerts.join(' ');
  if(pending&&s.control.id===pending){message(s.control.accepted?'Load ON accepted by the controller.':'Load ON rejected. Check READY, fresh readings and button 2 release.',5000);pending=0;}
  else if(pending&&performance.now()-pendingAt>4000){message('Start was not confirmed. Check the state; no automatic retry.',5000);pending=0;}
  else if(!pending&&!busy&&performance.now()>=messageUntil){const hints={WAIT_PACK:'Wake the standalone EGO pack to connect.',HANDSHAKE:'Reading battery information…',OBSERVE:s.reobserving?`Load OFF · monitoring rebound and preparing Load ON · ${s.observations}/3 fresh unloaded sweeps. Session totals retained.`:`Checking unloaded readings · ${s.observations}/3 sweeps.`,COOLING:'Cooling the resistor. Automatic resume requires below 65°C, at least 60 seconds off, and fresh pack readings. Stop cancels resume.',READY:'Ready. Load ON runs the configured safety checks before switching.',DISCHARGING:'Discharging. Load OFF or physical button 2 stops the load.',COMPLETE:'Results retained. EGO cutoff keeps monitoring rebound; another start requires New session and healthy readings.',FAULT:'Load commanded OFF. Resolve the fault before starting a new session.'};message(hints[s.state]||'Initializing…');}
  $('device').textContent=`Firmware ${s.version} · ${s.wifi.ip} · ${s.wifi.rssi} dBm`;
  $('historyNote').textContent=s.wifi.historySeconds?`Smooth curves · zero-clipped A/W · one-second samples · ${s.wifi.historySeconds/3600}h history${reduced?' · older history reduced for display':''}`:'Chart history unavailable; live readings and accounting remain active';
}
async function history(){if(historyBusy||!snapshot)return;historyBusy=true;const expectedBoot=boot,expectedSession=session;try{const data=await request(`/api/history?after=${after}`);if(data.boot!==expectedBoot||data.generation!==expectedSession||boot!==expectedBoot||session!==expectedSession)return;reduced||=data.reduced;
  for(const p of data.points)if(p[1]>after){points.push(p);after=p[1];}if(points.length){const cutoff=points[points.length-1][0]-14400000;points=points.filter(p=>p[0]>=cutoff);}if(points.length>14400)points.splice(0,points.length-14400);drawAll();
}catch{/* The next poll resumes by sequence; accounting lives on the device. */}finally{historyBusy=false;}}
async function poll(){let live=false;try{update(await request('/api/state'));live=true;}catch{offline();}if(live&&(!savedRunsAt||performance.now()-savedRunsAt>=5000)){savedRunsAt=performance.now();void refreshRuns();}if(live&&performance.now()-historyAt>=1000){historyAt=performance.now();void history();}setTimeout(poll,500);}
function offline(){if(!lastContact||performance.now()-lastContact>3500){$('connection').textContent='Disconnected · last readings';$('connection').className='badge offline';$('start').disabled=true;$('newSession').disabled=true;message('Connection lost. Readings are frozen; local control and accounting continue. Physical button 2 stops the load.');}}
async function control(action){if(!snapshot)return;const name=$('testId').value.trim();if(action==='start'&&snapshot.profile==='EGO'&&!/^[A-Za-z0-9][A-Za-z0-9 ._-]{0,31}$/.test(name)){message('Enter a test identifier (1–32 characters, starting with a letter or digit).',5000);return;}if(action!=='start')pending=0;busy=true;$('start').disabled=true;$('newSession').disabled=true;message(action==='stop'?'Requesting load OFF…':'Sending request…');try{const response=await request(`/api/${action}`,{method:'POST',headers:{'X-Control-Token':snapshot.token,'X-Session':String(snapshot.generation),'X-Test-ID':name}});if(response.requestId){pending=response.requestId;pendingAt=performance.now();}message(response.message,5000);}catch(e){message(`Command not confirmed: ${e.message}. Check the actual load state.`,5000);}finally{busy=false;}}
async function refreshRuns(){try{storage=await request('/api/runs');if(storage.initializing){$('storageStatus').textContent='Reading saved recordings…';setTimeout(refreshRuns,1000);return;}$('storageStatus').textContent=storage.available?`${fmt(storage.usedBytes/1048576,2)} MiB used · ${fmt(storage.freeBytes/1048576,2)} MiB free · largest free block ${fmt(storage.largestFreeBytes/1048576,2)} MiB of ${fmt(storage.capacityBytes/1048576,2)} MiB${storage.busy?' · recording is saving':''}`:'Storage unavailable. Install the matching partition table; existing data is never automatically formatted.';const rows=[];for(const r of storage.runs||[]){const row=document.createElement('p'),text=document.createElement('span');text.textContent=`${r.name} · ${r.status} · ${fmt(r.bytes/1048576,2)} MiB allocated (${fmt(r.recordBytes/1024,1)} KiB data) · ${fmt(r.ah,4)} Ah · ${fmt(r.wh,3)} Wh${r.partial?' · partial':''} · ${r.reason} `;row.append(text);if(r.status!=='recording'&&!storage.busy&&!snapshot?.load){const link=document.createElement('a');link.textContent='Download CSV';link.href=`/api/run.csv?id=${r.id}`;row.append(link);const remove=document.createElement('button');remove.className='subtle';remove.textContent='Delete';remove.addEventListener('click',async()=>{if(!confirm(`Permanently delete “${r.name}” and reclaim ${fmt(r.bytes/1048576,2)} MiB? This cannot be undone.`))return;try{await request(`/api/delete-run?id=${r.id}`,{method:'POST',headers:{'X-Control-Token':snapshot.token}});await refreshRuns();}catch(e){message(`Could not delete recording: ${e.message}`,5000);}});row.append(remove);}rows.push(row);}$('savedRuns').replaceChildren(...rows);}catch{$('storageStatus').textContent='Saved-run list unavailable; retry Refresh.';}}
$('refreshRuns').addEventListener('click',refreshRuns);
$('start').addEventListener('click',()=>control('start'));$('stop').addEventListener('click',()=>control('stop'));
$('newSession').addEventListener('click',()=>$('resetDialog').showModal());$('cancelReset').addEventListener('click',()=>$('resetDialog').close());$('confirmReset').addEventListener('click',()=>{$('resetDialog').close();control('reset');});
// Cosmetic, deterministic pseudo-random jitter per group/reply time. Never
// modify the sample, cards, API or calculations. Stable across redraws.
const CELL_JITTER_V=0.0005;
const CELL_SMOOTH_TAU_MS=3000,CELL_STEP_V=0.020;
function cellJitter(group,replyMs){
  let x=(replyMs>>>0)^Math.floor(replyMs/4294967296)^Math.imul(group+1,0x9e3779b9);
  x=Math.imul(x^(x>>>16),0x21f0aaad);
  x=Math.imul(x^(x>>>15),0x735a2d97);
  return (((x^(x>>>15))>>>0)/4294967295*2-1)*CELL_JITTER_V;
}
function plotValue(p,s){
  const v=s.group===undefined?p[s.index]:p[12]?.[s.group]?.[0];
  if(s.group!==undefined && s.jitter && valid(v))return v+cellJitter(s.group,plotTime(p,s));
  return s.floorZero?displayFloor(v):v;
}
const plotTime=(p,s)=>s.group===undefined?p[0]:p[0]-(p[12]?.[s.group]?.[1]||0);
function loadMarkers(s,data=points){
  const markers=[];let priorLoad=null;
  // History is sampled once per second, so it preserves repeated transitions
  // across the session even though the live state only exposes the latest pair.
  for(const p of data){
    if(!valid(p[0])||!valid(p[10]))continue;
    const load=!!p[10];
    if(priorLoad!==null&&load!==priorLoad)markers.push({at:p[0],label:load?'ON':'OFF',color:load?colors.mint:'#eef8ff'});
    priorLoad=load;
  }
  // Replace the newest sampled edge of each kind with its exact command time.
  for(const m of [{at:s?.loadStarted,label:'ON',color:colors.mint},{at:s?.recoveryStarted,label:'OFF',color:'#eef8ff'}]){
    if(!valid(m.at)||m.at<=0)continue;
    let nearest=-1,distance=1501;
    for(let i=0;i<markers.length;i++)if(markers[i].label===m.label&&Math.abs(markers[i].at-m.at)<distance){nearest=i;distance=Math.abs(markers[i].at-m.at);}
    if(nearest>=0)markers.splice(nearest,1);
    markers.push(m);
  }
  return markers.sort((a,b)=>a.at-b.at);
}
function chartRuns(data,s,lo,gapLimit,markers=[]){
  const runs=[],rawSeries={...s,jitter:false};let run=[],previous=null,previousRaw=null,filtered=null;
  const flush=()=>{if(run.length)runs.push(run);run=[];previousRaw=null;filtered=null;};
  for(const p of data){
    const v=plotValue(p,rawSeries),at=plotTime(p,s);
    if(!valid(v)){flush();continue;}
    if(at<lo||(previous!==null&&at<=previous))continue;
    if(previous!==null&&at-previous>gapLimit)flush();
    const transition=run.length>0&&(p[10]!==run[run.length-1].load||markers.some(m=>m.at>previous&&m.at<=at));
    // Use raw readings to detect a step, before adding cosmetic jitter. Reset
    // at transitions/gaps; never average across missing data or round a step.
    const step=transition||(s.group!==undefined&&previousRaw!==null&&
      (Math.abs(v-previousRaw)>=CELL_STEP_V-1e-9||(s.smooth&&Math.abs(v-filtered)>=CELL_STEP_V-1e-9)));
    filtered=s.group===undefined||!s.smooth||filtered===null||step?v:
      filtered+(v-filtered)*-Math.expm1(-(at-previous)/CELL_SMOOTH_TAU_MS);
    const shown=filtered+(s.group!==undefined&&s.jitter?cellJitter(s.group,at):0);
    run.push({at,v:shown,load:p[10],step});previous=at;previousRaw=v;
  }
  flush();return runs;
}
// Monotone cubic interpolation through the plotted points, with bounded
// tangents. No invented extrema or bridging missing data. The optional group
// filter above is separate from this purely geometric curve interpolation.
function smoothTrace(ctx,samples){
  if(!samples.length)return;
  ctx.moveTo(samples[0].x,samples[0].y);
  if(samples.length===1){ctx.lineTo(samples[0].x+.01,samples[0].y);return;}
  const slopes=[];
  for(let i=1;i<samples.length;i++)slopes.push((samples[i].y-samples[i-1].y)/(samples[i].x-samples[i-1].x));
  const tangent=(left,right)=>left*right>0?2/(1/left+1/right):0;
  for(let i=0;i<slopes.length;i++){
    const a=samples[i],b=samples[i+1],h=b.x-a.x,d=slopes[i];
    // Do not round the transition where commanded load state changed.
    if(a.load!==b.load||b.step){ctx.lineTo(b.x,b.y);continue;}
    let m0=i?tangent(slopes[i-1],d):d,m1=i+1<slopes.length?tangent(d,slopes[i+1]):d;
    if(d===0)m0=m1=0;
    else{const norm=Math.hypot(m0/d,m1/d);if(norm>3){m0*=3/norm;m1*=3/norm;}}
    const low=Math.min(a.y,b.y),high=Math.max(a.y,b.y),bound=v=>Math.max(low,Math.min(high,v));
    ctx.bezierCurveTo(a.x+h/3,bound(a.y+m0*h/3),b.x-h/3,bound(b.y-m1*h/3),b.x,b.y);
  }
}
function draw(id,series){
  const canvas=$(id),ctx=canvas.getContext('2d'),w=canvas.clientWidth,h=canvas.clientHeight,dpr=Math.min(devicePixelRatio||1,2);
  canvas.width=Math.round(w*dpr);canvas.height=Math.round(h*dpr);ctx.scale(dpr,dpr);
  const L=48,R=46,T=18,B=32,pw=w-L-R,ph=h-T-B;if(pw<=0)return;
  const windowMs=Number($('range').value),last=points.length?points[points.length-1][0]:0,first=points.length?points[0][0]:0;
  const lo=windowMs?Math.max(first,last-windowMs):first,hi=Math.max(lo+1000,last),data=points.filter(p=>p[0]>=lo);
  const gapLimit=Math.max(3000,(hi-lo)/Math.max(data.length,1)*2.5);
  const markers=loadMarkers(snapshot);
  const traces=series.map(s=>({...s,runs:chartRuns(data,s,lo,gapLimit,markers)}));
  const axes=[0,1].map(axis=>{
    let min=Infinity,max=-Infinity;const members=traces.filter(s=>s.axis===axis);
    for(const s of members)for(const run of s.runs)for(const p of run){min=Math.min(min,p.v);max=Math.max(max,p.v);}
    if(min===Infinity)return null;
    const pad=Math.max((max-min)*.12,id==='groups'?.01:Math.abs(max)*.015,.005);
    return [members.every(s=>s.floorZero)?Math.max(0,min-pad):min-pad,max+pad];
  });
  ctx.font='600 11px Quicksand, system-ui';ctx.lineWidth=1;
  for(let i=0;i<=4;i++){
    const y=T+ph*i/4;ctx.strokeStyle='#26364a';ctx.beginPath();ctx.moveTo(L,y);ctx.lineTo(w-R,y);ctx.stroke();
    for(let axis=0;axis<2;axis++){
      const range=axes[axis];if(!range)continue;
      const v=range[1]-(range[1]-range[0])*i/4;ctx.fillStyle=series.find(s=>s.axis===axis).color;ctx.textAlign=axis?'left':'right';
      ctx.fillText(v.toFixed(Math.abs(v)>=10?1:2),axis?w-R+8:L-8,y+4);
    }
  }
  ctx.fillStyle='#a0b3c9';ctx.textAlign='center';const origin=snapshot?.energy.started||first;
  for(let i=0;i<=4;i++){
    const t=lo+(hi-lo)*i/4,seconds=Math.max(0,(t-origin)/1000);
    ctx.fillText(seconds>=3600?`${(seconds/3600).toFixed(1)}h`:seconds>=60?`${(seconds/60).toFixed(1)}m`:`${seconds.toFixed(0)}s`,L+pw*i/4,h-9);
  }
  let any=false;ctx.save();ctx.beginPath();ctx.rect(L,T,pw,ph);ctx.clip();ctx.lineCap='round';ctx.lineJoin='round';
  for(const s of traces){
    const range=axes[s.axis];if(!range)continue;
    ctx.strokeStyle=s.color;ctx.lineWidth=s.dash?1.7:2.1;ctx.setLineDash(s.dash?[5,5]:[]);ctx.beginPath();
    for(const run of s.runs){
      any=true;smoothTrace(ctx,run.map(p=>({x:L+(p.at-lo)/(hi-lo)*pw,y:T+(range[1]-p.v)/(range[1]-range[0])*ph,load:p.load,step:p.step})));
    }
    ctx.stroke();
  }
  ctx.setLineDash([]);
  let lastLabelX=-Infinity;
  for(const marker of markers){
    if(marker.at<lo||marker.at>hi)continue;
    const x=L+(marker.at-lo)/(hi-lo)*pw;ctx.strokeStyle=marker.color;ctx.lineWidth=1;ctx.setLineDash([3,5]);ctx.beginPath();ctx.moveTo(x,T);ctx.lineTo(x,T+ph);ctx.stroke();ctx.setLineDash([]);
    if(x-lastLabelX>=30){const nearRight=x>w-R-32;ctx.fillStyle=marker.color;ctx.textAlign=nearRight?'right':'left';
      ctx.fillText(marker.label,x+(nearRight?-5:5),T+(marker.label==='ON'?12:26));lastLabelX=x;}
  }
  ctx.restore();if(!any){ctx.fillStyle='#a0b3c9';ctx.textAlign='center';ctx.fillText('Waiting for measurements',w/2,h/2);}
}
function drawAll(){
  draw('electrical',[{index:2,axis:0,color:colors.blue},{index:3,axis:1,color:colors.mint,floorZero:true},{index:13,axis:1,color:colors.amber,dash:true,floorZero:true}]);
  draw('powerChart',[{index:4,axis:0,color:colors.mint,floorZero:true},{index:14,axis:0,color:colors.amber,dash:true,floorZero:true},{index:17,axis:0,color:colors.blue,dash:true,floorZero:true}]);
  draw('temperatures',[{index:5,axis:0,color:colors.mint},{index:6,axis:0,color:colors.blue},{index:7,axis:0,color:colors.amber},{index:19,axis:0,color:'#ffad71'}]);
  draw('energy',[{index:9,axis:0,color:colors.mint,floorZero:true},{index:8,axis:1,color:colors.blue,floorZero:true},{index:16,axis:0,color:colors.mint,dash:true,floorZero:true},{index:15,axis:1,color:colors.blue,dash:true,floorZero:true}]);
  const selected=$('groupSelect').value;
  const jitter=$('cellJitter').checked,smooth=$('cellSmooth').checked;
  draw('groups',groupColors.map((color,group)=>({color,group,axis:0,jitter,smooth})).filter(s=>selected==='all'||s.group===Number(selected)));
}
for(let i=0;i<14;i++){const option=document.createElement('option');option.value=String(i);option.textContent=`Group ${i+1}`;$('groupSelect').append(option);const label=document.createElement('span'),dot=document.createElement('i');dot.className='dot';dot.style.setProperty('--color',groupColors[i]);label.append(dot,document.createTextNode(`G${i+1}`));$('groupLegend').append(label);}
$('cellJitter').addEventListener('change',drawAll);
$('cellSmooth').addEventListener('change',drawAll);
if(document.fonts){document.fonts.ready.then(drawAll);document.fonts.addEventListener('loadingdone',drawAll);}
$('groupSelect').addEventListener('change',drawAll);$('range').addEventListener('change',drawAll);new ResizeObserver(drawAll).observe($('electrical'));setInterval(offline,500);drawAll();poll();
</script></body></html>
)DASHBOARD";
