#pragma once
#include <stdint.h>

// Stream signed third differences in blocks of 32 samples. Each block starts
// at a byte boundary. Only the last block of a phrase can be short.
class CydPcmDecoder {
  const uint8_t* src;
  uint32_t bits=0;
  unsigned left=0, width=0, available=0;
  int32_t sample=0, slope=0, curvature=0;
public:
  explicit CydPcmDecoder(const uint8_t* data):src(data){}
  int32_t next(){
    if(!left){width=*src++;left=32;}
    --left;
    while(available<width){
      bits|=uint32_t(*src++)<<available;
      available+=8;
    }
    const uint32_t code=bits&((1U<<width)-1);
    bits>>=width;
    available-=width;
    curvature+=(code&1)?-int32_t(code/2)-1:int32_t(code/2);
    slope+=curvature;
    sample+=slope;
    return sample;
  }
};
