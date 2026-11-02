// Production dashboard JavaScript with mocked DOM/canvas and device responses.
// This checks behavior, not browser layout or live HTTP/WiFi hardware.
const fs=require('fs'),vm=require('vm'),assert=require('assert/strict');
const html=fs.readFileSync(__dirname+'/../web/dashboard.html','utf8');
const script=html.match(/<script>([\s\S]*?)<\/script>/)[1];
const calls=[],elements=new Map(),errors=[],markerLabels=[],markerLines=[];let clock=1000,canvasId='',dash=[],move=[];
function element(id=''){
 const e={id,checked:id==='cellJitter'||id==='cellSmooth',textContent:'',className:'',disabled:false,style:{setProperty(){}},children:[],listeners:{},clientWidth:700,clientHeight:230,value:id==='range'?'300000':id==='groupSelect'?'all':id==='testId'?'Pack-A':'',
  append(...kids){this.children.push(...kids);},replaceChildren(...kids){this.children=kids;},addEventListener(type,fn){this.listeners[type]=fn;},showModal(){this.open=true;},close(){this.open=false;},getContext(){canvasId=id;return ctx;}};return e;
}
const ctx=new Proxy({}, {get(o,k){if(k in o)return o[k];return (...args)=>{if(k==='fillText'&&['ON','OFF'].includes(args[0]))markerLabels.push({canvas:canvasId,label:args[0],x:args[1],y:args[2]});if(k==='setLineDash')dash=args[0];if(k==='moveTo')move=args;if(k==='lineTo'&&dash.join(',')==='3,5'&&args[0]===move[0])markerLines.push({canvas:canvasId,x:args[0]});for(const n of args)if(typeof n==='number')assert.ok(Number.isFinite(n),`non-finite canvas coordinate in ${k}`);};},set(o,k,v){o[k]=v;return true;}});
const get=id=>{if(!elements.has(id))elements.set(id,element(id));return elements.get(id);};
const base={version:'1.8',boot:'boot-a',token:'test-token',generation:1,now:600000,state:'READY',profile:'EGO',reason:'none',detail:0,load:false,canStart:true,switchOffLatched:false,observations:3,series:14,parallel:2,nominalAh:5,voltage:53.3,current:0.03,power:1.599,pack0:28,pack1:29,board:33,loadTemperature:null,loadSensorFitted:false,energy:{ah:.6,wh:32,started:1000,coveredSeconds:590,incomplete:false},run:{ah:0,wh:0,seconds:0},control:{id:0,accepted:false},wifi:{ip:'192.168.1.10',rssi:-45,historySeconds:14400},cells:Array.from({length:14},(_,i)=>({v:3.8+i*.001,age:1,stale:false,mohm:null,sag:null}))};
const history={boot:'boot-a',generation:1,reduced:false,points:Array.from({length:60},(_,i)=>[541000+i*1000,i+1,53.3-i*.001,2.5,133,28+i*.01,29,33,i*.01,i*.5,1,0,Array.from({length:14},(_,g)=>[3.8+g*.01,100+g*10])])};
const context=vm.createContext({document:{getElementById:get,createElement:()=>element(),createTextNode:text=>({textContent:text}),querySelectorAll:()=>[get('quality1'),get('quality2')]},devicePixelRatio:1,performance:{now:()=>clock},ResizeObserver:class{observe(){}},setTimeout:()=>1,clearTimeout:()=>{},setInterval:()=>1,AbortController,console,
 fetch:async(url,options)=>{calls.push({url,options});let body=url==='/api/state'?base:url.startsWith('/api/history')?history:{message:'Queued',requestId:url==='/api/start'?9:undefined};return {ok:true,text:async()=>JSON.stringify(body)};}});
