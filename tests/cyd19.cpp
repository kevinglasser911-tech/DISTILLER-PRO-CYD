#include "smart107.h"
#include "ring_migrate121.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <vector>
#include <atomic>

// Mock clock, channels, audio task and journal. Include the sketch methods
// verbatim in the translation unit, without the Arduino runtime.
static uint32_t t, sensorSampleSeq110, settingsRevision, startupAt;
static uint16_t startupCheck=UINT16_MAX;
static bool settingsStorageReady=true,settingsWriteFailures,eepromBatch;
static bool webServerStarted=true,wifiAPEnabled=true,historyMounted=true,historyWriteFailed;
static bool archiveFailed256,archiveFallback,historyFallback;
static struct {bool limited;}ram117;
static struct CydSignals {enum{DAC_ERROR=2};std::atomic<int> audioStatus{0};}cydSignals;
static struct {uint8_t processMode;}cfg;
static bool monitored[3], sensorSampleValid110[3],grace[3];
static float sensorSampleRaw110[3],smartRate[3],warning[3],alarm[3];
static uint8_t smartEtaMin[3],smartFlags107[3];
static uint16_t smartBad107[3],smartEpisodes107[3],smartJumps107[3];
static unsigned events;
uint32_t millis(){return t;}
void addWebEvent(const char*,int){++events;}
bool homeWifiConnectedNow(){return false;}
void configTime(int,int,const char*,const char*){assert(false);}
bool channelMonitored(int ch){return monitored[ch];}
bool channelReadOk(int ch){return monitored[ch]&&sensorSampleValid110[ch];}
bool sensorStarting(int ch){return grace[ch];}
float channelTemperature(int ch){return sensorSampleRaw110[ch]+0.5f;}
float* channelWarningPtr(int ch){return warning+ch;}
float* channelAlarmPtr(int ch){return alarm+ch;}
const char* channelName(int){return "Куб";}
// EMBED_SKETCH

