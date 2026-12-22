#pragma once
#include <Adafruit_NeoPixel.h>

// Screen facing the viewer. DIN starts at the lower left. Never use GPIO27 here.
struct CaseLight {
  Adafruit_NeoPixel strip{7,22,NEO_GRB+NEO_KHZ800};
  uint16_t setting=15; // high byte: 0 onboard, 1 mirror, 2 zones, 3 wave, 4 off
  uint32_t last=0,start=0;
  bool testing=false,active=false;
  static bool valid(uint32_t n){return (n>>8)<=4 && (n&255)>=1 && (n&255)<=40;}
  void begin(){
    Preferences p;
    if(p.begin("cyd-alert",true)){
      uint32_t n=p.getUInt("case19",15);p.end();
      if(valid(n))setting=n;
    }
  }
  void route(){
    webServer.on("/api/case",HTTP_POST,[this](){
      if(!requireUiRequest())return;
      if(otaStarted||otaSeen||otaRebootAt||onlineOtaBusy){webServer.send(409,"text/plain","Идёт обновление");return;}
      String v=webServer.arg("value"),a=webServer.arg("action");
      uint32_t n=strtoul(v.c_str(),nullptr,10);
      if(v!=String(n)||!valid(n)||strip.numPixels()!=7){webServer.send(400,"text/plain","Проверьте параметры");return;}
      if(webServer.arg("base")!=String(setting)){webServer.send(409,"text/plain","Обновите настройки");return;}
      if(a=="test"){
        if(currentTopAlertState()){webServer.send(409,"text/plain","Проверка заблокирована при тревоге");return;}
        testing=true;start=millis();
      }else if(a=="save"){
        if(n!=setting){
          Preferences p;
          bool ok=p.begin("cyd-alert",false)&&p.putUInt("case19",n)==4;p.end();
          if(!ok){webServer.send(500,"text/plain","Ошибка записи");return;}
          setting=n;
        }
        testing=false;
      }else{webServer.send(400,"text/plain","Неизвестная команда");return;}
      webServer.send(200,"application/json",String("{\"case19\":")+setting+"}");
    });
  }
  static uint32_t color(uint8_t bits,int k){
    return Adafruit_NeoPixel::Color(bits&1?k:0,bits&2?k:0,bits&4?k:0);
  }
  void frame(uint32_t now,int level,uint8_t light,bool feedback,bool status,bool onlyAlerts){
    if(level||now-start>=3150)testing=false;
    int mode=setting>>8;
    bool wanted=testing||(mode>0&&mode<4);
    if(!wanted&&!active)return;
    if(now-last<33)return;
    last=now;
    if(!active){strip.begin();active=true;}
    if(!wanted){strip.clear();strip.show();active=false;return;}
    uint8_t states[3]={channelEventState(0),channelEventState(1),channelEventState(2)};
    int k=testing?24:max(1,(setting&255)*255/100);
    bool changed=false;
    for(int i=0;i<7;i++){
      uint32_t c=color(light,k);
      int ch=i<2?0:i<5?1:2;
      if(testing)c=(now-start)/450==i?color(6,k):0;
      else if(mode==2&&!feedback&&status&&(!onlyAlerts||level)){
        int s=states[ch];
        if(level==2)c=s==3?color(light,k):0;
        else if(level)c=(s==2||s==4||s==0)?color(light,k):0;
        else c=s==1?color(2,k):s==5&&channelMonitored(ch)?color(4,k/2):0;
      }else if(mode==3&&!feedback&&status&&!onlyAlerts&&!level){
        int p=(now/8+abs(i-3)*42)%256;
        int b=k*(20+abs(128-p))/148;
        c=Adafruit_NeoPixel::Color(0,b,b/2+k/3);
      }
      if(strip.getPixelColor(i)!=c){strip.setPixelColor(i,c);changed=true;}
    }
    if(changed||testing||now%1000<33)strip.show();
  }
};
