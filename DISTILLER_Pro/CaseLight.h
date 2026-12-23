#pragma once
#include "CasePattern.h"
#include <esp32-hal-rmt.h>

// P3 / IO22, seven WS2812B in GRB order. CN1 / IO27 stays on OneWire.
// esp32-hal-rmt uses the same peripheral as NeoPixel. Keep its TX buffer
// alive and never wait for the wire in the sensor or HTTP loop.
struct CaseLight {
  static constexpr int Pin=22;
  Case20::Profile profile,trial;
  Case20::Engine engine;
  rmt_data_t symbols[7*24]={};
  uint32_t previous[7]={};
  uint32_t last=0,sentAt=0,start=0,lastRetry=0;
  bool active=false,sent=false,failed=false,refresh=false;
  uint8_t test=0,testEvent=0,testZone=0,feedback=Case20::None;
  int minute=-1;

  template<typename T> static String encode(const T& obj){
    String out;
    if(!out.reserve(sizeof(obj)*2))return out;
    const auto* src=reinterpret_cast<const uint8_t*>(&obj);
    const char* hex="0123456789abcdef";
    for(unsigned i=0;i<sizeof(obj);i++){out+=hex[src[i]>>4];out+=hex[src[i]&15];}
    return out;
  }
  template<typename T> static bool decode(const String& s,T& obj){
    if(s.length()!=2*sizeof(obj))return false;
    auto* dst=reinterpret_cast<uint8_t*>(&obj);
    auto digit=[](char c){return c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?10+c-'a':-1;};
    for(unsigned i=0;i<sizeof(obj);i++){
      int a=digit(s[2*i]),b=digit(s[2*i+1]);
      if(a<0 || b<0)return false;
      dst[i]=uint8_t(a*16+b);
    }
    return obj.valid();
  }
  Case20::Record snapshot()const{return {profile.checksum(),profile,{0,0}};}
  static bool persist(const Case20::Record& r){
    return r.valid() && storageBlob119("cyd-alert","case20",&r,sizeof(r));
  }
  void begin(){
    Preferences p;
    if(!p.begin("cyd-alert",true))return;
    Case20::Record r{};
    if(p.getBytesLength("case20")==sizeof(r) && p.getBytes("case20",&r,sizeof(r))==sizeof(r) && r.valid())
      profile=r.data;
    else if(!p.isKey("case20")){
      uint32_t n=p.getUInt("case19",15);
      if((n>>8)<=4 && (n&255)>=1 && (n&255)<=40){
        profile.mode=n>>8;profile.cap=n&255;
        if(profile.external())profile.flags=0; // keep the CYD19 scene until explicitly changed
      }
    }
    p.end();
  }
  bool blocked()const{
    if(currentTopAlertState() || batteryCritical())return true;
    for(int i=0;i<3;i++)if(channelMonitored(i) && channelUiState(i)==4)return true;
    return false;
  }
  String state()const{
    String s;s.reserve(490);
    s+=F("\"case19\":");s+=profile.legacy();
    s+=F(",\"case20\":\"");s+=encode(profile);s+=F("\",\"caseMinute\":");s+=minute;
    s+=F(",\"caseFault\":");s+=failed?F("true"):F("false");
    return s;
  }
  void reply(){
    webServer.sendHeader("Cache-Control","no-store");
    webServer.send(200,"application/json",String("{")+state()+"}");
  }
  void route(){
    webServer.on("/api/case",HTTP_GET,[this](){reply();});
    webServer.on("/api/case",HTTP_POST,[this](){
      if(!requireUiRequest())return;
      auto error=[](int code,const char* msg){webServer.send(code,"text/plain; charset=utf-8",msg);};
      const String action=webServer.arg("action");
      if(action=="stop"){test=0;reply();return;}
      if(otaStarted||otaSeen||otaRebootAt||onlineOtaWriting){error(409,"Идёт обновление");return;}
      if(webServer.arg("base")!=String(profile.legacy()) || webServer.arg("original")!=encode(profile)){
        error(409,"Подсветка изменилась. Обновите настройки.");return;
      }
      Case20::Profile next;
      if(!decode(webServer.arg("profile"),next) || webServer.arg("value")!=String(next.legacy())){
        error(400,"Проверьте параметры света");return;
      }
      if(action=="test" || action=="preview"){
        if(!next.external()){error(400,"Выберите семь светодиодов");return;}
        if(blocked()){error(409,"Проверка заблокирована при тревоге");return;}
        const String ev=webServer.arg("event"),zone=webServer.arg("zone");
        const int e=ev.toInt(),z=zone.toInt();
        if(ev!=String(e)||zone!=String(z)||e<0||e>=Case20::Count||z<0||z>2){
          error(400,"Выберите событие и канал");return;
        }
        trial=next;testEvent=e;testZone=z;test=action=="test"?1:2;start=millis();
      }else if(action=="save"){
        if(memcmp(&profile,&next,sizeof(next))){
          Case20::Record r{next.checksum(),next,{0,0}};
          if(!persist(r)){error(500,"Не удалось проверить запись подсветки");return;}
          profile=next;feedback=Case20::Saved;refresh=true;
        }
        test=0;
      }else{error(400,"Неизвестная команда");return;}
      reply();
    });
  }
  bool initTx(){
    if(active)return true;
    if(!rmtInit(Pin,RMT_TX_MODE,RMT_MEM_NUM_BLOCKS_1,10000000))return false;
    if(!rmtSetEOT(Pin,0)){rmtDeinit(Pin);return false;}
    active=true;sent=false;return true;
  }
  void show(const uint32_t colors[7],uint32_t now,bool wanted){
    if(!wanted&&!active)return;
    if(failed && now-lastRetry<1000U)return;
    lastRetry=now;
    if(!initTx()){failed=true;return;}
    if(sent && !rmtTransmitCompleted(Pin)){
      if(now-sentAt>100U)failed=true;
      return;
    }
    bool same=sent&&!memcmp(previous,colors,sizeof(previous));
    if(same && !wanted){
      if(rmtDeinit(Pin)){active=sent=failed=false;pinMode(Pin,OUTPUT);digitalWrite(Pin,LOW);}
      else failed=true;
      return;
    }
    if(same&&!failed&&now-sentAt<1000U)return;
    unsigned n=0;
    for(int i=0;i<7;i++){
      uint32_t c=colors[i];
      uint32_t grb=((c&0xff00)<<8)|((c>>8)&0xff00)|(c&255);
      for(uint32_t bit=0x800000;bit;bit>>=1){
        auto& sym=symbols[n++];
        sym.level0=1;sym.level1=0;
        sym.duration0=(grb&bit)?8:4;sym.duration1=12-sym.duration0;
      }
    }
    if(!rmtWriteAsync(Pin,symbols,n)){failed=true;return;}
    sent=true;failed=false;sentAt=now;memcpy(previous,colors,sizeof(previous));
  }
  static uint32_t color(uint8_t bits,int k){
    return (bits&1?k<<16:0)|(bits&2?k<<8:0)|(bits&4?k:0);
  }
  void frame(uint32_t now,int level,uint8_t light,bool fx,bool status,bool onlyAlerts,
             bool press,bool save,bool legacyTest){
    using namespace Case20;
    if(save)feedback=Saved;
    else if(press && feedback==None)feedback=Touch;
    if(now-last<33U)return;
    last=now;
    minute=tftMinute136(time(nullptr),tftNight.utcQuarter);
    if(!profile.external()&&!test&&!active){feedback=None;return;}
    Inputs in;
    for(int i=0;i<3;i++){
      in.state[i]=channelUiState(i);in.enabled[i]=channelMonitored(i);in.suspect[i]=smartFlags107[i]!=0;
    }
    in.mode=cfg.processMode;in.critical=batteryCritical();in.low=batteryLow();
    in.connected=homeWifiConnectedNow();in.configured=wifiStaConfigured;
    in.updating=otaStarted||onlineOtaWriting||otaRebootAt;
    in.minute=minute;in.idleMs=now-lastUiActivity;in.feedback=feedback;feedback=None;
    if(in.hazard()||level||in.updating||now-start>=(test==1?3150U:6000U))test=0;
    uint32_t out[7]={};
    if(refresh){engine=Engine{};engine.begun=true;engine.lastMode=in.mode;engine.wasOnline=in.connected;refresh=false;}
    if(profile.external()){
      engine.render(profile,in,now,out);
      if(!(profile.flags&Case20::Custom) || (legacyTest&&!in.hazard())){
        // CYD19 compatibility. Never paint a failed conversion as healthy.
        const int k=profile.cap*255/100;
        for(int i=0;i<7;i++){
          out[i]=color(light,k);
          const int ch=zone(i),s=in.state[ch];
          if(profile.mode==2 && !fx && status && (!onlyAlerts||level)){
            if(level==2)out[i]=s==3?color(light,k):0;
            else if(level)out[i]=(s==2||s==4||s==0)?color(light,k):0;
            else out[i]=s==1?color(2,k):s==5&&in.enabled[ch]?color(4,k/2):0;
          }else if(profile.mode==3&&!fx&&status&&!onlyAlerts&&!level){
            const int phase=(now/8+distance(i)*42)%256;
            const int b=k*(20+abs(128-phase))/148;
            out[i]=uint32_t(b<<8)|uint32_t(b/2+k/3);
          }
        }
      }
    }
    if(test){
      for(int i=0;i<7;i++){
        const uint32_t age=now-start;
        if(test==1)out[i]=age/450U==unsigned(i)?color(6,trial.cap*255/100):0;
        else if(trial.mode==2 && (testEvent==Warning||testEvent==Fault||testEvent==Alarm||
                testEvent==Unstable) && zone(i)!=testZone)out[i]=0;
        else out[i]=pixel(trial,testEvent,age,i,100,trial.mode==3&&testEvent<=Cool);
      }
    }
    if((test?trial:profile).flags&Reverse)for(int i=0;i<3;i++){
      uint32_t c=out[i];out[i]=out[6-i];out[6-i]=c;
    }
    show(out,now,test||profile.external());
  }
  void uploadTick(){
    if(test || (profile.external() && (profile.flags&Case20::Custom)))
      frame(millis(),currentTopAlertState(),0,false,true,false,false,false,false);
  }
  uint8_t onboard(uint8_t light,int level,uint32_t now)const{
    if(profile.mode==0)return light;
    if(!profile.external())return 0;
    if(failed || ((profile.flags&Case20::Custom)&&(profile.flags&Case20::Duplicate))){
      if(level==2||batteryCritical())return now%500<250?1:0;
      if(level==1 || blocked())return now%1000<350?3:0;
    }
    return 0;
  }
};
