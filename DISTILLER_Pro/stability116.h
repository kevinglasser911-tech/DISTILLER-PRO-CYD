#pragma once
#include <atomic>
#include <cstring>
#include <strings.h>
#include <cmath>
// Fast response to falling voltage; slower smoothing during ordinary fluctuations.
static float filterBattery116(float previous,float measured){const float d=measured-previous;return previous+(d<-35.0f?0.35f:0.18f)*d;}
// RC assets from historical releases are named *_RC.zip or *_RC.1.zip.
static bool rcArchive116(const char* name){if(!name)return false;size_t n=strlen(name);if(n<7||strcasecmp(name+n-4,".zip"))return false;for(size_t i=0;i+3<=n-4;++i){if(strncasecmp(name+i,"_RC",3)==0&&(name[i+3]=='.'||name[i+3]=='_'||name[i+3]=='-'))return true;}return false;}
struct HaActivity116 {std::atomic<bool>& active;bool held=true;explicit HaActivity116(std::atomic<bool>& a):active(a){active.store(true);}void release(){if(held){active.store(false);held=false;}}~HaActivity116(){release();}HaActivity116(const HaActivity116&)=delete;};
