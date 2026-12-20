#pragma once
#include <driver/dac_cosine.h>
// Bits 0 and 1 retain the CYD4 RGB and alarm choices.
struct CydSignals {
  enum : uint8_t { STATUS=1, ALARM=2, CLICK=4, SAVED=8, WARN=16, FLASH=32, SUCCESS=64, EVENTS=128 };
  uint8_t flags=STATUS|CLICK|SAVED|FLASH|SUCCESS, previous=255,mask=255;
  uint8_t palette=0,preview=0;
  // Each event uses 3 bits for the melody and 2 bits for DAC attenuation.
  uint8_t sounds[4]={0,1,2,3};
  uint16_t frequency=0;
  uint8_t gain=0;
  int edit=-1;
  uint8_t draft=0;
  uint32_t editBase=0;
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
      palette=(stored>>10)&3;
      if(palette>2)palette=0;
      const uint8_t oldRhythm=(stored>>8)&3;
      if(oldRhythm==1)sounds[1]=4;
      if(oldRhythm==2)sounds[1]=5;
      apply(p.getUInt("signals10",config()));
      p.end();
    }
    configure(1100,0);
  }
  static uint8_t soundAt(uint32_t value,int i){
    return (value>>(10+5*i))&31;
  }
  void apply(uint32_t value){
    flags=uint8_t(value);
    palette=(value>>8)&3;
    for(int i=0;i<4;i++)sounds[i]=soundAt(value,i);
  }
  uint32_t config() const {
    uint32_t value=flags | (uint32_t(palette)<<8);
    for(int i=0;i<4;i++)value|=uint32_t(sounds[i])<<(10+5*i);
    return value;
  }
  bool store(uint32_t next){
    if(next==config())return true;
    Preferences prefs;
    if(!prefs.begin("cyd-alert",false))return false;
    bool ok=prefs.putUInt("signals10",next)==sizeof(next);
    prefs.end();
    if(ok)apply(next);
    return ok;
  }
  bool configure(uint16_t hz,uint8_t volume){
    if(audio && frequency==hz && gain==volume)return true;
    if(audio){
      if(dac_cosine_del_channel(audio)!=ESP_OK)return false;
      audio=nullptr;
    }
    dac_cosine_config_t c={};
    c.chan_id=DAC_CHAN_1;
    c.freq_hz=hz;
    c.atten=static_cast<dac_cosine_atten_t>(3-volume);
    if(dac_cosine_new_channel(&c,&audio)!=ESP_OK){audio=nullptr;return false;}
    frequency=hz;
    gain=volume;
    return true;
  }
  void output(uint16_t hz,uint8_t volume){
    if(sounding && (frequency!=hz || gain!=volume)){
      if(dac_cosine_stop(audio)!=ESP_OK)return;
      sounding=false;
    }
    if(hz && !sounding && configure(hz,volume)){
      sounding=dac_cosine_start(audio)==ESP_OK;
    }
  }
  static uint16_t note(uint8_t pattern,uint32_t age){
    // Start time and duration in ms, frequency in Hz. Zero duration ends the phrase.
    struct Note {uint16_t start,duration,hz;};
    static const Note tunes[8][4]={
      {{0,28,1250}},
      {{0,70,784},{95,115,1175}},
      {{0,110,988},{205,110,988}},
      {{0,155,1320},{175,155,740},{350,155,1320},{525,155,740}},
      {{0,220,660}},
      {{0,60,1047},{120,60,1047},{240,60,1047}},
      {{0,85,1319},{120,110,988},{260,160,659}},
      {{0,80,659},{105,80,831},{210,80,988},{315,180,1319}}
    };
    for(const auto& n:tunes[pattern&7]){
      if(!n.duration || age<n.start)break;
      if(age<n.start+n.duration)return n.hz;
    }
    return 0;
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
      if(value!=String(next) || next>=0x40000000UL || ((next>>8)&3)>2){
        webServer.send(400,"text/plain; charset=utf-8","Проверьте параметры");
        return;
      }
      if(action=="save"){
        if(webServer.arg("base")!=String(config())){
          webServer.send(409,"text/plain; charset=utf-8","Настройки изменились. Нажмите «Обновить».");
          return;
        }
        if(!store(next)){
          webServer.send(500,"text/plain; charset=utf-8","Ошибка записи настроек");
          return;
        }
        if(page==PAGE_SIGNALS && !screenBlanked && edit<0)draw();
        saved();
      }else if(action=="sound" || action=="light"){
        if(currentTopAlertState()!=0 || (action=="sound" && !audio)){
          webServer.send(409,"text/plain; charset=utf-8","Проверка недоступна. Проверьте тревоги и состояние звука.");
          return;
        }
        String index=webServer.arg("event");
        if(action=="sound" && (index.length()!=1 || index[0]<'0' || index[0]>'3')){
          webServer.send(400,"text/plain; charset=utf-8","Выберите событие");
          return;
        }
        preview=action=="sound"?soundAt(next,index[0]-'0'):((next>>8)&3);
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
    if(!level && effect==TEST_RGB)light=preview==3?(1U<<(age/500)):flashColor(preview);
    if(!level && effect==PRESS && (flags&FLASH) && age<85)light=flashColor(palette);
    if(!level && effect==ACCEPT && (flags&SUCCESS) && age<270)light=(age<100||age>=170)?2:0;
    rgb(light);
    uint8_t sound=0;
    uint16_t hz=0;
    if(level==2){
      sound=sounds[3];
      if(flags&ALARM)hz=note(sound,t%3000);
    }else if(level==1 && (flags&WARN) && t%30000<680){
      sound=sounds[2];
      hz=note(sound,t%30000);
    }else if(effect==TEST_SOUND && !level){
      sound=preview;
      hz=note(sound,age);
    }else if(effect==PRESS && (flags&CLICK)){
      sound=sounds[0];
      hz=note(sound,age);
    }else if(effect==ACCEPT && (flags&SAVED)){
      sound=sounds[1];
      hz=note(sound,age);
    }
    output(hz,sound>>3);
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
    if(!ledTab)uiLabel(226,y+20,24,">",uiAccent(),bg);
    bool on=flags&bitFor(i);
    tft.fillRoundRect(257,y+5,44,20,10,on?uiAccent():uiBorder());
    tft.fillCircle(on?291:267,y+15,7,on?uiBg():uiText());
  }
  void drawEditor(){
    const char* names[]={"Щелчок","Подъём","Два сигнала","Сирена","Гудок","Три сигнала","Спуск","Аккорд"};
    const char* titles[]={"КАСАНИЕ","СОХРАНЕНИЕ","ПОРОГ ИЛИ СБОЙ","АВАРИЯ"};
    drawScreenHeader(titles[edit]);
    tft.fillRoundRect(8,45,304,42,6,uiPanel());
    uiLabel(20,72,25,"<",uiAccent(),uiPanel());
    uiLabel(80,72,178,names[draft&7],uiText(),uiPanel());
    uiLabel(284,72,22,">",uiAccent(),uiPanel());
    uiLabel(12,111,290,"Громкость",uiText(),uiBg());
    for(int k=0;k<4;k++){
      bool on=k<=(draft>>3);
      tft.fillRoundRect(8+77*k,119,73,36,5,on?uiAccent():uiPanel());
      char n[2]={char('1'+k),0};
      uiLabel(38+77*k,143,18,n,on?uiBg():uiText(),on?uiAccent():uiPanel());
    }
    for(int k=0;k<2;k++){
      tft.fillRoundRect(8+154*k,176,150,50,6,uiSelected());
      uiLabel(18+154*k,206,132,k?"Сохранить":"Слушать",uiText(),uiSelected());
    }
  }
  void editTap(int x,int y){
    if(y<37){edit=-1;draw();return;}
    if(x<8||x>=312)return;
    if(y>=45&&y<87){
      draft=(draft&24)|((draft+(x<160?7:1))&7);
    }else if(y>=119&&y<155){
      draft=(draft&7)|(((x-8)/77)<<3);
    }else if(y>=176&&y<226){
      if(x<160){
        if(currentTopAlertState()){uiLabel(10,171,300,"Тест заблокирован",uiText(),uiBg());return;}
        preview=draft;pending=TEST_SOUND;
        return;
      }
      if(editBase!=config()){
        edit=-1;draw();drawScreenFooter("Изменено. Откройте снова");return;
      }
      const unsigned shift=10+5*edit;
      if(!store((config()&~(31UL<<shift))|(uint32_t(draft)<<shift))){
        uiLabel(10,171,300,"Ошибка записи",uiText(),uiBg());return;
      }
      edit=-1;draw();saved();return;
    }else return;
    drawEditor();
  }
  void draw(){
    if(edit>=0){drawEditor();return;}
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
    if(edit>=0){editTap(x,y);return;}
    if(y<37){press();page=PAGE_MENU;drawMenu();return;}
    if(x<8||x>=312)return;
    if(y>=39&&y<72){ledTab=x>=160;press();draw();return;}
    if(y>=206){
      if(currentTopAlertState()!=0){drawScreenFooter("Тревога. Тест заблокирован");return;}
      preview=ledTab?3:sounds[1];
      pending=ledTab?TEST_RGB:TEST_SOUND;testButton();return;
    }
    if(y<76||y>=204||(!ledTab&&!audio))return;
    int i=(y-76)/32;
    if(!ledTab && x<250){
      edit=i;draft=sounds[i];editBase=config();drawEditor();return;
    }
    if(store(config()^bitFor(i))){row(i);testButton();saved();return;}
    drawScreenFooter("Ошибка записи");
  }
};
static CydSignals cydSignals;
