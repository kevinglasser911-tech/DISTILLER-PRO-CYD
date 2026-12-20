#pragma once
#include <stdint.h>
#include <math.h>
// Read-only diagnostics. Fixed memory, no network/Flash, no process control.
struct Smart107Sample { float lo=NAN,hi=NAN; uint16_t bad=0,good=0; uint8_t jumps=0,episodes=0; };
struct Smart107Channel {
 Smart107Sample buckets[10]; uint8_t head=0,filled=0; uint32_t at=0,lastAt=0; float last=NAN; bool wasBad=false,started=false;
 void reset(){*this=Smart107Channel{};}
 void tick(uint32_t now,bool valid,float v){
  if(!started){started=true;at=now;}else if(now-at>=30000UL){uint32_t gap=(now-at)/30000UL;if(gap>=10){reset();started=true;at=now;}else{while(gap--){head=(head+1)%10;buckets[head]=Smart107Sample{};if(filled<9)++filled;at+=30000UL;}}}
  auto& b=buckets[head];if(!valid||!isfinite(v)){if(b.bad<65535)++b.bad;if(!wasBad&&b.episodes<255)++b.episodes;wasBad=true;last=NAN;return;}
  wasBad=false;if(b.good<65535)++b.good;if(isfinite(last)&&now-lastAt<=2200UL&&fabsf(v-last)>3.0f&&b.jumps<255)++b.jumps;
  last=v;lastAt=now;if(!isfinite(b.lo)||v<b.lo)b.lo=v;if(!isfinite(b.hi)||v>b.hi)b.hi=v;
 }
 unsigned bad()const{unsigned n=0;for(auto& b:buckets)n+=b.bad;return n;}
 unsigned episodes()const{unsigned n=0;for(auto& b:buckets)n+=b.episodes;return n;}
 unsigned jumps()const{unsigned n=0;for(auto& b:buckets)n+=b.jumps;return n;}
 float span()const{float lo=NAN,hi=NAN;for(auto& b:buckets){if(isfinite(b.lo)&&(!isfinite(lo)||b.lo<lo))lo=b.lo;if(isfinite(b.hi)&&(!isfinite(hi)||b.hi>hi))hi=b.hi;}return hi-lo;}
 bool mature(uint32_t)const{unsigned good=0;for(auto& b:buckets)good+=b.good;return filled==9&&good>=150;}
};
