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
const {samples,names}=require('../tools/sounds.cjs');
const header=fs.readFileSync(path+'CydPcm.h','utf8');
assert.equal(samples.length,8);
const levels=sig.split('percent[]={')[1].split('}')[0].split(',').map(Number);
assert.deepEqual(levels,[22,39,63,100]);
assert(sig.includes('choice<8?0:choice+1'));
const worker=sig.split('static void worker(void *arg)')[1].split('static uint8_t flashColor')[0];
assert(worker.includes('mode==SLEEP_DAC && self.audio'));
assert(worker.includes('pdMS_TO_TICKS(1500)'));
assert(worker.includes('self.closeDac()'));
assert(worker.includes('memset(block,code,sizeof(block))'));
assert(worker.includes('choice>=SILENCE'));
assert(sig.includes('if(from==to)return true;'));
for(const low of [0,1,2])for(const choice of [-1,0,7,8,807,900,1000]){
 const cmd=4096|(low<<10)|(choice<8?0:choice+1);
 assert.equal((cmd&1023)-1,choice<8?-1:choice);
 assert.equal((cmd>>10)&3,low);
}
for(let i=0;i<4;i++)for(let old=0;old<32;old++){
 const migrated=(old&7)|(levels[old>>3]<<3);
 const packed=BigInt(migrated)<<BigInt(10+10*i);
 assert.equal(Math.floor(Number(packed)/2**(10+10*i))%1024,migrated);
 assert.equal(migrated&7,old&7);
}
samples.forEach((wave,i)=>{
 assert(header.includes('"'+names[i]+'"'));
 assert.deepEqual(header.split('phrase'+i+'[] PROGMEM = {')[1].split('}')[0].trim().slice(0,-1).split(',').map(Number),wave.map(x=>x||0));
 assert(!wave[0]&&!wave.at(-1));
 assert(Math.max(...wave.map(Math.abs))===32256);
});
require('./audio.cjs');
const colors=sig.split('static uint8_t flashColor(uint8_t color){')[1].split('}')[0];
const pattern=sig.slice(sig.indexOf('    if(age>=1500'),sig.indexOf('    alertPlaying=enabled'))
  .replace(/bool valid=false;[^]*?valid=true;/,'')
  .replace(/uint(8|16)_t/g,'let')
  .replace('1U<<(age/500)','1<<Math.floor(age/500)')
  .replace('rgb(light);','').replace('bool enabled','let enabled').replaceAll('U:',':').replaceAll('U)',' )');
const simulate=new Function('flags','level','age','effect','t','palette','preview','alertPlaying',
 'function flashColor(color){'+colors+'}'+
 'const NONE=0,PRESS=1,ACCEPT=2,TEST_SOUND=3,TEST_RGB=4,STATUS=1,ALARM=2,CLICK=4,SAVED=8,WARN=16,FLASH=32,SUCCESS=64,EVENTS=128;'+
 'let valid=true,requested=true,changed=false,now=t,lastAlert=0,sounds=[0,1,2,3],cmd=null,play=x=>cmd=x;'+
 pattern+';return [light,cmd]');
for(let flags=0;flags<256;flags++)for(let e=0;e<5;e++)for(let t of [0,249,250,499,500,2999,3000]){
 assert.deepEqual(simulate(flags,2,0,e,t,0,0,false),[(flags&1)&&t%500<250?1:0,(flags&2)?3:null]);
}
for(const [level,period] of [[1,30000],[2,3000]]){
 assert.equal(simulate(255,level,0,1,period-1,0,0,true)[1],null);
 assert.equal(simulate(255,level,0,3,period,0,0,true)[1],level+1);
}
for(let i=0;i<32;i++)assert.equal(simulate(0,0,0,3,0,0,i,false)[1],i);
for(let i=0;i<3;i++)assert.equal(simulate(255,0,20,1,0,i,0,false)[0],[6,5,7][i]);
console.log('Eight PCM sounds, 100 levels plus mute, RGB and alarm priority OK');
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
