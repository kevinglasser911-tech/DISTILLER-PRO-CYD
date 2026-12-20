const fs = require('node:fs');
const assert = require('node:assert/strict');
const header = fs.readFileSync('DISTILLER_Pro/TouchCalibration.h','utf8').replaceAll('\r','');
// Run the firmware's fit and tick bodies against simulated time, touch and NVS.
function body(name){
  return header.split(name+'(){')[1].split('\n  }')[0];
}
function simulator(){
  const m={},tx=[24,296,296,24,160],ty=[24,24,216,216,120];
  const det=()=>m.ux*m.vy-m.uy*m.vx;
  const valid=new Function('m','det','fabsf',header.split('bool valid()const{')[1].split('}')[0]);
  const fit=new Function('m','tx','ty','rx','ry','valid','abs','det','lroundf',
    body('fit').replaceAll(/(\d)f\b/g,'$1').replace('int k','let k')
      .replace('int x,y;project(rx[k],ry[k],x,y);',
        'let px,py;{let x=rx[k],y=ry[k];'+header.split('int& py){')[1].split('}')[0].replace('float a','let a')+'}let x=px,y=py;'));
  const tick=new Function('state','with(state){'+body('tick')
    .replace('uint32_t now','let now').replace('TS_Point p','let p')
    .replace('Preferences pref;','').replace('bool saved','let saved')
    .replaceAll('sizeof m','24').replace('&m','m').replace('30000UL','30000')+'}');
  let time=0,point=null;
  const s={m,previous:{cx:1800},calibrated:false,active:true,waitUp:true,done:false,
    lastSample:0,lastDown:0,n:0,i:0,sx:0,sy:0,rx:[],ry:[],writes:0,fail:false,
    millis:()=>time,abs:Math.abs,panel:{touched:()=>!!point,getPoint:()=>point},
    show(){s.n=s.sx=s.sy=0;s.waitUp=true},finish(){s.active=false},
    fit:()=>fit(s.m,tx,ty,s.rx,s.ry,()=>valid(s.m,det,Math.abs),Math.abs,det,Math.round),
    key:()=> 'land1', pref:{begin:()=>true,end(){},putBytes(){s.writes++;return s.fail?0:24}},
    tft:{fillScreen(){}},uiLabel(){},
    step(ms,p=null){point=p;time+=ms;tick(s)},
    enter(miss=false){
      for(let k=0;k<5;k++){
        s.step(80);
        const p={x:3900-15*ty[k],y:400+10*tx[k]+(miss&&k===4?300:0)};
        for(let j=0;j<12;j++)s.step(10,p);
      }
    }};
  return s;
}
let s=simulator();
s.step(31000);assert(s.active);
s.enter(true);assert.equal(s.writes,0);assert.equal(s.i,0);
s.enter();assert(s.done);assert.equal(s.writes,1);
s.step(100);assert(s.active);s.step(500);assert(!s.active);
for(const fail of [false,true]){
  s=simulator();s.calibrated=true;s.fail=fail;s.enter(!fail);
  assert(!s.done);assert.equal(s.writes,Number(fail));
  s.step(29999);assert(s.active);s.step(10);assert(!s.active);
  assert.equal(s.m.cx,1800);
}
console.log('Calibration: release, centre miss, retry, save, write failure, timeout and rollback OK');
