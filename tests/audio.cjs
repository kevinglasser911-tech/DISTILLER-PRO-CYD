const fs=require('fs'),assert=require('node:assert/strict');
const {samples}=require('../tools/sounds.cjs');
const source=fs.readFileSync('DISTILLER_Pro/CydSignals.h','utf8');
const body=source.split('uint8_t sample(int x){')[1].split('\n    }')[0]
 .replaceAll('int ','let ').replace('uint8_t(q)','q');
const shaper=new Function('let e1=0,e2=0;return x=>{'+body+'}');
assert(source.includes('c.freq_hz=352800'));
// Compare rounding error after three moving averages of equal duration
// at either sample rate. This measures codes, not amplifier or speaker noise.
function meter(width){
 const delays=Array.from({length:3},()=>new Float64Array(width));
 const sums=[0,0,0];
 let index=0,energy=0,count=0;
 return {
  add(x){
   for(let i=0;i<3;i++){
    sums[i]+=x-delays[i][index];
    delays[i][index]=x;
    x=sums[i]/width;
   }
   index=(index+1)%width;
   energy+=x*x;
   count++;
  },
  mean(){return energy/count;}
 };
}
const baseCode=new Function('gain','const NEUTRAL=52;'+source.split('static int baseCode(int gain){')[1].split('}')[0]);
function measure(wave,pct,compare,reduced){
 const gain=pct*pct+25-Math.floor((pct+3)/4);
 const bias=(reduced?baseCode(gain):52)*65536;
 const point=i=>{
  const v=Math.trunc((wave[i]||0)*gain/125);
  return i>=64?v:Math.floor(v*i*i*(192-2*i)/2**18);
 };
 const sample=shaper();
 const modern=meter(32),legacy=meter(8);
 let last=bias,a=0,b=0,c=point(0),d=point(1),sum=0,prev=0,error=0;
 for(let i=0;i<Math.ceil(wave.length/32)*32;i++){
  const u=c-a,v=2*a-5*b+4*c-d,w=3*(b-c)+d-a;
  for(let k=1;k<=4;k++){
   const next=bias+b+((k*(16*u+k*(4*v+k*w)))>>7);
   for(let t=1;t<=8;t++){
    const x=last+(((next-last)*t)>>3),q=sample(x);
    assert(q>=0&&q<128);
    if(!i&&k===1&&t===1)assert.equal(q,bias/65536);
    sum+=(q-bias/65536)*(x-bias);
    if(compare)modern.add(q-x/65536);
   }
   last=next;
  }
  a=b;b=c;c=d;d=point(i+2);
  if(compare){
   const next=Math.round((wave[i]||0)/256);
   for(let k=1;k<=8;k++){
    const value=(prev*(8-k)+next*k)*gain;
    const q=Math.floor((value+error+128000)/256000);
    error+=value-q*256000;
    legacy.add(q-value/256000);
   }
   prev=next;
  }
 }
 assert.equal(last,bias);
 assert.equal(sample(last),bias/65536);
 if(compare)assert(modern.mean()<legacy.mean());
 return {sum,ratio:modern.mean()/legacy.mean()};
}
let worst=0,tail=0;
for(let pct=1;pct<=100;pct++){
 const gain=pct*pct+25-Math.floor((pct+3)/4);
 const bias=baseCode(gain);
 const filter=shaper(),m=meter(32),old=meter(8);
 for(let n=1;n<=8192;n++){
  const curve=Math.floor(n*n*(24576-2*n)/2**23);
  const x=bias*(65536-curve),q=filter(x);
  assert(q>=0&&q<=bias+2);
  if(n===8192)assert.equal(q,0);
  m.add(q-x/65536);
 }
 for(let n=0;n<2048;n++){
  const x=(8+Math.ceil(gain/250))*(2047-n)/2047;
  old.add(Math.round(x)-x);
 }
 tail=Math.max(tail,m.mean()/old.mean());
}
for(const reduced of [true,false])for(const wave of samples){
 let last=0;
 for(let pct=1;pct<=100;pct++){
  const compare=[1,5,10,22,39,63,100].includes(pct);
  const {sum,ratio}=measure(wave,pct,compare,reduced);
  assert(sum>last);
  last=sum;
  if(compare)worst=Math.max(worst,ratio);
 }
}
assert(tail<1);
console.log('Worst filtered rounding error vs CYD12, dB, melody / ramp:',
 ...[worst,tail].map(x=>(10*Math.log10(x)).toFixed(1)));
