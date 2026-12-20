#pragma once
#include <stdint.h>
#include <stddef.h>
// Transport-independent cursor: at most one nonblocking write per tick.
struct UiStreamCursor282 {
  static const size_t CHUNK=2048;
  size_t offset=0;
  uint32_t started=0, progress=0;
  void begin(uint32_t now){offset=0;started=progress=now;}
  // Writer contract: positive bytes accepted; zero = would block; negative = fatal.
  // 0 pending, 1 complete, -1 aborted. No retry loop or sleep here.
  template<class Writer>
  int tick(uint32_t now,const uint8_t* header,size_t hn,const uint8_t* body,size_t bn,Writer write){
    if(offset==hn+bn)return 1;
    if(uint32_t(now-progress)>=5000u||uint32_t(now-started)>=30000u)return -1;
    const bool inHeader=offset<hn;
    const uint8_t* data=inHeader?header+offset:body+(offset-hn);
    const size_t left=inHeader?hn-offset:hn+bn-offset;
    const size_t count=left<CHUNK?left:CHUNK;
    const int n=write(data,count);
    if(n<0||size_t(n)>count)return -1;
    if(n){offset+=size_t(n);progress=now;}
    return offset==hn+bn?1:0;
  }
};
