// Compile with -Itests/mock -IDISTILLER_Pro. No ESP32 or real strip needed.
#include "CasePattern.h"
#include <cassert>
#include <cstdlib>
#include <cstdio>
#include <ctime>
#include <functional>
#include <map>
#include <string>
using namespace Case20;
struct String:std::string {
  using std::string::string;
  using std::string::operator+=;
  String(const std::string& s):std::string(s){}
  explicit String(int n):std::string(std::to_string(n)){}
  String& operator+=(int n){append(std::to_string(n));return *this;}
  int toInt()const{return std::atoi(c_str());}
  bool reserve(size_t n){std::string::reserve(n);return true;}
};
#define F(x) x
enum { HTTP_GET,HTTP_POST };
struct Web {
  std::map<std::string,String> args;
  int status=0;
  std::function<void()> post;
  void sendHeader(const char*,const char*){}
  void send(int n,const char*,const String&){status=n;}
  String arg(const char* key){return args[key];}
  void on(const char*,int method,std::function<void()> cb){if(method==HTTP_POST)post=cb;}
} webServer;
Record stored{};
bool key=false,writeOK=true;
unsigned nvsWrites=0;
uint32_t legacyKey=15;
struct Preferences {
  bool begin(const char*,bool){return true;}
  bool isKey(const char*){return key;}
  uint32_t getUInt(const char*,int){return legacyKey;}
  size_t getBytesLength(const char*){return key?sizeof(stored):0;}
  size_t getBytes(const char*,void* dst,size_t n){memcpy(dst,&stored,n);return n;}
  void end(){}
};
bool storageBlob119(const char*,const char*,const void* src,size_t n){
  assert(n==sizeof(stored));
  if(!writeOK)return false;
  nvsWrites++;key=true;memcpy(&stored,src,n);return true;
}
bool requireUiRequest(){return true;}
bool otaStarted=false,otaSeen=false,onlineOtaWriting=false,wifiStaConfigured=false;
uint32_t otaRebootAt=0,lastUiActivity=0,clockMs=0;
int smartFlags107[3]={};
struct {int utcQuarter=0;} tftNight;
struct {uint8_t processMode=0;} cfg;
Inputs board;
int currentTopAlertState(){return board.state[0]==3?2:0;}
bool channelMonitored(int ch){return board.enabled[ch];}
int channelUiState(int ch){return board.state[ch];}
bool batteryCritical(){return board.critical;}
bool batteryLow(){return board.low;}
bool homeWifiConnectedNow(){return board.connected;}
uint32_t millis(){return clockMs;}
int tftMinute136(time_t,int){return board.minute;}
#include "CaseLight.h"

