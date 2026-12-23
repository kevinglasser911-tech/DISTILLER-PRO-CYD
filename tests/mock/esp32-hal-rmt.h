#pragma once
#include <cassert>
#include <cstdint>
// Host substitute for the Arduino ESP32 transmitter. Retains the live buffer.
struct rmt_data_t { unsigned duration0,level0,duration1,level1; };
enum { RMT_TX_MODE, RMT_MEM_NUM_BLOCKS_1, OUTPUT, LOW };
static bool txReady=true,txBusy=false,txActive=false;
static int writes=0;
static rmt_data_t *tx=nullptr;
inline bool rmtInit(int pin,int mode,int blocks,int rate){
  assert(pin==22&&mode==RMT_TX_MODE&&blocks==RMT_MEM_NUM_BLOCKS_1&&rate==10000000);
  txActive=txReady;return txReady;
}
inline bool rmtSetEOT(int pin,int end){return pin==22&&end==0;}
inline bool rmtDeinit(int pin){assert(pin==22&&!txBusy);txActive=false;return true;}
inline bool rmtTransmitCompleted(int pin){assert(pin==22);return !txBusy;}
inline bool rmtWriteAsync(int pin,rmt_data_t *data,unsigned n){
  assert(pin==22&&n==7*24&&txActive&&!txBusy);tx=data;writes++;return true;
}
inline void pinMode(int pin,int mode){assert(pin==22&&mode==OUTPUT);}
inline void digitalWrite(int pin,int val){assert(pin==22&&val==LOW);}
