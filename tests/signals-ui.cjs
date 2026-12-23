// Run from the repository root with Playwright and Edge installed.
const fs=require('fs'),assert=require('node:assert/strict');
const {chromium}=require('playwright');
(async()=>{
 const browser=await chromium.launch({...(process.env.BROWSER_PATH?{executablePath:process.env.BROWSER_PATH}:{channel:process.env.BROWSER_CHANNEL||'msedge'}),headless:true});
 try {
 const page=await browser.newPage({viewport:{width:390,height:860}});
 page.setDefaultTimeout(4000);
 const errors=[];page.on('pageerror',e=>errors.push(e.message));
 let case20=fs.readFileSync('DISTILLER_Pro/web_source.html','utf8').match(/const caseDefault='([a-f0-9]+)'/)[1];
 const zoneTests=[];
 let case19=15,caseTests=0,rotation=1, binds=0, batteryOn=true;
 let options=256;
 let config=109+176*2**10+313*2**20+506*2**30+803*2**40;
 const actions=[];
 await page.route('**/*',async r=>{
  const req=r.request(),url=new URL(req.url());
  if(url.pathname==='/panel')return r.fulfill({contentType:'text/html',body:fs.readFileSync('DISTILLER_Pro/web_source.html')});
  if(url.pathname==='/api/personalization')return r.fulfill({json:{title:'DISTILLER PRO',subtitle:'',build:'CYD20',version:'1.1.36',theme:0}});
  if(url.pathname==='/api/display')return r.fulfill({json:{revision:1}});
  if(url.pathname==='/api/display/hardware'){
    if(req.method()==='POST'){
     const p=new URLSearchParams(req.postData());
     for(const key of ['model','tab','invert'])assert.equal(p.get(key),'0');
     rotation=Number(p.get('rotation'));
    }
    return r.fulfill({json:{ok:true,rotation}});
  }
  if(url.pathname==='/api/backup/checkpoint'){
   return r.fulfill({json:{ok:true,device:'ff',appearance:'',extra:'00',cyd18:'ab'.repeat(80),case20:'cd'.repeat(176)}});
  }
  if(url.pathname==='/api/backup/restore'){
   const fields=new URLSearchParams(req.postData());
   assert.equal(fields.get('confirm'),'CHECK_PRIVATE');
   if(fields.has('cyd18')){
     assert.equal(fields.get('cyd18'),'ab'.repeat(80));
     assert.equal(fields.get('case20'),'cd'.repeat(176));
   }
   return r.fulfill({json:{ok:true,all:true,telegram:true,mqtt:true,touchMask:fields.has('cyd18')?2:0}});
  }
  if(url.pathname==='/api/battery'){
   if(req.method()==='POST'){
    const args=new URLSearchParams(req.postData());
    assert.equal(args.get('action'),'save');
    batteryOn=args.get('batteryEnabled')==='1';
   }
   return r.fulfill({json:{ok:true,enabled:batteryOn,sensorOk:batteryOn,voltage:batteryOn?4:null,revision:1,calibration:1,lowVoltage:3.3,chargingDetection:true}});
  }
  if(url.pathname==='/api/sensors/assign'){
   binds++;
   const args=new URLSearchParams(req.postData());
   assert.equal(args.get('action'),'bind');
   assert.equal(args.get('rom'),'1234');
   if(binds===1)return r.fulfill({status:409,json:{code:'conversion_busy'}});
   return r.fulfill({status:409,json:{error:'Датчик отключён'}});
  }
  if(url.pathname==='/api/case'){
   assert.equal(req.method(),'POST');
   assert.equal(req.headers()['x-requested-with'],'MoonshineMonitor');
   const params=new URLSearchParams(req.postData());
   assert.equal(Number(params.get('base')),case19);
   assert.equal(params.get('original'),case20);
   assert.match(params.get('profile'),/^[a-f0-9]{340}$/);
   assert.match(params.get('zone'),/^[0-2]$/);
   if(params.get('action')==='preview')zoneTests.push([params.get('event'),params.get('zone')]);
   if(params.get('action')==='test')caseTests++;
   if(params.get('action')==='save')case20=params.get('profile');
   if(params.get('action')==='save')case19=Number(params.get('value'));
   return r.fulfill({json:{case19,case20}});
  }
  if(url.pathname==='/api/signals'){
    if(req.method()==='POST'){
      assert.equal(req.headers()['x-requested-with'],'MoonshineMonitor');
      const params=new URLSearchParams(req.postData());
      actions.push(params.get('action'));
      if(params.get('action')==='silence')assert.equal(params.get('event'),'3');
      if(params.get('action')==='save'){
       if(Number(params.get('base'))!==config)return r.fulfill({status:409,body:'Обновить'});
       assert.equal(Number(params.get('before')),options);
       options=Number(params.get('options'));
       config=Number(params.get('value'));
      }
    }
    return r.fulfill({json:{audio:true,audioStatus:1,config,options,case19,case20}});
  }
  return r.fulfill({json:{}});
 });
 await page.goto('http://cyd.test/panel');
 await page.evaluate(()=>document.getElementById('soundSettingsLink').click());
 await page.waitForSelector('#cydControls:enabled');

 assert.equal(await page.textContent('#cydAudioStatus'),'ЦАП готов');
 assert(await page.isVisible('#deviceTune0'));
 assert.equal(await page.locator('.soundSlot:visible').count(),1);
 assert.equal(await page.locator('#deviceTune0 option').count(),16);
 assert.equal(await page.textContent('#deviceLevel0Value'),'22%');
 for(let i=0;i<4;i++){
   await page.locator('.eventTiles button').nth(i).click();
   assert(await page.isVisible('#deviceTune'+i));
   assert.equal(await page.inputValue('#deviceTune'+i),require('../tools/sounds.cjs').names[i]);
 }
 assert.equal(await page.locator('#tftModel113').count(),0);
 assert.equal(await page.locator('#tftRotation113 option').count(),2);
 assert.equal(await page.inputValue('#repeatBoard3'),'Трижды · каждые 5 с');
 await page.selectOption('#repeatBoard3',{index:0});
 await page.selectOption('#deviceTune3',{index:15});
 for(const percent of [0,1,7,48,99,100]){
   await page.fill('#deviceLevel3',String(percent));
   assert.equal(await page.textContent('#deviceLevel3Value'),percent+'%');
   assert.equal(await page.isDisabled('.devicePlay[data-event="3"]'),percent===0);
 }
 await page.press('#deviceLevel3','ArrowLeft');
 assert.equal(await page.textContent('#deviceLevel3Value'),'99%');
 if(process.env.CYD_SHOTS)await page.locator('#speakerPane').screenshot({path:'../audio16.png'});
 await page.click('.signalTabs button:nth-child(3)'); await page.locator('.sound-panel summary').first().click();
 await page.fill('#localLevelalarm','41');
 await page.fill('#soundLevel','78');
 assert.equal(await page.textContent('#localLevelalarmValue'),'41%');
 assert.equal(await page.textContent('#soundLevelValue'),'78%');

 const peaks=await page.evaluate(()=>{
  const values=[];
  for(const name of Object.keys(tonePatterns)){
    tonePrefs.alarm=name;
    const pcm=synthTone284('alarm');
    values.push(pcm.reduce((peak,v)=>Math.max(peak,Math.abs(v)),0));
  }
  return values;
 });
 console.log('Browser peaks',peaks.length,Math.min(...peaks),Math.max(...peaks));
 assert(peaks.length===12&&peaks.every(v=>v>0&&v<.25));
 await page.click('.signalTabs button:first-child');
 await page.click('[data-event="3"]');
 await page.click('#speakerPane summary');
 await page.click('#cydSilence');
 await page.waitForSelector('#cydControls:enabled');
 assert.equal(await page.textContent('#cydResult'),'Проверка тишины…');
 await page.selectOption('#cydIdle',{index:1});
 await page.click('#cydSilence');
 assert.equal(await page.textContent('#cydResult'),'Сначала сохраните режим выхода');
 await page.click('.signalTabs button:nth-child(2)');
 assert(!await page.isVisible('#speakerPane'));
 assert(!await page.isVisible('.sound-panel'));
 await page.click('[data-led="2"]');
 assert(await page.isChecked('[data-bit="128"]'));
 await page.click('[data-led="1"]');
 assert(await page.isVisible('#caseBox'));
 assert(await page.isHidden('#caseOptions'));
 await page.selectOption('#caseMode',{index:2});
 assert(await page.isVisible('#caseView'));
 await page.fill('#casePower','21');
 assert.equal(await page.textContent('#casePct'),'21%');
 assert(await page.locator('#caseBox').evaluate(el=>el.scrollWidth<=el.clientWidth+1));
 if(process.env.CASE_SHOT){
   await page.locator('#caseBox').evaluate(el=>el.scrollIntoView({block:'center',behavior:'instant'}));
   await page.locator('#caseBox').screenshot({path:process.env.CASE_SHOT});
 }
 await page.selectOption('#caseEvent','18');
 assert(await page.isHidden('#caseTiming'));
 assert.equal(await page.inputValue('#caseColor'),'#ff0000');
 for(let i=0;i<3;i++){
   await page.selectOption('#caseZone',{index:i});
   await page.click('#casePreview');
   await page.waitForSelector('#casePreview:enabled');
 }
 assert.deepEqual(zoneTests,[['18','0'],['18','1'],['18','2']]);
 await page.click('#caseStop');
 await page.waitForSelector('#casePreview:enabled');
 await page.selectOption('#caseEvent','1');
 await page.selectOption('#caseHold','10');
 await page.selectOption('#casePause','6');
 await page.click('#caseHours summary');
 await page.check('#caseNight');
 await page.fill('#caseFrom','23:05');
 await page.fill('#caseTo','23:05');
 assert(await page.isDisabled('#caseApply'));
 await page.fill('#caseTo','06:45');
 await page.click('#caseHardware summary');
 await page.check('#caseReverse');
 await page.click('#caseTest');
 await page.waitForFunction(()=>document.querySelector('#caseResult').textContent.includes('Старт'));
 assert.equal(case19,15);assert.equal(caseTests,1);
 await page.click('#caseApply');
 await page.waitForFunction(()=>document.querySelector('#caseResult').textContent.includes('сохранена'));
 assert.equal(case19,533);
 const b20=Buffer.from(case20,'hex');
 assert.deepEqual([...b20.slice(0,8)],[20,2,21,11,23,5,6,45]);
 assert.deepEqual([...b20.slice(24,26)],[10,6]);
 await page.selectOption('#caseMode',{index:0});
 await page.click('#caseApply');
 await page.waitForFunction(()=>document.querySelector('#caseResult').textContent.includes('сохранена'));
 assert.equal(case19,21);
 if(process.env.CYD_SHOTS)await page.locator('#ledPane').screenshot({path:'../led16.png'});
 await page.click('#caseLegacy details:last-of-type summary');
 await page.selectOption('#cydColor',{index:1});  await page.click('#cydShow');
 await page.click('#cydSave');
 await page.waitForSelector('#cydControls:enabled');
 assert.equal(config,109+256+176*2**10+313*2**20+506*2**30+799*2**40+2**50);
 assert.equal(await page.inputValue('#cydIdle'),'Ноль в паузах');
 assert.equal(options&15,8);
 assert.equal((options>>7)&7,0);
 assert.equal((options>>10)&3,1);
 assert.equal(await page.inputValue('#deviceTune3'),'Лунный свет');
 assert.deepEqual(actions,['sound','silence','light','save']);
 await page.click('.signalTabs button:first-child');
 await page.selectOption('#cydIdle',{index:2});
 assert.match(await page.textContent('#idleHint'),/1,5/);
 await page.click('#cydSave');
 await page.waitForSelector('#cydControls:enabled');
 assert.equal(config,109+256+176*2**10+313*2**20+506*2**30+799*2**40+2**51);
 await page.reload();
 await page.evaluate(()=>document.getElementById('soundSettingsLink').click());
 await page.waitForSelector('#cydControls:enabled');
 await page.locator('.eventTiles button').nth(3).click();
 await page.click('#speakerPane summary');
 assert.equal(await page.inputValue('#deviceTune3'),'Лунный свет');
 await page.click('#cydReload');
 await page.waitForSelector('#cydControls:enabled');
 assert.equal(await page.inputValue('#cydIdle'),'Отключать ЦАП');
 await page.click('#cydSilence');
 await page.waitForSelector('#cydControls:enabled');
 config=1;
 await page.click('#cydSave');
 await page.waitForSelector('#cydControls:enabled');
 assert.equal(await page.textContent('#cydResult'),'Обновить');
 await page.click('#cydReload');
 await page.waitForSelector('#cydControls:enabled');
 assert.equal(await page.locator('#boardSignals input[data-bit]:checked').count(),1);
 assert.equal(await page.evaluate(()=>localStorage.getItem('cydVolume.alarm')),'41');
 await page.evaluate(()=>showSetting(12));
 assert(await page.isVisible('#tftHardware113'));
 for(const width of [320,360,412,1280]){
  await page.setViewportSize({width,height:820});
  assert(await page.evaluate(()=>document.documentElement.scrollWidth<=innerWidth),'overflow '+width);
 }
 await page.setViewportSize({width:360,height:800});
 await page.evaluate(()=>{
  const el=id=>document.getElementById(id);
  el('dp_theme').value=1;
  el('dp_brightness').value=0;
  el('dp_nightEnabled').value=0;
  const sensor={monitored:true,channel:1,temperature:42,name:'Канал 1',state:'НОРМА',found:true,readOk:true};
  for(let layout=0;layout<3;layout++){
   el('dp_layout').value=layout;
   for(const sensors of [[],[sensor],[{...sensor,stale:true}],[{...sensor,state:'АВАРИЯ'}]]){
    window.tftStatus={sensors,battery:{voltage:4}};
    renderTftPreview();
    const svg=el('tftPreview').innerHTML;
    if(svg.includes('undefined')||svg.includes('NaN')||!svg.includes(sensors.length?'42.0':'НЕТ АКТИВНЫХ КАНАЛОВ'))throw Error('preview '+layout);
    if(!sensors.length&&!svg.includes('rgb(32,36,49)'))throw Error('black theme');
    const icon=!sensors.length||sensors[0].stale?'M300 29h6':sensors[0].state==='АВАРИЯ'?'M303 26v4':'M300 29l2';
    if(!svg.includes(icon))throw Error(icon);
   }
  }
 });
 const preview=page.locator('#tftPreview');
 const compact=await preview.boundingBox();
 await preview.click();
 assert((await preview.boundingBox()).width>compact.width*1.8);
 assert(await page.evaluate(()=>document.documentElement.scrollWidth<=innerWidth));
 await preview.click();
 assert.equal(await page.locator('#tftPreviewZoom').getAttribute('aria-expanded'),'false');
 assert.equal(await page.locator('#guideGrid .guide-card').count(),21);
 await page.click('#tftHardware113 summary');
 await page.waitForSelector('#tftHardwareSave113:enabled');
 await page.selectOption('#tftRotation113','3');
 await page.click('#tftHardwareSave113');
 await page.waitForSelector('#tftHardwareSave113:enabled');
 assert.equal(rotation,3);
 await page.evaluate(()=>{const q=document.getElementById('guideSearch29');q.value='Диагностика, обслуживание';q.oninput()});
 assert.equal(await page.locator('#guideGrid .guide-card:not([hidden]) .guide-chapter[open] .guide-num').first().textContent(),'21');
 await page.evaluate(()=>changeSensor('bind','1','1234'));
 assert.equal(binds,2);
 assert.equal(await page.textContent('#assignNotice'),'Датчик отключён');
 await page.evaluate(()=>loadBatterySettings(true));
 assert.equal(await page.inputValue('#batteryEnabled'),'1');
 await page.evaluate(()=>{
   const el=document.getElementById('batteryEnabled');
   el.value='0';el.dispatchEvent(new Event('change',{bubbles:true}));
 });
 assert(await page.isDisabled('#batteryCalibration'));
 await page.evaluate(()=>writeBatterySettings('save'));
 assert.equal(batteryOn,false);
 assert.equal(await page.textContent('#batSettingState'),'Контроль АКБ выключен');
 assert(await page.isDisabled('#batteryAuto'));
 const alarmLevels=await page.evaluate(()=>['СТАРЫЕ ДАННЫЕ','ВНИМАНИЕ','АВАРИЯ','ОШИБКА ЧТЕНИЯ'].map(state=>
    sensorAlertState({monitored:true,found:true,readOk:false,stale:true,state})));
 assert.deepEqual(alarmLevels,[0,1,2,3]);
 await page.evaluate(()=>document.getElementById('cydCheckpoint').click());
 await page.waitForFunction(()=>!document.getElementById('backupRestorePanel').hidden);
 assert.match(await page.textContent('#backupPreview'),/калибровка касаний/);
 assert.match(await page.textContent('#backupPreview'),/Профиль WS2812B/);
 await assert.rejects(page.evaluate(()=>stageBackup281({schema:'full255',project:'DISTILLER PRO',device:'ff',cyd18:'ab'.repeat(80),case20:'cd'},'broken')),/Неверные данные подсветки/);
 await page.evaluate(()=>stageBackup281({schema:'full255',project:'DISTILLER PRO',device:'ff'},'old'));
 assert.match(await page.textContent('#backupPreview'),/останутся прежними/);
 assert.deepEqual(errors,[]);
 console.log('Signals, reload, orientation and guide OK');
 } finally {await browser.close()}
})().catch(err=>{console.error(err);process.exitCode=1});
