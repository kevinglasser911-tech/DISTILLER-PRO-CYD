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
// Simulate actual DAC phrases and alert priorities from the sketch.
const tunes=JSON.parse(sig.split('tunes[8][4]=')[1].split(';')[0].replaceAll('{','[').replaceAll('}',']'));
assert.equal(tunes.length,8);
function note(pattern,ms){
  const n=tunes[pattern&7].find(([start,len])=>ms>=start && ms<start+len);
  return n?n[2]:0;
}
const colors=sig.split('static uint8_t flashColor(uint8_t color){')[1].split('}')[0];
const pattern=sig.slice(sig.indexOf('    if(age>=1500'),sig.indexOf('    output(hz'))
  .replace(/bool valid=false;[^]*?valid=true;/,'')
  .replace(/uint(8|16)_t/g,'let')
  .replace('1U<<(age/500)','1<<Math.floor(age/500)')
  .replace('rgb(light);','');
const simulate=new Function('flags','level','age','effect','t','valid','sounds','palette','preview','note',
  'function flashColor(color){'+colors+'}'+
  'const NONE=0,PRESS=1,ACCEPT=2,TEST_SOUND=3,TEST_RGB=4,STATUS=1,ALARM=2,CLICK=4,SAVED=8,WARN=16,FLASH=32,SUCCESS=64,EVENTS=128;'+
  pattern+';return [light,hz,sound>>3]');
const defaults=[0,1,2,3];
for(let flags=0;flags<256;flags++)for(let e=0;e<5;e++)for(let t of [0,154,155,175,250,499,500,680,2999,3000]){
  const out=simulate(flags,2,0,e,t,true,defaults,0,0,note);
  assert.deepEqual(out,[(flags&1)&&t%500<250?1:0,(flags&2)?note(3,t%3000):0,0]);
}
for(let choice=0;choice<32;choice++){
  const sounds=Array(4).fill(choice);
  for(let t=0;t<720;t++){
    const expected=note(choice,t);
    for(const [level,e] of [[0,1],[0,2],[0,3],[1,1],[2,3]]){
      const out=simulate(255,level,t,e,t,true,sounds,0,choice,note);
      assert.equal(out[1],expected);
      assert.equal(out[2],choice>>3);
    }
  }
}
for(let i=0;i<3;i++){
  assert.equal(simulate(255,0,20,1,0,true,defaults,i,0,note)[0],[6,5,7][i]);
  assert.equal(simulate(0,0,20,4,0,true,defaults,0,i,note)[0],[6,5,7][i]);
  assert.equal(simulate(255,1,20,4,0,true,defaults,0,i,note)[0],3);
  assert.equal(simulate(0,1,20,3,0,true,defaults,0,i,note)[1],0);
}
console.log('Eight melodies, four DAC levels, RGB and alarm priority OK');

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
