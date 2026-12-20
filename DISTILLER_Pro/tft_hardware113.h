#pragma once
#include <stdint.h>
// Persist one hardware word; no changes to EEPROM or existing backup schemas.
struct TftHardware113 {
  uint8_t model=0; // 0 ST7789 240x320; 1 ST7735S 128x160
  uint8_t tab=0;   // 0 black, 1 red, 2 green
  uint8_t rotation=1; // landscape only, normal or 180 degrees
  uint8_t invert=1;
};
static bool tftHardwareValid113(const TftHardware113& p){return p.model<=1&&p.tab<=2&&(p.rotation==1||p.rotation==3)&&p.invert<=1;}
static uint32_t tftHardwarePack113(const TftHardware113& p){return 0xD3000000UL|((uint32_t)p.model<<16)|((uint32_t)p.tab<<8)|((uint32_t)p.rotation<<4)|p.invert;}
static TftHardware113 tftHardwareUnpack113(uint32_t n){TftHardware113 p;if((n&0xFF000000UL)!=0xD3000000UL)return p;p.model=(n>>16)&255;p.tab=(n>>8)&255;p.rotation=(n>>4)&15;p.invert=n&15;return tftHardwareValid113(p)?p:TftHardware113{};}
// Clip a logical interval and map to a physical interval. Always preserve a
// visible 1-pixel stroke (thin strokes and text may still alias at half size).
static bool tftScaleSpan113(int16_t at,int16_t length,int16_t logical,int16_t physical,int16_t& start,int16_t& count){
  int32_t a=at,b=a+length;if(length<=0||b<=0||a>=logical)return false;if(a<0)a=0;if(b>logical)b=logical;
  start=(a*physical)/logical;int16_t end=(b*physical)/logical;if(end<=start)end=start+1;count=end-start;return true;
}
