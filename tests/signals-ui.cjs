// Run from the repository root with Playwright and Edge installed.
const fs=require('fs'),assert=require('node:assert/strict');
const {chromium}=require('playwright');
(async()=>{
 const browser=await chromium.launch({channel:process.env.BROWSER_CHANNEL||'msedge',headless:true});
 try {
 const page=await browser.newPage({viewport:{width:390,height:860}});
 page.setDefaultTimeout(4000);
 const errors=[];page.on('pageerror',e=>errors.push(e.message));
 let rotation=1;
 let options=256;
 let config=109+176*2**10+313*2**20+506*2**30+803*2**40;
 const actions=[];
 await page.route('**/*',async r=>{
  const req=r.request(),url=new URL(req.url());
  if(url.pathname==='/panel')return r.fulfill({contentType:'text/html',body:fs.readFileSync('DISTILLER_Pro/web_source.html')});
  if(url.pathname==='/api/display/hardware'){
    if(req.method()==='POST'){
     const p=new URLSearchParams(req.postData());
     for(const key of ['model','tab','invert'])assert.equal(p.get(key),'0');
     rotation=Number(p.get('rotation'));
    }
    return r.fulfill({json:{ok:true,rotation}});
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
    return r.fulfill({json:{audio:true,config,options}});
  }
  return r.fulfill({json:{}});
 });
 await page.goto('http://cyd.test/panel');
 await page.evaluate(()=>document.getElementById('soundSettingsLink').click());
 await page.waitForSelector('#cydControls:enabled');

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
 if(process.env.CYD_SHOTS)await page.locator('#ledPane').screenshot({path:'../led16.png'});
 await page.click('#ledPane details:last-of-type summary');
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
 assert.equal(await page.locator('#boardSignals input:checked').count(),1);
 assert.equal(await page.evaluate(()=>localStorage.getItem('cydVolume.alarm')),'41');
 await page.evaluate(()=>showSetting(12));
 assert(await page.isVisible('#tftHardware113'));
 assert.equal(await page.locator('#guideGrid .guide-card').count(),21);
 await page.click('#tftHardware113 summary');
 await page.waitForSelector('#tftHardwareSave113:enabled');
 await page.selectOption('#tftRotation113','3');
 await page.click('#tftHardwareSave113');
 await page.waitForSelector('#tftHardwareSave113:enabled');
 assert.equal(rotation,3);
 await page.evaluate(()=>{const q=document.getElementById('guideSearch29');q.value='Диагностика, обслуживание';q.oninput()});
 assert.equal(await page.locator('#guideGrid .guide-card:not([hidden]) .guide-chapter[open] .guide-num').first().textContent(),'21');
 assert.deepEqual(errors,[]);
 console.log('Signals, reload, orientation and guide OK');
 } finally {await browser.close()}
})().catch(err=>{console.error(err);process.exitCode=1});
