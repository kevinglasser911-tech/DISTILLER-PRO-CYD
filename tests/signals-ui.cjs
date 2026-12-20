// Run from the repository root with Playwright and Edge installed.
const fs=require('fs'),assert=require('node:assert/strict');
const {chromium}=require('playwright');
(async()=>{
 const browser=await chromium.launch({channel:process.env.BROWSER_CHANNEL||'msedge',headless:true});
 try {
 const page=await browser.newPage({viewport:{width:390,height:860}});
 page.setDefaultTimeout(4000);
 page.on('pageerror',e=>console.log(e.message.slice(0,100)));
 let config=109+176*2**10+313*2**20+506*2**30+803*2**40;
 const actions=[];
 await page.route('**/*',async r=>{
  const req=r.request(),url=new URL(req.url());
  if(url.pathname==='/panel')return r.fulfill({contentType:'text/html',body:fs.readFileSync('DISTILLER_Pro/web_source.html')});
  if(url.pathname==='/api/signals'){
    if(req.method()==='POST'){
      assert.equal(req.headers()['x-requested-with'],'MoonshineMonitor');
      const params=new URLSearchParams(req.postData());
      actions.push(params.get('action'));
      if(params.get('action')==='silence')assert.equal(params.get('event'),'3');
      if(params.get('action')==='save'){
       if(Number(params.get('base'))!==config)return r.fulfill({status:409,body:'Обновить'});
       config=Number(params.get('value'));
      }
    }
    return r.fulfill({json:{audio:true,config}});
  }
  return r.fulfill({json:{}});
 });
 await page.goto('http://cyd.test/panel');
 await page.evaluate(()=>document.getElementById('soundSettingsLink').click());
 await page.waitForSelector('#cydControls:enabled');

 assert(await page.isVisible('#deviceTune0'));
 assert.equal(await page.locator('.soundSlot:visible').count(),1);
 assert.equal(await page.locator('#deviceTune0 option').count(),8);
 assert.equal(await page.textContent('#deviceLevel0Value'),'22%');
 for(let i=0;i<4;i++){
   await page.locator('.eventTiles button').nth(i).click();
   assert(await page.isVisible('#deviceTune'+i));
   assert.equal(await page.inputValue('#deviceTune'+i),require('../tools/sounds.cjs').names[i]);
 }
 await page.selectOption('#deviceTune3',{index:7});
 for(const percent of [0,1,7,48,99,100]){
   await page.fill('#deviceLevel3',String(percent));
   assert.equal(await page.textContent('#deviceLevel3Value'),percent+'%');
   assert.equal(await page.isDisabled('.devicePlay[data-event="3"]'),percent===0);
 }
 await page.press('#deviceLevel3','ArrowLeft');
 assert.equal(await page.textContent('#deviceLevel3Value'),'99%');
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
 await page.selectOption('#cydColor',{index:1});  await page.click('#cydShow');
 await page.click('#cydSave');
 await page.waitForSelector('#cydControls:enabled');
 assert.equal(config,109+256+176*2**10+313*2**20+506*2**30+799*2**40+2**50);
 assert.equal(await page.inputValue('#cydIdle'),'Ноль в паузах');
 assert.deepEqual(actions,['sound','silence','light','save']);
 await page.click('.signalTabs button:first-child');
 await page.selectOption('#cydIdle',{index:2});
 assert.match(await page.textContent('#idleHint'),/1,5/);
 await page.click('#cydSave');
 await page.waitForSelector('#cydControls:enabled');
 assert.equal(config,109+256+176*2**10+313*2**20+506*2**30+799*2**40+2**51);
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
 console.log('Signals UI OK');
 } finally {await browser.close()}
})().catch(err=>{console.error(err);process.exitCode=1});
