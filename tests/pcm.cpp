// Feed the real firmware decoder into the no-loss test on a host.
#include <cstdint>
#include <cstdio>
#define PROGMEM
#include "CydPcmDecoder.h"
#include "CydPcm.h"
int main(){
  for(auto& phrase:phrases){
    CydPcmDecoder decoder(phrase.data);
    for(size_t n=0;n<phrase.length;n++){
      int value=decoder.next();
      if(value < -32768 || value>32767)return 1;
      std::putchar(value & 255);
      std::putchar((value>>8)&255);
    }
  }
}
