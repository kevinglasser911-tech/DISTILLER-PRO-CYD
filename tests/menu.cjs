const fs=require('fs'),assert=require('node:assert/strict');
const path='DISTILLER_Pro/';
const code=fs.readFileSync(path+'DISTILLER_Pro.ino','utf8');
const body=code.split('static int tileAt(int x,int y){')[1].split('}')[0].replace('int row=(y-40)/49','let row=Math.floor((y-40)/49)');
const order=JSON.parse('['+code.split('tileOrder[8]={')[1].split('}')[0]+']');
const hit=new Function('x','y','tileOrder',body);
const expected=[1,2,7,4,3,5,6,0];
let count=0;
for(let y=0;y<240;y++)for(let x=0;x<320;x++){
 let want=-1;
 for(let k=0;k<8;k++){
  const dx=x-(6+155*(k%2)),dy=y-(40+49*Math.floor(k/2));
  if(dx>=0&&dx<153&&dy>=0&&dy<46)want=expected[k];
 }
 assert.equal(hit(x,y,order),want);count++;
}
console.log(count,'grid positions OK');
const sig=fs.readFileSync(path+'CydSignals.h','utf8');
let pattern=sig.slice(sig.indexOf('    if(age>=1500'),sig.indexOf('    rgb(light);')).replace(/bool valid=false;[^]*?valid=true;/,'').replace('uint8_t light','let light').replace('bool play','let play').replace('1U<<(age/500)','1<<Math.floor(age/500)');
const pulses=sig.split('static bool pulse(uint8_t pattern,uint32_t age){')[1].split('}')[0];
const colors=sig.split('static uint8_t flashColor(uint8_t color){')[1].split('}')[0];
let simulate=new Function('flags','level','age','effect','t','valid','rhythm=0','palette=0','preview=0',
  'function pulse(pattern,age){'+pulses+'} function flashColor(color){'+colors+'}'+'const NONE=0,PRESS=1,ACCEPT=2,TEST_SOUND=3,TEST_RGB=4,STATUS=1,ALARM=2,CLICK=4,SAVED=8,WARN=16,FLASH=32,SUCCESS=64,EVENTS=128;'+pattern+';return [light,!!play]');
for(let flags=0;flags<256;flags++)for(let e=0;e<5;e++)for(let t of [0,219,220,249,250,499,500,2999,3000]){
 assert.deepEqual(simulate(flags,2,0,e,t,true),[(flags&1)&&t%500<250?1:0,!!(flags&2)&&t%3000<220]);
}
for(let t of [0,27,28,47,48,105,106,165,166,200]){
 assert.equal(simulate(255,0,t,1,t,true)[1],t<28);
 assert.equal(simulate(255,0,t,2,t,true)[1],t<48||t>=106&&t<166);
}
for(let i=0;i<3;i++){
  assert.equal(simulate(255,0,20,1,0,true,0,i)[0],[6,5,7][i]);
  assert.equal(simulate(0,0,20,4,0,true,0,0,i)[0],[6,5,7][i]);
  assert.equal(simulate(255,1,20,4,0,true,0,0,i)[0],3);
  assert.equal(simulate(0,1,20,3,0,true,0,0,i)[1],false);
  for(let t=0;t<400;t++){
    const expected=[t<48||(t>=106&&t<166),t<125,t<55||(t>=120&&t<175)||(t>=240&&t<295)];
    assert.equal(simulate(0,0,t,3,0,true,0,0,i)[1],expected[i]);
  }
}
console.log('Alarm priority, switches and click patterns OK');


const displayHit = new Function('x','y','top','step','height','count',
  'let hit=-1;' +
  code.split('  auto rows=')[1].split('  switch(page)')[0]
    .replace('[&](int top,int step,int count,int current)', 'const rows=(top,step,count,current)=>')
    .replace('touchDelta=(y-top)/step-current;buttonClick=true;', 'hit=Math.floor((y-top)/step);')
    .replace('auto displayRows=[&](int top,int step,int height,int count,int current)',
      'const displayRows=(top,step,height,count,current)=>') +
  'displayRows(top,step,height,count,0);return hit;');
const steps = [[39,28,26,6],[44,33,30,5]];
for (let count=2;count<=7;count++){
  const step=Math.min(50,Math.trunc(198/count));
  steps.push([40,step,step-3,count]);
}
for (const [top,step,height,n] of steps){
  for (let x=0;x<320;x++){
    for (let y=0;y<240;y++){
      let expected=-1;
      if(x>=10 && x<310){
        for(let i=0;i<n;i++){
          const start=top+step*i;
          if(y>=start && y<start+height)expected=i;
        }
      }
      assert.equal(displayHit(x,y,top,step,height,n),expected);
    }
  }
}
console.log('Display rows accept only the visible buttons');
