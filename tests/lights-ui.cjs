const assert=require('node:assert/strict');
const fs=require('node:fs');
const {chromium}=require('playwright');
(async()=>{
 const browser=await chromium.launch(process.env.BROWSER_PATH?{executablePath:process.env.BROWSER_PATH}:{channel:'msedge'});
 try{
  const page=await browser.newPage();
  const errors=[];
  page.on('pageerror',e=>errors.push(e.message));
  page.on('request',req=>errors.push(req.url()));
  const html=fs.readFileSync('docs/lights.html','utf8');
  const js=fs.readFileSync('DISTILLER_Pro/web_source.html','utf8').split('// CASE20_BEGIN')[1].split('// CASE20_END')[0];
  assert(html.includes(js));
  await page.setContent(html);
  assert(await page.isHidden('#caseApply'));
  assert(await page.isHidden('#casePreview'));
  assert.equal(await page.locator('#caseEvent option').count(),20);
  assert.equal(await page.locator('#caseFx option').count(),8);
  if(process.env.CASE_SHOT)await page.screenshot({path:process.env.CASE_SHOT.replace('led-shot','demo20'),fullPage:true});
  await page.click('#caseHours summary');
  await page.check('#caseNight');
  await page.click('#caseHardware summary');
  for(const width of [320,360,412,780,1280]){
   await page.setViewportSize({width,height:800});
   for(let id=0;id<20;id++){
    await page.selectOption('#caseEvent',String(id));
    assert(await page.evaluate(()=>document.documentElement.scrollWidth<=innerWidth+1),width+' #'+id);
    assert.equal(await page.isHidden('#caseTiming'),id>=15&&id<=18);
    assert.equal(await page.isVisible('#caseZoneLabel'),[13,15,16,18].includes(id));
   }
  }
  await page.selectOption('#caseEvent','1');
  await page.click('[data-color="ffffff"]');
  assert.equal(await page.inputValue('#caseColor'),'#ffffff');
  await page.click('#caseReset');
  assert.equal(await page.inputValue('#caseColor'),'#00ff64');
  await page.click('#caseTest');
  await page.click('#caseStop');
  assert(await page.isHidden('#caseStop'));
  assert.deepEqual(errors,[]);
  console.log('Offline demo matches firmware, 20 events at five screen sizes OK');
 }finally{await browser.close()}
})().catch(err=>{console.error(err);process.exitCode=1});
