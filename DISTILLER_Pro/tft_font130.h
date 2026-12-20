#pragma once
#include <stdint.h>
struct TftNumberScale130 { uint8_t x,y; };
inline TftNumberScale130 tftSharedScale130(unsigned length,int width,int height,int preferred) {
  if(length==0)length=1;
  int y=preferred<1?1:preferred;
  if(y>height/8)y=height/8;
  if(y<1)y=1;
  int x=width/(6*(int)length);
  if(x>y)x=y;
  if(x<1)x=1;
  return {(uint8_t)x,(uint8_t)y};
}
inline TftNumberScale130 tftLayoutScale130(bool compact,uint8_t layout,unsigned count,uint8_t font,unsigned length) {
  if(count<1||count>3)count=1;
  const int base=compact?(count==1?4:2):layout==2?(count==1?8:5):layout==1?2:count==1?6:count==2?4:3;
  const int h=compact?86/(int)count:layout==2?(150-((int)count-1)*6)/(int)count:46;
  const int width=compact?(count==1?148:80):layout==2?(count==1?282:156):layout==1?145:count==1?280:count==2?132:84;
  const int height=compact?(count==1?h-37:h-2):layout==2?(count==1?95:h-5):layout==1?h-15:70;
  return tftSharedScale130(length,width,height,base+(font==1?-1:font==2?1:0));
}