Inputs healthy(){
  Inputs in;
  for(int z=0;z<3;z++){in.enabled[z]=true;in.state[z]=1;}
  return in;
}
void rules(){
  Profile p;
  assert(p.valid() && p.legacy()==15 && !p.external());
  CaseLight led;
  Record r=led.snapshot(),copy;
  assert(r.valid() && CaseLight::decode(CaseLight::encode(r),copy));
  for(unsigned i=0;i<sizeof(r);i++){
    copy=r;reinterpret_cast<unsigned char*>(&copy)[i]^=1;
    assert(!copy.valid());
  }
  assert(!CaseLight::decode("bad",copy));
  for(int e=0;e<Count;e++){
    Rule q=p.rules[e];q.power=0;assert(q.valid(e)==!priority(e));
    q=p.rules[e];q.speed=9;assert(!q.valid(e));
    q=p.rules[e];q.hold=19;assert(q.valid(e)==!(priority(e)||transient(e)));
    q=p.rules[e];q.pause=14;assert(!q.valid(e));
    q=p.rules[e];q.r=q.g=q.b=0;assert(!q.valid(e));
    q=p.rules[e];q.hold=0;q.pause=1;assert(!q.valid(e));
  }
  for(int cap:{1,15,40})for(int e=0;e<Count;e++)for(int fx=0;fx<8;fx++){
    p.cap=cap;p.rules[e].fx=fx;
    for(int i=0;i<7;i++)for(unsigned ms=0;ms<8000;ms+=37){
      auto c=pixel(p,e,ms,i);
      assert((c>>16)<=unsigned(cap*255/100)&&int((c>>8)&255)<=cap*255/100&&int(c&255)<=cap*255/100);
      assert(!pixel(p,e,ms,i,0));
    }
  }
  p.flags|=Night;
  assert(p.quiet(1320)&&p.quiet(419)&&!p.quiet(420)&&!p.quiet(-1)&&!p.quiet(1319));
  p.fromH=5;p.fromM=5;p.toM=10;
  assert(p.quiet(305)&&!p.quiet(304)&&p.quiet(429)&&!p.quiet(430));
  p.toH=5;p.toM=5;assert(!p.valid());
}
void events(){
  Profile p;p.mode=2;p.flags|=Night;p.nightPct=0;p.idle=5;
  Engine g;Inputs in=healthy();uint32_t out[7]={};
  auto expect=[&](uint32_t t,Event e){g.render(p,in,t,out);assert(g.current==e);in.feedback=None;};
  expect(0,Boot);expect(1500,Normal);assert(out[1]);
  in.minute=1320;expect(1600,Normal);assert(!out[0]&&g.night);
  in.minute=-1;in.idleMs=14999;expect(1700,Normal);assert(out[0]);
  in.idleMs++;expect(1800,Normal);assert(!out[0]&&g.idle);
  in.feedback=Touch;expect(2000,Touch);assert(out[0]);expect(2100,Normal);
  in.mode=1;in.feedback=Saved;expect(2200,Started);expect(3700,Heat);
  in.mode=2;expect(3800,Collect);in.mode=3;expect(3900,Cool);
  in.mode=0;expect(4000,Finished);expect(7000,Normal);
  in.configured=true;in.connected=true;expect(7100,Online);
  in.connected=false;expect(7250,Offline);
  in.minute=30;in.updating=true;expect(7400,Updating);
  in.state[0]=3;in.state[1]=2;in.state[2]=4;in.feedback=Touch;
  expect(7600,Alarm);assert(!g.night&&!g.idle);
  for(int i=0;i<7;i++)assert(out[i]&&out[i]==pixel(p,in.channel(zone(i)),0,i));
  in.state[0]=1;in.critical=true;expect(7700,Critical);assert(out[0]&&out[6]);
  in.critical=false;expect(7800,Fault);assert(!out[0]&&out[2]&&out[6]);
  in.enabled[2]=false;expect(7900,Warning);assert(!out[6]&&out[4]);
  in.state[1]=1;expect(8000,Updating);
  in.updating=false;in.state[1]=0;expect(8100,Fault);
  in.state[1]=1;expect(8200,Restored);
  in.minute=-1;in.idleMs=0;in.suspect[1]=true;expect(10200,Unstable);assert(out[3]&&!out[6]);
  in.low=true;expect(10400,Low);assert(out[6]);
  in.low=false;in.suspect[1]=false;expect(10500,Normal);assert(out[2]&&!out[6]);
  in.state[0]=in.state[1]=5;expect(10600,Waiting);
  in=healthy();p.rules[Normal].hold=10;p.rules[Normal].pause=6;
  const uint32_t base=UINT32_MAX-3000;
  expect(base,Normal);assert(out[0]);expect(base+4999,Normal);assert(out[0]);
  expect(base+5000,Normal);assert(!out[0]);expect(base+35000,Normal);assert(out[0]);
  in.feedback=Saved;expect(base+36000,Saved);expect(base+36750,Normal);
}
uint32_t grb(int i){
  uint32_t v=0;
  for(int bit=0;bit<24;bit++){
    auto s=tx[24*i+bit];
    assert(s.level0==1 && !s.level1 && (s.duration0==4||s.duration0==8) && s.duration1+s.duration0==12);
    v=(v<<1)|(s.duration0==8);
  }
  return v;
}
void integration(){
  board=healthy();
  legacyKey=2*256+21;
  CaseLight migrated;migrated.begin();
  assert(migrated.profile.legacy()==legacyKey&&!(migrated.profile.flags&Custom));
  CaseLight lamp;lamp.route();
  auto tick=[&](uint32_t t){clockMs=t;lamp.frame(t,currentTopAlertState(),2,false,true,false,false,false,false);};
  tick(50);assert(!txActive&&!writes);
  Profile p;p.mode=2;p.flags|=Reverse|Duplicate;p.cap=10;
  auto &a=webServer.args;a["zone"]="2";a["event"]="18";
  auto post=[&](const char* action,int code){
    a["action"]=action;webServer.status=0;webServer.post();assert(webServer.status==code);
  };
  a["base"]=String(lamp.profile.legacy());a["original"]=CaseLight::encode(lamp.profile);
  a["profile"]=CaseLight::encode(p);a["value"]=String(p.legacy());
  a["zone"]="NaN";post("test",400);a["zone"]="2";
  post("test",200);tick(100);
  assert(!nvsWrites&&txActive&&writes==1&&grb(6)==0x190019&&!grb(0));
  txBusy=true;tick(500);assert(writes==1&&grb(6)==0x190019);
  txBusy=false;tick(1500);assert(writes==2&&grb(3)==0x190019);
  tick(3200);assert(!lamp.test&&!grb(3));tick(3300);assert(!txActive);
  post("preview",200);tick(3400);assert(grb(0)==0x001900&&!grb(5));
  board.state[2]=4;tick(3450);assert(!lamp.test&&!grb(0));
  post("test",409);tick(3500);assert(!txActive);
  board.state[2]=1;writeOK=false;post("save",500);assert(!lamp.profile.external());
  writeOK=true;post("save",200);assert(nvsWrites==1&&stored.valid());
  post("save",409);
  a["base"]=a["value"];a["original"]=a["profile"];post("save",200);assert(nvsWrites==1);
  CaseLight reboot;reboot.begin();assert(reboot.profile.flags==p.flags&&reboot.profile.cap==10);
  stored.crc^=1;CaseLight damaged;damaged.begin();assert(!damaged.profile.external());
  post("preview",200);tick(3600);board.state[0]=3;tick(3700);
  assert(!lamp.test&&grb(6)==0x001900&&!grb(0));
  assert(lamp.onboard(0,2,4000)==1);
  board.state[0]=1;post("test",200);post("stop",200);assert(!lamp.test);
  onlineOtaWriting=true;post("preview",409);tick(3800);assert(lamp.engine.current==Updating);
  txReady=false;CaseLight broken;broken.profile.mode=1;broken.show(lamp.previous,10,true);
  assert(broken.failed&&broken.onboard(0,2,4000)==1);
}
int main(int argc,char** argv){
  assert(argc==2 && CaseLight::encode(Profile{})==argv[1]);
  rules();events();integration();
  puts("CYD20: rules, timing, alerts, migration, HTTP, persistence and RMT simulation OK");
}
