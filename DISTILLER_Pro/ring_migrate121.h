#pragma once
#include <stddef.h>
#include <stdint.h>
// Read newest records into a compact ring, one record at a time; no old-sized buffer.
template<class FileLike,class T> static bool ringRead121(FileLike& f,size_t base,uint16_t oldCap,uint16_t oldHead,uint16_t oldCount,T* dst,uint16_t newCap,uint16_t& count){
 count=0;if(!oldCap||oldHead>=oldCap||oldCount>oldCap||!newCap)return false;
 const uint16_t n=oldCount<newCap?oldCount:newCap;
 const uint16_t start=(oldHead+oldCap-n)%oldCap;
 for(uint16_t i=0;i<n;++i){const size_t off=base+size_t((start+i)%oldCap)*sizeof(T);if(!f.seek(off)||f.read(reinterpret_cast<uint8_t*>(&dst[i]),sizeof(T))!=sizeof(T))return false;}
 count=n;return true;
}
