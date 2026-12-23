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
const {samples,names,packPcm}=require('../tools/sounds.cjs');
const header=fs.readFileSync(path+'CydPcm.h','utf8');
assert.equal(samples.length,16);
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
 assert.deepEqual(header.split('phrase'+i+'[] PROGMEM = {')[1].split('}')[0].trim().slice(0,-1).split(',').map(Number),packPcm(wave));
 assert(!wave[0]&&!wave.at(-1));
 assert(Math.max(...wave.map(Math.abs))===32256);
});
require('./audio.cjs');
const helpers=sig.slice(sig.indexOf('  static uint8_t flashColor'),sig.indexOf('  void sendState'))
 .replace(/static const uint8_t colors\[\]=\{([^}]+)\}/,'const colors=[$1]')
 .replace(/static (?:uint8_t|int|bool) /g,'function ')
 .replace(/(?:uint8_t|uint16_t|uint32_t) /g,'')
 .replace(/int (\w+)=/g,'let $1=').replaceAll('int ','');
const pattern='const enclosure={onboard:x=>x,frame(){}},rgb=()=>{};'+sig.slice(sig.indexOf('    if(age>=3200'),sig.indexOf('    alertPlaying=enabled'))
 .replace('const bool fx=', 'bool fx=')
 .replace(/bool valid=false;[^]*?valid=true;/,'').replace(/uint8_t|bool|int /g,'let ')
 .replace('1U<<(age/500)','1<<Math.floor(age/500)').replace('rgb(light);','');
const simulate=new Function('flags','level','age','effect','t','palette','preview','alertPlaying','options=0','plays=1',
 helpers+
 'const NONE=0,PRESS=1,ACCEPT=2,TEST_SOUND=3,TEST_RGB=4,STATUS=1,ALARM=2,CLICK=4,SAVED=8,WARN=16,FLASH=32,SUCCESS=64,EVENTS=128;'+
 'let valid=true,requested=true,changed=false,now=t,lastAlert=0,sounds=[0,1,2,3],cmd=null,play=x=>cmd=x,testOptions=options,testPalette=palette;'+
 pattern+';return [light,cmd]');
for(let flags=0;flags<256;flags++)for(let e=0;e<5;e++)for(let t of [0,249,250,499,500,2999,3000]){
 assert.deepEqual(simulate(flags,2,0,e,t,0,0,false),[(flags&1)&&t%500<250?1:0,(flags&2)?3:null]);
}
for(const level of [1,2])for(const [mode,period] of [0,5000,5000,3000,15000,30000,60000,300000].entries()){
 const opt=mode<<(level===2?7:4);
 const run=(ms,count)=>simulate(255,level,0,3,ms,0,0,true,opt,count)[1];
 assert.equal(run(period-1,1),null);
 assert.equal(run(period,1),mode?level+1:null);
 assert.equal(run(300000,3),mode<3?null:level+1);
 assert.equal(run(5000,2),mode===2||mode===3?level+1:null);
}
for(let e=0;e<6;e++)for(let m=0;m<4;m++){
 const opt=m<<[10,10,12,14,25,27][e];
 const start=simulate(0,0,0,4,0,0,e,false,opt)[0];
 assert(start>=1&&start<=7);
 if(e===2||e===3)assert.equal(start,e===2?3:1);
}
assert.equal(simulate(255,2,0,4,0,0,0,false,8)[1],1027);
for(let i=0;i<3;i++)assert.equal(simulate(255,0,20,1,0,i,0,false)[0],[6,5,7][i]);
// Drive the scheduler through changing alert levels, including millis() rollover.
const step=new Function('state','level','now','options',
 helpers+
 'const NONE=0,PRESS=1,ACCEPT=2,TEST_SOUND=3,TEST_RGB=4,STATUS=1,ALARM=2,CLICK=4,SAVED=8,WARN=16,FLASH=32,SUCCESS=64,EVENTS=128;'+
 'const flags=255,valid=true,requested=false,changed=state.level!==level,t=now,age=0,preview=0,palette=0;'+
 'let effect=0,cmd=null,play=x=>cmd=x,sounds=[8,9,10,11],{plays,lastAlert,alertPlaying}=state;'+
 pattern.replace('now-lastAlert','((now-lastAlert)>>>0)')+
 'Object.assign(state,{plays,lastAlert,alertPlaying:enabled,level});return cmd;');
for(const start of [0,0xfffff000]){
 const state={level:0,plays:0,lastAlert:0,alertPlaying:false};
 const log=[];
 for(let ms=0;ms<=34000;ms+=100){
  const level=ms<1000?1:ms<13000?2:ms<16000?0:ms<17000?2:ms<20000?0:2;
  const cmd=step(state,level,(start+ms)>>>0,2<<7);
  if(cmd!==null)log.push([ms,cmd]);
 }
 assert.deepEqual(log,[[0,10],[1000,11],[6000,11],[11000,11],[13000,-1],[16000,11],[17000,-1],[20000,11],[25000,11],[30000,11]]);
}
for(let mode=0;mode<3;mode++)for(let melody=0;melody<16;melody++)for(let volume=0;volume<=100;volume++){
 const encoded=(melody&7)+(volume<<3)+(melody>=8?1024:0);
 const bank=encoded>=1024?8192:0,choice=encoded&1023;
 const cmd=bank|4096|(mode<<10)|(choice<8?0:choice+1);
 const received=(cmd&1023)-1;
 assert.equal((cmd>>10)&3,mode);
 if(!volume)assert.equal(received,-1);
 else{
  assert.equal((cmd&8192?8:0)+(received&7),melody);
  assert.equal(received>>3,volume);
 }
}
console.log('16 sounds, 8 schedules per alert, RGB previews and alarm priority OK');
const displayHit = new Function('x','y','top','step','height','count',
  'let hit=-1;' +
  code.split('  auto rows=')[1].split('  switch(page)')[0]
    .replace('[&](int top,int step,int count,int current)', 'const rows=(top,step,count,current)=>')
    .replace('touchDelta=(y-top)/step-current;buttonClick=true;', 'hit=Math.floor((y-top)/step);')
    .replace('auto displayRows=[&](int top,int step,int height,int count,int current)',
      'const displayRows=(top,step,height,count,current)=>') +
  'displayRows(top,step,height,count,0);return hit;');
const dimension=name=>Number(code.split('DISPLAY_'+name+' = ')[1].split(';')[0]);
const steps=['HUB','GROUP'].map((group,i)=>[...['TOP','STEP','HEIGHT'].map(key=>dimension(group+'_'+key)),i?4:6]);
assert(code.includes('#define DISPLAY_GROUP_ROWS 4'));
assert(code.includes('kind==PAINT_DISPLAY_GROUP?DISPLAY_GROUP_ROWS'));
assert(code.indexOf('if(!currentCount){')>0 && code.indexOf('if(!currentCount){')<code.indexOf('/currentCount:46'));
for (let count=3;count<=6;count++){
  const step=Math.min(50,Math.trunc(198/count));
  steps.push([dimension("CHOICE_TOP"),step,step-3,count]);
}
for (const [top,step,height,n] of steps){
  assert(top>=37 && height>=30 && height<=step && top+(n-1)*step+height<=240);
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
