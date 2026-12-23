#pragma once
#include <stddef.h>
#include <stdint.h>

// Read the newest records directly into the destination. A wrapped ring
// needs at most two contiguous reads, including migration from larger rings.
template<class FileLike,class T>
static bool ringRead121(FileLike& f,size_t base,uint16_t oldCap,uint16_t oldHead,
                        uint16_t oldCount,T* dst,uint16_t newCap,uint16_t& count){
  count=0;
  if(!oldCap || oldHead>=oldCap || oldCount>oldCap || !newCap)return false;
  const uint16_t n=oldCount<newCap?oldCount:newCap;
  const uint16_t start=(oldHead+oldCap-n)%oldCap;
  const uint16_t first=n<oldCap-start?n:oldCap-start;
  auto read=[&](uint16_t pos,T* out,uint16_t records){
    const size_t bytes=size_t(records)*sizeof(T);
    return !records || (f.seek(base+size_t(pos)*sizeof(T)) &&
           f.read(reinterpret_cast<uint8_t*>(out),bytes)==bytes);
  };
  if(!read(start,dst,first) || !read(0,dst+first,n-first))return false;
  count=n;
  return true;
}

// Both candidates must pass their existing integrity checks. An I/O error
// on reopening the newest slot must not hide a readable older checkpoint.
template<class Header,class Inspect,class Exists,class Load>
static bool restoreSlots(const char* const (&paths)[2],Inspect inspect,Exists exists,
                         Load load,bool& fallback,bool& failed){
  Header h[2]={};
  const bool valid[2]={inspect(0,h[0]),inspect(1,h[1])};
  const bool damaged=(!valid[0]&&exists(paths[0])) || (!valid[1]&&exists(paths[1]));
  fallback=false;
  bool unreadable=false;
  uint8_t slot=valid[1]&&(!valid[0] || int32_t(h[1].seq-h[0].seq)>0)?1:0;
  for(unsigned i=0;i<2;++i,slot^=1){
    if(!valid[slot])continue;
    if(load(slot,h[slot])){
      fallback=damaged||unreadable;
      failed=false;
      return true;
    }
    unreadable=true;
  }
  failed=damaged||unreadable;
  return false;
}