vm.runInContext(script,context);
const run=code=>vm.runInContext(code,context),state=s=>{context.nextState=s;run('update(nextState)');};
const flush=()=>new Promise(resolve=>setImmediate(resolve));
(async()=>{
 await flush();await flush();
 assert.equal(get('topology').textContent,'14S × 2P');assert.equal(get('nominal').textContent,'5.00 Ah');assert.equal(get('current').textContent,'0.030');assert.equal(get('cells').children.length,14);assert.equal(get('start').disabled,false);assert.equal(get('wh').textContent,'32.000');
 await run("control('start')");const post=calls.find(c=>c.url==='/api/start');assert.equal(post.options.method,'POST');assert.equal(post.options.headers['X-Control-Token'],'test-token');assert.equal(post.options.headers['X-Session'],'1');
 state({...base});assert.equal(get('start').disabled,true); // Await controller acknowledgement.
 state({...base,state:'DISCHARGING',load:true,canStart:false,current:2.5,control:{id:9,accepted:true}});assert.equal(get('load').textContent,'ON');assert.equal(get('start').disabled,true);assert.equal(run('pending'),0);
 await run("control('stop')");assert.ok(calls.some(c=>c.url==='/api/stop'&&c.options.method==='POST'));
 state({...base,state:'FAULT',reason:'LOAD FAILED TO SWITCH OFF',switchOffLatched:true,canStart:false,current:2.4});assert.equal(get('load').textContent,'OFF');assert.equal(get('current').textContent,'2.400');assert.equal(get('newSession').disabled,true);assert.match(get('alert').textContent,/FAILED TO SWITCH OFF/);
 state({...base,state:'WAIT_PACK',canStart:false,voltage:null,current:null,power:null,pack0:null,pack1:null,board:null,energy:{...base.energy,incomplete:true}});assert.equal(get('current').textContent,'—');assert.equal(get('temp0').textContent,'—');assert.match(get('quality').textContent,/Partial/);assert.equal(get('wh').textContent,'32.000');
 const oldCalls=calls.length;get('newSession').listeners.click();assert.equal(get('resetDialog').open,true);assert.equal(calls.length,oldCalls);get('cancelReset').listeners.click();assert.equal(get('resetDialog').open,false);
 get('newSession').listeners.click();get('confirmReset').listeners.click();await flush();assert.ok(calls.some(c=>c.url==='/api/reset'));
 state({...base,boot:'boot-b',generation:2,energy:{ah:0,wh:0,started:0,coveredSeconds:0,incomplete:false}});assert.equal(run('points.length'),0);assert.equal(get('wh').textContent,'—');assert.equal(run('after'),0);
 state({...base});clock+=4000;run('offline()');assert.equal(get('start').disabled,true);assert.equal(get('newSession').disabled,true);assert.match(get('connection').textContent,/Disconnected/);assert.match(get('message').textContent,/frozen/);
 context.plotPoints=history.points;run('points=plotPoints;drawAll()'); // finite canvas coordinates at full and narrow widths
 for(const id of ['electrical','temperatures','energy','groups','powerChart'])get(id).clientWidth=300;
 run('drawAll()');get('range').value='0';run('drawAll()');
 // Normal OFF shows re-observation, rebound and a display-only zero floor.
 clock+=6000;
 state({...base,state:'OBSERVE',reason:'user stop',observations:1,reobserving:true,canStart:false,current:-0.002,power:-.1066,shuntV:-.00002,recoveryStarted:590000,cells:base.cells.map(c=>({...c,mohm:50,resistanceAge:4,reboundMV:100,reboundSeconds:3,beforeOffAge:.5}))});
 assert.equal(get('start').disabled,true);assert.match(get('message').textContent,/monitoring rebound/);
 assert.equal(get('current').textContent,'0.000');assert.equal(get('power').textContent,'0.0');assert.match(get('currentNote').title,/-0.0020 A/);assert.equal(run('snapshot.current'),-.002);
 assert.match(get('cells').children[0].children[3].textContent,/\+100 mV at 3.0s/);
 assert.match(get('cells').children[0].children[4].textContent,/last loaded/);
 state(base);assert.equal(get('start').disabled,false);assert.equal(get('wh').textContent,'32.000');assert.equal(get('alert').style.display,'none');
 state({...base,energy:{...base.energy,incomplete:true,gaps:2,missingSeconds:1.5,readErrors:1,lastError:'INA I2C READ'}});
 assert.match(get('quality').textContent,/2 gaps · 1.5s unmeasured/);assert.match(get('alert').textContent,/INA I2C READ/);
 // Fault detail distinguishes a failed transfer from successful but slow reads.
 state({...base,state:'FAULT',canStart:false,reason:'INA238 I2C read failed',detail:0x0520,inaAge:.4,inaReadUs:21000,inaLastError:'INA238 I2C read failed'});
 assert.match(get('alert').textContent,/register 0x05 · read returned 0 bytes/);
 assert.match(get('alert').textContent,/newest valid reading is now 0.40s old/);assert.match(get('alert').textContent,/latest read attempt 21.0ms/);
 assert.equal(get('start').disabled,true);
 state({...base,state:'FAULT',canStart:false,reason:'INA238 stale',inaAge:null,inaLastError:'INA238 I2C read failed'});
 assert.match(get('alert').textContent,/no valid INA reading yet/);assert.match(get('alert').textContent,/fault is latched/);assert.match(get('alert').textContent,/last sensor error: INA238 I2C read failed/);
 state({...base,state:'FAULT',canStart:false,reason:'INA238 read took too long',detail:21,inaAge:.5,inaReadUs:21000});
 assert.ok(!get('alert').textContent.includes('register 0x'));assert.match(get('alert').textContent,/New session reinitializes the sensor/);
 // Estimates never replace the signed measured values, and link generation
 // changes cancel pending starts without clearing session charts/totals.
 state({...base,sessionId:1,estimate:{enabled:true,board5VW:1,buckEfficiency:.8,overheadW:1.25,current:.02145,power:1.1434,ah:.7,wh:33,incomplete:false}});
 assert.equal(get('estimatedCurrent').textContent,'0.021 A');assert.equal(get('estimatedPower').textContent,'1.14 W');
 assert.equal(get('estimatedWh').textContent,'33.000 Wh');assert.equal(get('wh').textContent,'32.000');
 assert.match(get('overheadNote').textContent,/1.25 W overhead/);assert.match(get('overheadNote').textContent,/Uncalibrated/);
 context.plotPoints=history.points;run('points=plotPoints;after=60');
 state({...base,sessionId:1,generation:2,state:'WAIT_PACK',canStart:false,linkRecovering:true,lastLinkFault:'query timeout',recoveryCount:1});
 assert.equal(run('points.length'),60);assert.equal(run('after'),60);assert.equal(get('start').disabled,true);assert.match(get('alert').textContent,/new START\/ADJUST/);
 state({...base,sessionId:1,generation:2,state:'READY',canStart:true});assert.equal(run('points.length'),60);assert.equal(get('start').disabled,false);
 state({...base,sessionId:3,generation:3});assert.equal(run('points.length'),0);assert.equal(run('after'),0);
 // Full four-hour/all-group history must not spread 201600 values into Math.min/max.
 context.plotPoints=Array.from({length:14400},(_,i)=>[1000+i*1000,i+1,53,-.002,-.1066,25,26,30,0,0,0,0,Array.from({length:14},(_,g)=>[3.8+(i%20)*.001,100+g*10]),.02145,1.1434,i*.001,i*.01,1.25,0]);
 get('groupSelect').value='all';run('points=plotPoints;drawAll()');
 get('groupSelect').value='5';get('groupSelect').listeners.change();
 // Clamp only presentation A/W, never null/missing values or cold temperatures.
 assert.equal(run('displayFloor(-0.002)'),0);assert.equal(run('displayFloor(null)'),null);
 assert.equal(run('displayFloor(undefined)'),undefined);assert.ok(Number.isNaN(run('displayFloor(NaN)')));
 assert.equal(run('plotValue([0,0,0,-.002],{index:3,floorZero:true})'),0);
 assert.equal(run('plotValue([0,0,0,0,0,-12],{index:5})'),-12);
 state({...base,current:-.002,power:-.1066,estimate:{...base.estimate,current:-.1,power:-2,ah:0,wh:0,incomplete:false}});
 assert.equal(get('estimatedCurrent').textContent,'0.000 A');assert.equal(get('estimatedPower').textContent,'0.00 W');
 assert.equal(run('snapshot.estimate.current'),-.1);
 // Missing samples, large time gaps and duplicate group timestamps break or
 // shorten runs instead of manufacturing data to smooth across them.
 context.gapData=[[1000,1,50,1],[2000,2,50,null],[3000,3,50,2],[9000,4,50,-.1],[10000,5,50,.1]];
 assert.equal(run('chartRuns(gapData,{index:3,floorZero:true},0,3000).length'),3);
 assert.equal(run('chartRuns(gapData,{index:3,floorZero:true},0,3000)[2][0].v'),0);
 context.groupData=[[2000,1,0,0,0,0,0,0,0,0,0,0,[[3.8,1000]]],[3000,2,0,0,0,0,0,0,0,0,0,0,[[3.8,2000]]],[4000,3,0,0,0,0,0,0,0,0,0,0,[[3.9,500]]]];
 assert.equal(run('chartRuns(groupData,{group:0},0,3000)[0].length'),2);
 assert.equal(run('chartRuns(groupData,{group:0},0,3000)[0][1].at'),3500);
 // Evaluate the production cubic traces: every segment stays within its
 // adjacent sample values, including at abrupt extrema and irregular spacing.
 for(const values of [[0,0,2,3,0],[3,2,2,1,0],[0,5,0,5,0],[0,.002,0,.001,0]]){
   let at=0,beziers=0;const nodes=values.map((y,i)=>({x:[0,1,30,30.5,100][i],y,load:0}));
   context.curveNodes=nodes;context.curveContext={moveTo(){},lineTo(){},bezierCurveTo(x1,y1,x2,y2,x,y){
     const a=nodes[at++],b=nodes[at],lo=Math.min(a.y,b.y),hi=Math.max(a.y,b.y);++beziers;
     assert.equal(x,b.x);assert.equal(y,b.y);assert.ok(x1>a.x&&x2<b.x&&x1<x2);
     for(let i=0;i<=100;i++){const u=i/100,k=1-u,v=k*k*k*a.y+3*k*k*u*y1+3*k*u*u*y2+u*u*u*y;assert.ok(v>=lo-1e-12&&v<=hi+1e-12);}
   }};
   run('smoothTrace(curveContext,curveNodes)');assert.equal(beziers,4);
 }
 context.curveNodes=[{x:0,y:2,load:1},{x:1,y:0,load:0}];let linear=0;
 context.curveContext={moveTo(){},lineTo(){linear++;},bezierCurveTo(){throw Error('Load transition was curved');}};
 run('smoothTrace(curveContext,curveNodes)');assert.equal(linear,1);
 // Every sampled load transition is marked; the latest pair use exact command times.
 context.plotPoints=[[541000,1,0,0,0,0,0,0,0,0,0,0,[]],[550000,2,0,0,0,0,0,0,0,0,1,0,[]],[560000,3,0,0,0,0,0,0,0,0,0,0,[]],[570000,4,0,0,0,0,0,0,0,0,1,0,[]],[580000,5,0,0,0,0,0,0,0,0,0,0,[]],[590000,6,0,0,0,0,0,0,0,0,1,0,[]],[600000,7,0,0,0,0,0,0,0,0,0,0,[]]];run('points=plotPoints');get('range').value='0';
 state({...base,loadStarted:590123,recoveryStarted:599123});markerLabels.length=0;markerLines.length=0;
 run('drawAll()');
 for(const canvas of ['groups','electrical','powerChart','temperatures','energy']){
   assert.equal(markerLines.filter(m=>m.canvas===canvas).length,6);
 }
 assert.equal(run('loadMarkers(snapshot,points).length'),6);
 const on=markerLabels.filter(m=>m.canvas==='groups'&&m.label==='ON').at(-1);
 assert.ok(Math.abs(on.x-(48+(590123-541000)/(600000-541000)*(300-48-46)+5))<1e-8);
 assert.equal(run('loadMarkers({loadStarted:0,recoveryStarted:0},[]).length'),0);
 assert.equal(run('loadMarkers({loadStarted:NaN,recoveryStarted:null},[]).length'),0);
 assert.equal(run('loadMarkers({loadStarted:600000,recoveryStarted:590000},[])[0].label'),'OFF');
 // Right-edge labels stay in the plotting area, and old markers are omitted.
 context.plotPoints=[[541000,1,0,0,0,0,0,0,0,0,0,0,[]],[600000,2,0,0,0,0,0,0,0,0,0,0,[]]];run('points=plotPoints');
 state({...base,loadStarted:530000,recoveryStarted:600000});markerLabels.length=0;run('drawAll()');
 assert.deepEqual(markerLabels.filter(m=>m.canvas==='groups').map(m=>m.label),['OFF']);
 assert.equal(markerLabels.find(m=>m.canvas==='groups').x,300-46-5);
 // Step-aware, time-based cell smoothing attenuates a 10mV fluctuation,
 // preserves abrupt sag/rebound and exactly-20mV changes, and never edits data.
 const groupPoint=(at,v,load=0)=>[at,1,0,0,0,0,0,0,0,0,load,0,[[v,0]]];
 context.smoothData=[groupPoint(1000,3.8),groupPoint(3000,3.81),groupPoint(5000,3.8),groupPoint(7000,3.75),groupPoint(9000,3.8),groupPoint(11000,3.78)];
 const originalSmoothData=JSON.stringify(context.smoothData);
 let smoothed=run('chartRuns(smoothData,{group:0,smooth:true},0,3000)[0]');
 assert.equal(smoothed[0].v,3.8);assert.ok(smoothed[1].v>3.8&&smoothed[1].v<3.805);
 assert.ok(smoothed[2].v>3.8&&smoothed[2].v<smoothed[1].v);
 for(const i of [3,4,5]){assert.equal(smoothed[i].v,context.smoothData[i][12][0][0]);assert.equal(smoothed[i].step,true);}
 assert.equal(JSON.stringify(context.smoothData),originalSmoothData);
 const unfiltered=run('chartRuns(smoothData,{group:0,smooth:false},0,3000)[0]');
 assert.deepEqual(Array.from(unfiltered,p=>p.v),context.smoothData.map(p=>p[12][0][0]));
 const withJitter=run('chartRuns(smoothData,{group:0,smooth:true,jitter:true},0,3000)[0]');
 for(let i=0;i<smoothed.length;i++)assert.ok(Math.abs(withJitter[i].v-smoothed[i].v-run(`cellJitter(0,${smoothed[i].at})`))<1e-12);
 // Filter resets on a missing reading, long gap, sampled state change, or
 // recorded ON/OFF between replies even if sampled load bits are identical.
 context.smoothData=[groupPoint(1000,3.8),groupPoint(3000,3.81),groupPoint(4000,null),groupPoint(5000,3.8),groupPoint(10000,3.81)];
 const broken=run('chartRuns(smoothData,{group:0,smooth:true},0,3000)');
 assert.equal(broken.length,3);assert.equal(broken[1][0].v,3.8);assert.equal(broken[2][0].v,3.81);
 context.smoothData=[groupPoint(1000,3.8),groupPoint(3000,3.81,1),groupPoint(5000,3.8)];
 smoothed=run('chartRuns(smoothData,{group:0,smooth:true},0,3000)[0]');
 assert.equal(smoothed[1].v,3.81);assert.equal(smoothed[2].v,3.8);
 context.smoothData=[groupPoint(1000,3.8),groupPoint(3000,3.81),groupPoint(5000,3.8)];
 smoothed=run('chartRuns(smoothData,{group:0,smooth:true},0,3000,[{at:2000},{at:4000}])[0]');
 assert.equal(smoothed[1].v,3.81);assert.equal(smoothed[2].v,3.8);
 context.curveNodes=[{x:0,y:3.8,load:1},{x:1,y:3.75,load:1,step:true}];linear=0;
 run('smoothTrace(curveContext,curveNodes)');assert.equal(linear,1);
 // Duplicate captures of the same reply do not advance the smoothing filter.
 assert.equal(run('chartRuns(groupData,{group:0,smooth:true},0,3000)[0].length'),2);
 // Smoothing is cell-only, even if accidentally passed for another series.
 assert.equal(run('chartRuns([[1000,1,0,1],[2000,2,0,1.01]],{index:3,smooth:true},0,3000)[0][1].v'),1.01);
 // Cell jitter is bounded, deterministic, presentation-only and optional.
 const offsets=[];
 for(let g=0;g<14;g++)for(const t of [1000,5500,12345678,4294967296+12345]){
   const value=run(`cellJitter(${g},${t})`);assert.ok(Math.abs(value)<=.0005);
   assert.equal(value,run(`cellJitter(${g},${t})`));offsets.push(value);
 }
 assert.ok(offsets.some(v=>v<0)&&offsets.some(v=>v>0));assert.ok(new Set(offsets).size>40);
 context.jitterPoint=context.groupData[0];
 const jittered=run('plotValue(jitterPoint,{group:0,jitter:true})');
 assert.ok(Math.abs(jittered-3.8)<=.0005);assert.notEqual(jittered,3.8);
 assert.equal(run('plotValue(groupData[0],{group:0,jitter:true})'),run('plotValue(groupData[1],{group:0,jitter:true})'));
 assert.equal(run('plotValue(jitterPoint,{group:0,jitter:false})'),3.8);
 assert.equal(run('plotValue(jitterPoint,{group:1,jitter:true})'),undefined);
 assert.equal(run('plotValue([1000,1,0,0,0,0,0,0,0,0,0,0,[[null,100]]],{group:0,jitter:true})'),null);
 const rawHistory=JSON.stringify(context.plotPoints);get('cellJitter').checked=true;run('points=plotPoints;drawAll()');
 get('cellJitter').checked=false;get('cellJitter').listeners.change();
 assert.equal(JSON.stringify(context.plotPoints),rawHistory);
 get('cellJitter').checked=true;get('cellJitter').listeners.change();
 get('cellSmooth').checked=false;get('cellSmooth').listeners.change();
 get('cellSmooth').checked=true;get('cellSmooth').listeners.change();
 assert.equal(JSON.stringify(context.plotPoints),rawHistory);
 state(base);assert.equal(get('cells').children[0].children[1].textContent,'3.80 V');

 run('points=[];drawAll()');
 assert.ok(html.includes('id="resistor"'));assert.ok(!/<script[^>]+src=/.test(html));
 // New named-run controls, sensor interlock, cooling, and archive rendering.
 const named={...base,loadSensorFitted:true,loadTemperature:30,discharge:{id:1,name:'Pack A',active:true,saving:false,ah:2.5,wh:125,seconds:3600,packGraceSeconds:40,coolMinSeconds:30}};
 run('storage={available:true,busy:false,freeBytes:1048576,runs:[]}');
 state({...named,state:'COOLING',load:false,canStart:false});
 assert.equal(get('runAh').textContent,'2.5000 Ah');assert.match(get('runStatus').textContent,/Cooling/);assert.equal(get('start').disabled,true);
 state({...named,state:'DISCHARGING',load:true,linkRecovering:true});assert.match(get('alert').textContent,/load is ON/);assert.doesNotMatch(get('alert').textContent,/remains OFF/);
 state({...named,state:'READY',discharge:{...named.discharge,active:false},loadSensorFitted:false});assert.equal(get('start').disabled,true);
 state(base);const before=calls.length;get('testId').value='';await run("control('start')");assert.equal(calls.length,before);assert.match(get('message').textContent,/identifier/);
 get('testId').value='Pack-A';await run("control('start')");assert.equal(calls.at(-1).options.headers['X-Test-ID'],'Pack-A');
 // Live state polling must not wait for slow archive/history side requests.
 let stateCalls=0;context.fetch=async url=>{calls.push({url,options:{}});if(url==='/api/state'){stateCalls++;return {ok:true,text:async()=>JSON.stringify(base)};}return new Promise(()=>{});};
 run('savedRunsAt=0;historyAt=0');await run('poll()');assert.equal(stateCalls,1);assert.equal(get('connection').className,'badge');
 console.log('PASS: dashboard metadata, live/null/stale states, command headers/acknowledgement, STOP, reset confirmation, fault current, session rollover, offline controls, chart calculations, repeat-start recovery, group rebound, display-only zero floor, bounded smoothing/gaps/transitions, raw signed data retention, bounded/deterministic optional ±0.5mV cell jitter, all retained ON/OFF transitions on every chart, optional cell smoothing preserving steps and resetting at load transitions/gaps, gap causes, full four-hour chart history, separate overhead estimates and automatic link recovery preserving charts. Mock DOM/API; no browser rendering claimed.');
})().catch(e=>{console.error(e);process.exitCode=1;});
