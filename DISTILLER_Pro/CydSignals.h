#pragma once
#include <driver/dac_cosine.h>
// Bits 0 and 1 retain the CYD4 RGB and alarm choices.
struct CydSignals {
  enum : uint8_t { STATUS=1, ALARM=2, CLICK=4, SAVED=8, WARN=16, FLASH=32, SUCCESS=64, EVENTS=128 };
  uint8_t flags=STATUS|CLICK|SAVED|FLASH|SUCCESS, previous=255,mask=255;
  uint8_t rhythm=0,palette=0,preview=0;
  bool sounding=false,ledTab=false;
  enum Effect { NONE, PRESS, ACCEPT, TEST_SOUND, TEST_RGB };
  Effect effect=NONE,pending=NONE;
  uint32_t epoch=0,stamp=0;
  dac_cosine_handle_t audio=nullptr;
  void rgb(uint8_t value){
    if(value==mask)return;
    mask=value;
    digitalWrite(4,!(value&1));digitalWrite(16,!(value&2));digitalWrite(17,!(value&4));
  }
  void begin(){
    for(int pin:{4,16,17}){pinMode(pin,OUTPUT);digitalWrite(pin,HIGH);}
    Preferences p;
    if(p.begin("cyd-alert",true)){
      uint8_t old=p.getUChar("mode",1);
      flags=p.getUChar("phone",(old&3)|CLICK|SAVED|FLASH|SUCCESS);
      // CYD8 stored the switches alone. Commit all new settings in one NVS entry.
      const uint32_t stored=p.getUInt("signals9",flags);
      flags=uint8_t(stored);
      rhythm=(stored>>8)&3;
      palette=(stored>>10)&3;
      if(rhythm>2)rhythm=0;
      if(palette>2)palette=0;
      p.end();
    }
    dac_cosine_config_t c={};
    c.chan_id=DAC_CHAN_1;c.freq_hz=1100;c.atten=DAC_COSINE_ATTEN_DB_18;
    if(dac_cosine_new_channel(&c,&audio)!=ESP_OK)audio=nullptr;
  }
  uint32_t config() const {
    return flags | (uint32_t(rhythm)<<8) | (uint32_t(palette)<<10);
  }
  bool store(uint8_t switches,uint8_t sound,uint8_t color){
    const uint32_t next=switches | (uint32_t(sound)<<8) | (uint32_t(color)<<10);
    if(next==config())return true;
    Preferences prefs;
    if(!prefs.begin("cyd-alert",false))return false;
    bool ok=prefs.putUInt("signals9",next)==sizeof(next);
    prefs.end();
    if(ok){flags=switches;rhythm=sound;palette=color;}
    return ok;
  }
  static bool pulse(uint8_t pattern,uint32_t age){
    if(pattern==1)return age<125;
    if(pattern==2)return age<330 && age%120<55;
    return age<48 || (age>=106 && age<166);
  }
  static uint8_t flashColor(uint8_t color){
    return color==1?5:color==2?7:6;
  }
  void sendState(){
    String state=String("{\"config\":")+config()+",\"audio\":"+(audio?"true":"false")+"}";
    webServer.sendHeader("Cache-Control","no-store");
    webServer.send(200,"application/json",state);
  }
  void routes(){
    webServer.on("/api/signals",HTTP_GET,[this](){sendState();});
    webServer.on("/api/signals",HTTP_POST,[this](){
      if(!requireUiRequest())return;
      if(otaStarted || otaSeen || otaRebootAt || onlineOtaBusy){
        webServer.send(409,"text/plain; charset=utf-8","Идёт обновление");
        return;
      }
      String action=webServer.arg("action");
      String value=webServer.arg("value");
      const uint32_t next=value.toInt();
      if(value!=String(next) || next>4095 || ((next>>8)&3)>2 || (next>>10)>2){
        webServer.send(400,"text/plain; charset=utf-8","Проверьте параметры");
        return;
      }
      if(action=="save"){
        if(webServer.arg("base")!=String(config())){
          webServer.send(409,"text/plain; charset=utf-8","Настройки изменились. Нажмите «Обновить».");
          return;
        }
        if(!store(uint8_t(next),(next>>8)&3,next>>10)){
          webServer.send(500,"text/plain; charset=utf-8","Ошибка записи настроек");
          return;
        }
        if(page==PAGE_SIGNALS && !screenBlanked)draw();
        saved();
      }else if(action=="sound" || action=="light"){
        if(currentTopAlertState()!=0 || (action=="sound" && !audio)){
          webServer.send(409,"text/plain; charset=utf-8","Проверка недоступна. Проверьте тревоги и состояние звука.");
          return;
        }
        preview=action=="sound"?((next>>8)&3):(next>>10);
        pending=action=="sound"?TEST_SOUND:TEST_RGB;
      }else{
        webServer.send(400,"text/plain; charset=utf-8","Неизвестная команда");
        return;
      }
      sendState();
    });
  }
  void press(){if(pending==NONE)pending=PRESS;}
  void saved(){pending=ACCEPT;}
  void tick(){
    uint32_t now=millis();
    int level=currentTopAlertState();
    if(previous!=level){epoch=now;previous=level;}
    if(pending!=NONE){effect=pending;stamp=now;pending=NONE;}
    uint32_t age=now-stamp,t=now-epoch;
    if(age>=1500||level==2)effect=NONE;
    bool valid=false;
    for(int i=0;i<3;i++)if(channelUiState(i)==1)valid=true;
    uint8_t light=level==2?(t%500<250?1:0):level==1?(t%2000<550?3:0):
      (flags&EVENTS)?0:valid?2:4;
    if(!(flags&STATUS))light=0;
    bool play=level==2?(flags&ALARM)&&t%3000<220:level==1&&(flags&WARN)&&t%30000<100;
    if(level!=2){
      if(effect==TEST_RGB && !level)light=preview==3?(1U<<(age/500)):flashColor(preview);
      else if(!level||!(flags&STATUS)){
        if(effect==PRESS&&(flags&FLASH)&&age<85)light=flashColor(palette);
        if(effect==ACCEPT&&(flags&SUCCESS)&&age<270)light=(age<100||age>=170)?2:0;
      }
      if(effect==PRESS&&(flags&CLICK)&&age<(rhythm==1?60:28))play=true;
      if(effect==ACCEPT&&(flags&SAVED)&&pulse(rhythm,age))play=true;
      if(effect==TEST_SOUND && !level && pulse(preview,age))play=true;
    }
    rgb(light);
    if(audio&&play!=sounding){
      esp_err_t result=play?dac_cosine_start(audio):dac_cosine_stop(audio);
      if(result==ESP_OK)sounding=play;
    }
  }
  uint8_t bitFor(int i){
    static const uint8_t bits[2][4]={{CLICK,SAVED,WARN,ALARM},{STATUS,EVENTS,FLASH,SUCCESS}};
    return bits[ledTab][i];
  }
  void row(int i){
    const char* sound[]={"Касание","Сохранение","Порог или сбой","Авария температуры"};
    const char* led[]={"Индикация статуса","Скрыть норму и ожидание","Вспышка при касании","Сохранение"};
    int y=76+i*32;
    uint16_t bg=uiPanel();
    tft.fillRoundRect(8,y,304,30,6,bg);
    if(effectiveTftTheme()==1)tft.drawRoundRect(8,y,304,30,6,uiBorder());
    uiLabel(19,y+20,232,ledTab?led[i]:sound[i],uiText(),bg);
    bool on=flags&bitFor(i);
    tft.fillRoundRect(257,y+5,44,20,10,on?uiAccent():uiBorder());
    tft.fillCircle(on?291:267,y+15,7,on?uiBg():uiText());
  }
  void draw(){
    drawScreenHeader("СИГНАЛЫ");
    for(int i=0;i<2;i++){
      uint16_t bg=i==ledTab?uiSelected():uiPanel();
      tft.fillRoundRect(8+154*i,39,150,33,7,bg);
      uiLabel(48+154*i,61,108,i?"СВЕТ":"ЗВУК",i==ledTab?uiAccent():uiText(),bg);
      if(i==ledTab)tft.drawFastHLine(30+i*154,70,105,uiAccent());
    }
    for(int i=0;i<4;i++)row(i);
    testButton();
  }
  void testButton(){
    tft.fillRoundRect(8,206,304,32,7,uiSelected());
    uiLabel(23,227,280,ledTab?"Проверить RGB":audio?"Проверить звук":"Звук недоступен",uiText(),uiSelected());
  }
  void tap(int x,int y){
    lastUiActivity=millis();screenAutoDim=false;
    if(y<37){press();page=PAGE_MENU;drawMenu();return;}
    if(x<8||x>=312)return;
    if(y>=39&&y<72){ledTab=x>=160;press();draw();return;}
    if(y>=206){
      if(currentTopAlertState()!=0){drawScreenFooter("Тревога. Тест заблокирован");return;}
      preview=ledTab?3:rhythm;
      pending=ledTab?TEST_RGB:TEST_SOUND;testButton();return;
    }
    if(y<76||y>=204||(!ledTab&&!audio))return;
    int i=(y-76)/32;
    uint8_t next=flags^bitFor(i);
    if(store(next,rhythm,palette)){row(i);testButton();saved();return;}
    drawScreenFooter("Ошибка записи");
  }
};
static CydSignals cydSignals;