static void boot(){
  t=startupAt=0xfffff000U;
  t+=9999;startupTick();assert(startupCheck==UINT16_MAX && !events);
  ++t;startupTick();assert(!startupCheck && events==1); // USB only, no sensors
  historyFallback=true;archiveFallback=true;
  startupTick();assert(!startupCheck&&events==1); // immutable snapshot
  startupCheck=UINT16_MAX;monitored[2]=true;
  startupTick();assert(startupCheck==(16|32|1024));
  historyFallback=archiveFallback=monitored[2]=false;
  settingsWriteFailures=historyWriteFailed=archiveFailed256=ram117.limited=true;
  wifiAPEnabled=false;cydSignals.audioStatus=2;startupCheck=UINT16_MAX;
  startupTick();assert(startupCheck==(1|2|4|8|64|128));
}
static void sample(float a,float b=NAN,float c=NAN){
  t+=1500;
  ++sensorSampleSeq110;
  sensorSampleRaw110[0]=a;sensorSampleRaw110[1]=b;sensorSampleRaw110[2]=c;
  for(unsigned i=0;i<3;i++)sensorSampleValid110[i]=isfinite(sensorSampleRaw110[i]);
  smartTick256();
}
static void trends(){
  t=0xffffc000U;sensorSampleSeq110=0xfffffffeU;
  monitored[0]=true;warning[0]=78;alarm[0]=90;
  // 0.0625 per 1500 ms = 2.5 degrees/min. Includes millis and sequence wrap.
  for(int n=0;n<42;n++){sample(70+n/16.f);assert(!smartEtaMin[0]);}
  sample(70+42/16.f);
  assert(fabsf(smartRate[0]-2.5f)<0.001f);
  assert(smartEtaMin[0]==2 && sensorAdvice(0,1)==2); // corrected 73.125
  for(int i=43;i<=120;i++)sample(70+i/16.f);
  assert(smartEtaMin[0]==5 && sensorAdvice(0,2)==0); // target now 90
  for(int i=121;i<=312;i++)sample(70+i/16.f);
  assert(!smartEtaMin[0] && sensorAdvice(0,3)==0);
  sample(94);assert(smartFlags107[0]==2 && smartJumps107[0]==1);
  assert(!smartEtaMin[0] && sensorAdvice(0,1)==201);
  for(unsigned i:{0,2,3,4,5})assert(!sensorAdvice(0,i));
  for(int n=0;n<40;n++)smartTick256(); // repeated loops do not add samples
  assert(smartJumps107[0]==1);
  for(int n=0;n<20;n++)sample(94);
  assert(!smartFlags107[0]);
  sample(89);assert(smartJumps107[0]==2 && smartFlags107[0]==2);
  ++settingsRevision;smartTick256();assert(!smartFlags107[0]&&!smartJumps107[0]);
  for(int i=0;i<=42;i++)sample(70+i/16.f);
  sample(72);assert(!smartEtaMin[0]); // reversal
  for(int i=0;i<=55;i++)sample(72-i/16.f);
  assert(smartRate[0]<0 && !smartEtaMin[0]);
  ++settingsRevision;
  for(int i=0;i<=42;i++)sample(70+i/16.f);
  assert(smartEtaMin[0]);
  sample(NAN);assert(!smartEtaMin[0] && isnan(smartRate[0]));
  for(int i=0;i<2;i++){sample(72);sample(NAN);}
  sample(72);assert(smartFlags107[0]==1 && smartEpisodes107[0]==3);
  t+=7000;sample(82);assert(!smartFlags107[0]&&!smartEtaMin[0]&&!smartJumps107[0]);
  for(int i=1;i<=42;i++)sample(82+i/16.f);
  assert(smartEtaMin[0]);
  for(int n=0;n<10;n++)sample(82+42/16.f);
  assert(!smartEtaMin[0]); // plateau
  sample(82+43/16.f);assert(!smartEtaMin[0]); // do not reuse pre-plateau trend
  ++settingsRevision;
  for(int n=0;n<=42;n++)sample(20+n/16.f);
  assert(smartEtaMin[0]);sample(24);
  assert(!smartEtaMin[0] && !smartJumps107[0]); // acceleration below 3 °C
  sample(27);assert(!smartJumps107[0]); // threshold is strictly greater than 3
  sample(30.0625);assert(smartJumps107[0]==1);
  t+=900;sample(35);assert(!smartEtaMin[0] && smartJumps107[0]==1);
  ++settingsRevision;
  for(int n=0;n<=42;n++)sample(20+(n<28?n:28+5*(n-28))/16.f);
  assert(!smartEtaMin[0] && smartRate[0]>0); // acceleration
  ++settingsRevision;
  for(int n=0;n<=42;n++)sample(-50+n/64.f);
  assert(!smartEtaMin[0] && smartRate[0]>0); // beyond 120 min
}
static void flat(){
  cfg.processMode=1;monitored[1]=true;
  for(int n=0;n<200;n++){sample(23,30+n/16.f);assert(!smartFlags107[0]);}
  sample(23,42.5f);
  assert(smartFlags107[0]==4 && !smartFlags107[1] && sensorAdvice(0,1)==202);
  sample(23.0625,42.5625);assert(!smartFlags107[0]);
  monitored[1]=false;++settingsRevision;
  for(int n=0;n<400;n++){sample(40);assert(!smartFlags107[0]);}
  sample(40);assert(smartFlags107[0]==4);
  sample(NAN);sample(40);assert(!smartFlags107[0]);
  cfg.processMode=0;
  for(int n=0;n<=401;n++)sample(40);
  assert(!smartFlags107[0]);
  cfg.processMode=1;
  for(int n=0;n<400;n++)sample(40);
  grace[0]=true;sample(40);grace[0]=false;sample(40);
  assert(!smartFlags107[0]);
}
struct MemFile{
 std::vector<uint32_t> data;
 size_t pos=0,reads=0,failAt=0;
 bool seek(size_t at){pos=at;return pos<=data.size()*4;}
 size_t read(uint8_t* out,size_t len){
   assert(pos+len<=data.size()*4);
   if(++reads==failAt)return 0;
   memcpy(out,reinterpret_cast<uint8_t*>(data.data())+pos,len);pos+=len;return len;
 }
};
static void storage(){
  for(int cap:{1,40,100,121,721}){
    MemFile m;m.data.push_back(99999);
    for(int i=0;i<cap;i++)m.data.push_back(i);
    for(int head=0;head<cap;head++)for(int n:{0,1,cap/2,cap})for(int limit:{1,40,121}){
      uint32_t dst[121];uint16_t size=65535;
      m.reads=0;
      assert(ringRead121(m,4,cap,head,n,dst,limit,size));
      assert(m.reads<=2 && size==(n<limit?n:limit));
      for(int k=0;k<size;k++)assert(dst[k]==unsigned((head+cap-size+k)%cap));
    }
  }
  struct Header{uint32_t seq;};
  const char* const paths[]={"A","B"};
  bool fallback,failed,exists[2]={},valid[2]={};
  Header headers[]={{0xffffffffU},{0}}; // sequence wrap
  int loaded=-1;
  auto inspect=[&](int i,Header& h){h=headers[i];return valid[i];};
  auto present=[&](const char* path){return exists[path[0]-'A'];};
  MemFile files[]={{{1,2,3}},{{4,5,6}}};
  uint32_t dst[3]={};uint16_t n=0;
  auto load=[&](int i,Header){
    if(!ringRead121(files[i],0,3,2,3,dst,3,n))return false;
    loaded=i;return true;
  };
  auto restore=[&](){loaded=-1;for(auto& file:files)file.reads=0;
    return restoreSlots<Header>(paths,inspect,present,load,fallback,failed);};
  assert(!restore() && !failed && !fallback);
  exists[0]=valid[0]=true;assert(restore() && !failed && !fallback && !loaded);
  exists[1]=true;assert(restore() && !failed && fallback && !loaded);
  valid[1]=true;assert(restore() && !failed && !fallback && loaded==1 && dst[0]==6);
  files[1].failAt=2;
  assert(restore() && !failed && fallback && loaded==0 && dst[0]==3 && dst[2]==2);
  files[0].failAt=1;assert(!restore() && failed && !n && loaded<0);
  valid[0]=valid[1]=false;assert(!restore() && failed && !fallback);
}
int main(){
 boot();trends();flat();storage();
 printf("Startup, sample trends, alerts, wrap and Flash fallback OK. Monitor: %zu bytes/channel\n",sizeof(Smart107Channel));
}
