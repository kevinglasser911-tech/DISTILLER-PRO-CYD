#pragma once
#include <stdint.h>
// Persist one hardware word; no changes to EEPROM or existing backup schemas.
struct TftHardware113 {
  uint8_t model=0; // Legacy backup field, always zero on CYD
  uint8_t tab=0;   // Reserved for older backups
  uint8_t rotation=1; // landscape only, normal or 180 degrees
  uint8_t invert=0;
};
static bool tftHardwareValid113(const TftHardware113& p){return p.model<=1&&p.tab<=2&&(p.rotation==1||p.rotation==3)&&p.invert<=1;}
static uint32_t tftHardwarePack113(const TftHardware113& p){return 0xD3000000UL|((uint32_t)p.model<<16)|((uint32_t)p.tab<<8)|((uint32_t)p.rotation<<4)|p.invert;}
static TftHardware113 tftHardwareUnpack113(uint32_t n){TftHardware113 p;if((n&0xFF000000UL)!=0xD3000000UL)return p;p.model=(n>>16)&255;p.tab=(n>>8)&255;p.rotation=(n>>4)&15;p.invert=n&15;return tftHardwareValid113(p)?p:TftHardware113{};}
