// Browser smoke test of the embedded page. Local responses only, no device.
const fs=require('node:fs'),assert=require('node:assert/strict');
const {chromium}=require('playwright');
(async()=>{
 const browser=await chromium.launch({...(process.env.BROWSER_PATH?{executablePath:process.env.BROWSER_PATH}:{channel:'msedge'}),headless:true});
 try {
  const page=await browser.newPage({viewport:{width:360,height:800}});
  const errors=[];
  page.on('pageerror',e=>errors.push(e.message));
  page.on('console',m=>{if(m.text().includes('Render error'))errors.push(m.text());});
  page.setDefaultTimeout(5000);
  const names=['Куб','Колонна','Охлаждение'];
  const d={
   uptime:75,bootState:4,startupCheck:16,smartReady:true,smartState:[2,2,2],
   smartFlags:[0,2,4],smartRate:[1.5,null,0],smartEtaMin:[4,null,null],
   smartJumps:[0,1,0],displaySensorCount:3,displayPrimaryChannel:1,
   timer:'00:01:15',mode:'НАГРЕВ',sessionMax:[72,61,23],wifiApEnabled:true,
   battery:{ok:true,enabled:false,sensorOk:false},
   sensors:names.map((name,i)=>({channel:i+1,name,temperature:[72,61,23][i],
      state:'НОРМА',monitored:true,readOk:true,found:true,installed:true,warning:78,alarm:90}))
  };
  await page.route('**/*',r=>{
   const url=new URL(r.request().url());
   if(url.pathname==='/panel')return r.fulfill({contentType:'text/html',body:fs.readFileSync('DISTILLER_Pro/web_source.html')});
   if(url.pathname==='/api/status')return r.fulfill({json:d});
   if(url.pathname==='/api/personalization')return r.fulfill({json:{title:'DISTILLER PRO',subtitle:'',build:'CYD20',version:'1.1.36',theme:0}});
   if(url.pathname==='/api/history')return r.fulfill({json:{points:[{s:0,t1:0},{s:30,t1:75}]}});
   return r.fulfill({json:{}});
  });
  await page.goto('http://cyd.test/panel');
  await page.waitForFunction(()=>document.getElementById('forecast1').textContent.includes('4 мин'));
  await page.locator('#smartPanel').evaluate(el=>el.open=true);
  assert.match(await page.textContent('#smartStartup'),/история восстановлена/);
  assert.match(await page.textContent('#forecast1'),/До предупреждения .*78.0.*4 мин/);
  assert.match(await page.textContent('#smartRows'),/Сверьте с термометром/);
  assert.match(await page.textContent('#cards'),/Резкий скачок/);
  assert.match(await page.textContent('#cards'),/Показания не меняются/);
  for(const width of [320,390,1280]){
    await page.setViewportSize({width,height:820});
    assert(await page.evaluate(()=>document.documentElement.scrollWidth<=innerWidth),'layout overflow '+width);
  }
  await page.evaluate(()=>loadAnalytics());
  assert.match(await page.textContent('#forecast1'),/4 мин/); // history must not replace the live ETA
  await page.evaluate(data=>{
    const el=id=>document.getElementById(id);
    const boundary={monitored:true,found:true,readOk:true,warning:78.1,alarm:80.1};
    for(const [state,temperature,want] of [['НОРМА',78.1,0],['ВНИМАНИЕ',80.1,1],
       ['АВАРИЯ',80.1,2],[undefined,80.1,2],['НОРМА',null,3]]){
      if(sensorAlertState({...boundary,state,temperature})!==want)throw Error('Alarm rounding '+state);
    }
    el('displaySensors').value='3';
    const check=(id,text)=>{if(!el(id).textContent.includes(text))throw Error(id+' '+el(id).textContent);};
    const draw=()=>{render(data);renderSmart256(data);renderTftPreview();};
    draw();
    check('tftPreview','ПРЕД ~4 мин');
    check('tftPreview','СКАЧОК');
    check('tftPreview','БЕЗ ИЗМ.');
    data.sensors[0].state='ВНИМАНИЕ';data.sensors[0].temperature=79;data.smartEtaMin[0]=8;
    draw();check('forecast1','До аварии');check('tftPreview','ВНИМАНИЕ');
    data.sensors[0].state='АВАРИЯ';data.sensors[0].temperature=92;data.smartFlags[0]=2;
    draw();check('forecast1','Аварийный порог');check('tftPreview','АВАРИЯ');
    check('alarmBanner','АВАРИЯ');
    if(sensorAlertState(data.sensors[0])!==2)throw Error('Alarm priority');
    Object.assign(data.sensors[0],{stale:true,readOk:false,temperature:null,lastTemperature:92});
    data.smartState[0]=1;draw();check('forecast1','Нет свежих данных');
    if(sensorAlertState(data.sensors[0])!==2)throw Error('Stale alarm priority');
    data.startupCheck=1024;draw();check('smartStartup','нет данных канала 3');
    if(safeDiag118(data).startupCheck!==1024)throw Error('Missing startup snapshot');
    setTelemetryStale(true);check('forecast1','—');
    if(el('smartStartup').textContent || el('smartRows').textContent.includes('мин'))throw Error('Old data');
  },d);
  assert.deepEqual(errors,[]);
  console.log('Live ETA, advisory states, preview, offline reset and alarm priority OK');
 } finally {await browser.close();}
})().catch(err=>{console.error(err);process.exitCode=1;});
