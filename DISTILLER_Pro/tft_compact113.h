#pragma once
#include <Adafruit_GFX.h>
#include <Adafruit_ST7735.h>
#include "tft_hardware113.h"
// Existing renderer retains a 320x240 logical canvas. Compact adapter writes
// directly to the ST7735S in 160x128 landscape (no full-screen RAM buffer).
class TftCompact113 : public Adafruit_GFX {
  Adafruit_ST7735& panel;
  bool map(int16_t x,int16_t y,int16_t w,int16_t h,int16_t& a,int16_t& b,int16_t& c,int16_t& d){return tftScaleSpan113(x,w,320,160,a,c)&&tftScaleSpan113(y,h,240,128,b,d);}
public:
  explicit TftCompact113(Adafruit_ST7735& p):Adafruit_GFX(320,240),panel(p){}
  void drawPixel(int16_t x,int16_t y,uint16_t color) override {int16_t a,b,c,d;if(map(x,y,1,1,a,b,c,d))panel.drawPixel(a,b,color);}
  void startWrite() override {panel.startWrite();}
  void endWrite() override {panel.endWrite();}
  void writePixel(int16_t x,int16_t y,uint16_t color) override {int16_t a,b,c,d;if(map(x,y,1,1,a,b,c,d))panel.writePixel(a,b,color);}
  void writeFillRect(int16_t x,int16_t y,int16_t w,int16_t h,uint16_t color) override {int16_t a,b,c,d;if(map(x,y,w,h,a,b,c,d))panel.writeFillRect(a,b,c,d,color);}
  void writeFastHLine(int16_t x,int16_t y,int16_t w,uint16_t color) override {writeFillRect(x,y,w,1,color);}
  void writeFastVLine(int16_t x,int16_t y,int16_t h,uint16_t color) override {writeFillRect(x,y,1,h,color);}
  void fillRect(int16_t x,int16_t y,int16_t w,int16_t h,uint16_t color) override {int16_t a,b,c,d;if(map(x,y,w,h,a,b,c,d))panel.fillRect(a,b,c,d,color);}
  void drawFastHLine(int16_t x,int16_t y,int16_t w,uint16_t color) override {fillRect(x,y,w,1,color);}
  void drawFastVLine(int16_t x,int16_t y,int16_t h,uint16_t color) override {fillRect(x,y,1,h,color);}
  void fillScreen(uint16_t color) override {panel.fillScreen(color);}
};
