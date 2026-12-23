#pragma once
#include <driver/dac_continuous.h>
#include "CydPcm.h"
#include "CydPcmDecoder.h"
// Bits 0 and 1 retain the CYD4 RGB and alarm choices.
#include "CaseLight.h"
struct CydSignals {
  CaseLight enclosure;
  enum : uint8_t { STATUS=1, ALARM=2, CLICK=4, SAVED=8, WARN=16, FLASH=32, SUCCESS=64, EVENTS=128 };
  uint8_t flags=STATUS|CLICK|SAVED|FLASH|SUCCESS, previous=255,mask=255;
  uint8_t palette=0;
  uint16_t preview=0;
  // Each event uses 3 bits for the melody and 7 bits for volume (0..100).
  uint16_t sounds[4]={176,177,178,179};
  uint8_t idleMode=1;
  static constexpr int SILENCE=900, SLEEP_DAC=2, NEUTRAL=52;
  TaskHandle_t player=nullptr;
  // Low four bits extend melody indexes. Remaining fields define repeats and RGB.
  uint32_t options=2U<<7, editOptions=0, testOptions=0;
  uint8_t testPalette=0, plays=0;
  bool upper=false;
  struct Stored {uint64_t base; uint32_t extra, marker;};
  uint32_t lastAlert=0;
  bool alertPlaying=false;
  int edit=-1;
  uint16_t draft=0;
  uint64_t editBase=0;
  bool ledTab=false;
  enum Effect { NONE, PRESS, ACCEPT, TEST_SOUND, TEST_RGB };
  Effect effect=NONE,pending=NONE;
  uint32_t epoch=0,stamp=0;
  dac_continuous_handle_t audio=nullptr;
  // Written by the audio task, sampled by the HTTP handler.
  enum AudioStatus : uint8_t { WAITING, READY, DAC_ERROR, TASK_ERROR, WRITE_ERROR };
  std::atomic<uint8_t> audioStatus{WAITING};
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
      if(oldRhythm==1)sounds[1]=180;
      if(oldRhythm==2)sounds[1]=181;
      if(p.isKey("signals10")){
        const uint32_t v=p.getUInt("signals10",0);
        const int percent[]={22,39,63,100};
        flags=uint8_t(v);
        palette=(v>>8)&3;
        for(int i=0;i<4;i++){
          int oldChoice=(v>>(10+5*i))&31;
          sounds[i]=(oldChoice&7)|(percent[oldChoice>>3]<<3);
        }
      }
      uint64_t saved=p.getULong64("signals12",config());
      if(validConfig(saved))apply(saved);
      Stored v{};
      if(p.getBytesLength("signals16")==sizeof(v) &&
         p.getBytes("signals16",&v,sizeof(v))==sizeof(v) &&
         v.marker==0x43594416 && validConfig(v.base) && validOptions(v.extra)){
        apply(v.base);
        options=v.extra;
      }
      p.end();
    }
    enclosure.begin();
    startAudio();
  }
  static uint16_t soundAt(uint64_t value,int i){
    return (value>>(10+10*i))&1023;
  }
  static bool validConfig(uint64_t v){
    if((v>>50)>2 || ((v>>8)&3)>2)return false;
    for(int i=0;i<4;i++)if(soundAt(v,i)>807)return false;
    return true;
  }
  void apply(uint64_t value){
    idleMode=value>>50;
    flags=uint8_t(value);
    palette=(value>>8)&3;
    for(int i=0;i<4;i++)sounds[i]=soundAt(value,i);
  }
  uint64_t config() const {
    uint64_t value=(uint64_t(idleMode)<<50) | flags | (uint32_t(palette)<<8);
    for(int i=0;i<4;i++)value|=uint64_t(sounds[i])<<(10+10*i);
    return value;
  }
  static bool validOptions(uint32_t x){
    return (x>>29)==0 && ((x>>16)&7)<7 && ((x>>19)&7)<7 && ((x>>22)&7)<7;
  }
  bool store(uint64_t next){return store(next,options);}
  bool store(uint64_t next,uint32_t extra){
    if(next==config() && extra==options)return true;
    Preferences prefs;
    if(!prefs.begin("cyd-alert",false))return false;
    Stored v{next,extra,0x43594416};
    bool ok=prefs.putBytes("signals16",&v,sizeof(v))==sizeof(v);
    prefs.end();
    if(ok){
      bool changed=idleMode!=(next>>50);
      apply(next);
      options=extra;
      if(changed && !currentTopAlertState())play(-1);
    }
    return ok;
  }
  static void quiet(){
    gpio_reset_pin(GPIO_NUM_26);
    gpio_set_level(GPIO_NUM_26,0);
    gpio_set_direction(GPIO_NUM_26,GPIO_MODE_OUTPUT);
  }
  void startAudio(){
    quiet();
    if(idleMode!=SLEEP_DAC && !openDac())return;
    if(xTaskCreate(worker,"cydAudio",4608,this,3,&player)==pdPASS){
      play(-1);
      return;
    }
    closeDac();
    audioStatus=TASK_ERROR;
  }
  void closeDac(){
    if(!audio)return;
    if(audioStatus==READY)audioStatus=WAITING;
    dac_continuous_disable(audio);
    dac_continuous_del_channels(audio);
    audio=nullptr;
    quiet();
  }
  bool openDac(){
    dac_continuous_config_t c={};
    c.chan_mask=DAC_CHANNEL_MASK_CH1;
    c.desc_num=8;
    c.buf_size=2048;
    c.freq_hz=352800;
    if(dac_continuous_new_channels(&c,&audio)==ESP_OK){
      if(dac_continuous_enable(audio)==ESP_OK){audioStatus=READY;return true;}
      dac_continuous_del_channels(audio);
    }
    audio=nullptr;
    audioStatus=DAC_ERROR;
    quiet();
    return false;
  }
  void play(int choice){
    int bank=choice>=1024?8192:0;
    if(bank)choice-=1024;
    if(player)xTaskNotify(player,bank|4096|(idleMode<<10)|(choice<8?0:choice+1),eSetValueWithOverwrite);
  }
  bool writeBlock(uint8_t *block){
    size_t written=0;
    bool ok=dac_continuous_write(audio,block,1024,&written,100)==ESP_OK && written==1024;
    if(!ok)audioStatus=WRITE_ERROR;
    return ok;
  }
  // DAC codes in Q16. Second-order error feedback moves rounding noise
  // above the audio band. Do not recirculate residuals through silence.
  struct Shaper {
    int e1=0,e2=0;
    uint8_t sample(int x){
      if((x&65535)==0){e1=e2=0;return x>>16;}
      // Limit code excursions across nonuniform DAC steps.
      int v=x+e1+((e1-e2)>>1);
      if(x<65536)v=x+e1; // avoid negative codes at the lower rail
      int q=(v+32768)>>16;
      e2=e1;
      e1=v-q*65536;
      return uint8_t(q);
    }
  };
  bool ramp(uint8_t *block,int from,int to){
    if(from==to)return true;
    Shaper filter;
    // Smoothstep, 8192 samples plus an exact final value.
    for(int j=0;j<8;j++){
      for(int i=0;i<1024;i++){
        int n=j*1024+i+1;
        int curve=int((int64_t(n)*n*(24576-2*n))>>23);
        block[i]=filter.sample(from+int((int64_t(to-from)*curve)>>16));
      }
      if(!writeBlock(block))return false;
    }
    return true;
  }
  static int baseCode(int gain){
    // Leave headroom for interpolation and noise shaping below the peak.
    // Use a lower DC offset for smaller signals.
    if(gain<=550)return 4;
    if(gain<=1450)return 9;
    if(gain<=3000)return 17;
    if(gain<=6500)return 32;
    return NEUTRAL;
  }
  static void worker(void *arg){
    auto &self=*static_cast<CydSignals*>(arg);
    uint8_t block[1024];
    int idle=0,mode=0;
    uint32_t cmd=0;
    for(;;){
      // Wait well beyond the DMA queue (24 ms) before handing GPIO26
      // back to the digital driver. Reuse the DAC for closely spaced taps.
      if(!cmd){
        TickType_t wait=(mode==SLEEP_DAC && self.audio)?pdMS_TO_TICKS(1500):portMAX_DELAY;
        if(xTaskNotifyWait(0,UINT32_MAX,&cmd,wait)!=pdTRUE){
          self.closeDac();
          idle=0;
          continue;
        }
      }
      mode=(cmd>>10)&3;
      int bank=(cmd&8192)?8:0;
      int choice=int(cmd&1023)-1;
      cmd=0;
      if(!self.audio){
        if(choice<0 && mode==SLEEP_DAC)continue;
        if(!self.openDac())continue;
      }
      const int target=mode?0:NEUTRAL*65536;
      if(idle!=target && self.ramp(block,idle,target))idle=target;
      if(choice<0)continue;
      const bool testing=choice>=SILENCE;
      int percent=testing?choice-SILENCE:choice>>3;
      const int gain=percent*percent+25-(percent+3)/4;
      const int code=percent==0?(idle>>16):mode?baseCode(gain):NEUTRAL;
      const int bias=code*65536;
      if(testing){
        bool ready=self.ramp(block,idle,bias);
        memset(block,code,sizeof(block));
        for(int i=0;ready && i<689;i++){
          if(!self.writeBlock(block)||xTaskNotifyWait(0,UINT32_MAX,&cmd,0)==pdTRUE)break;
        }
        self.ramp(block,bias,idle);
        continue;
      }
      const auto &p=phrases[bank+(choice&7)];
      Shaper filter;
      int last=bias;
      bool ok=self.ramp(block,idle,bias);
      CydPcmDecoder pcm(p.data);
      auto point=[&](size_t i)->int{
        if(i>=p.length)return 0;
        int v=pcm.next()*gain/125;
        // Ease the first 5.8 ms, including percussive sounds.
        if(i>=64)return v;
        int n=int(i);
        return int((int64_t(v)*n*n*(192-2*n))>>18);
      };
      int a=0,b=0,c=point(0),d=point(1);
      for(size_t offset=0;ok && offset<p.length;offset+=32){
        // Cubic interpolation at 4x, then 8 linear steps per segment.
        for(int i=0;i<32;i++){
          int u=c-a, v=2*a-5*b+4*c-d, w=3*(b-c)+d-a;
          for(int k=1;k<=4;k++){
            int next=bias+b+((k*(16*u+k*(4*v+k*w)))>>7);
            for(int t=1;t<=8;t++){
              int x=last+(((next-last)*t)>>3);
              block[32*i+8*(k-1)+t-1]=filter.sample(x);
            }
            last=next;
          }
          a=b;b=c;c=d;d=point(offset+i+2);
        }
        ok=self.writeBlock(block);
        if(xTaskNotifyWait(0,UINT32_MAX,&cmd,0)==pdTRUE)break;
      }
      // Keep the same DAC channel and voltage at both ends of a phrase.
      // The driver holds the last sample until the next write.
      self.ramp(block,last,idle);
      memset(block,idle>>16,sizeof(block));
      self.writeBlock(block);
    }
  }
  static uint8_t flashColor(uint8_t color){
    return color==1?5:color==2?7:6;
  }
  static int chosen(int i,uint16_t sound,uint32_t extra){
    return sound+(((extra>>i)&1)*1024);
  }
  static uint8_t colorCode(int i){
    static const uint8_t colors[]={2,4,6,5,7,3,1};
    return colors[i%7];
  }
  // 0 waiting, 1 normal, 2 warning, 3 alarm, 4 touch, 5 save.
  static uint8_t lamp(int event,uint32_t ms,uint32_t x,uint8_t pal){
    int mode=(x>>(event<2?10:event==2?12:event==3?14:event==4?25:27))&3;
    if(event<2){
      int shift=event?16:19;
      int index=(x>>shift)&7;
      int color=colorCode(event?index:(index==0?1:index==1?0:index));
      if(mode==0)return color;
      if(mode==1)return ms%3000<130?color:0;
      if(mode==2)return ms%2200<100 || (ms%2200>=230 && ms%2200<330)?color:0;
      return ms%1800<900?color:0;
    }
    if(event<4){
      int color=event==3?1:3;
      int time=ms%(event==3?1000:2000);
      if(mode==0)return (event==3?time%500<250:time<550)?color:0;
      if(mode==1)return color;
      if(mode==2)return time<125 || (time>=250 && time<375)?color:0;
      return time<160?color:0;
    }
    int color=event==4?flashColor(pal):colorCode((x>>22)&7);
    if(mode==0)return event==4?(ms<85?color:0):(ms<100 || (ms>=170 && ms<270)?color:0);
    if(mode==1)return ms<310?color:0;
    if(mode==2)return ms<450 && ms%150<75?color:0;
    return ms<450?(ms<150?6:ms<300?5:7):0;
  }
  static bool due(int mode,int times,uint32_t elapsed){
    if(mode==0)return false;
    if(mode==1 || mode==2)return times<=mode && elapsed>=5000;
    return elapsed>=(mode==3?3000:mode==4?15000:mode==5?30000:mode==6?60000:300000);
  }
  void sendState(){
    String state=String("{")+enclosure.state()+",\"config\":"+String(config())+",\"options\":"+String(options)+",\"audio\":"+(player?"true":"false")+",\"audioStatus\":"+String(audioStatus.load())+"}";
    webServer.sendHeader("Cache-Control","no-store");
    webServer.send(200,"application/json",state);
  }
  void routes(){
    enclosure.route();
    webServer.on("/api/signals",HTTP_GET,[this](){sendState();});
    webServer.on("/api/signals",HTTP_POST,[this](){
      if(!requireUiRequest())return;
      if(otaStarted || otaSeen || otaRebootAt || onlineOtaBusy){
        webServer.send(409,"text/plain; charset=utf-8","Идёт обновление");
        return;
      }
      String action=webServer.arg("action");
      String value=webServer.arg("value");
      const uint64_t next=strtoull(value.c_str(),nullptr,10);
      if(value!=String(next) || !validConfig(next)){
        webServer.send(400,"text/plain; charset=utf-8","Проверьте параметры");
        return;
      }
      String raw=webServer.arg("options");
      uint32_t extra=strtoul(raw.c_str(),nullptr,10);
      if(raw!=String(extra)||!validOptions(extra)){
        webServer.send(400,"text/plain; charset=utf-8","Обновите страницу и проверьте параметры");return;
      }
      if(action=="save"){
        if(webServer.arg("base")!=String(config()) || webServer.arg("before")!=String(options)){
          webServer.send(409,"text/plain; charset=utf-8","Настройки изменились. Нажмите «Обновить».");
          return;
        }
        if(!store(next,extra)){
          webServer.send(500,"text/plain; charset=utf-8","Ошибка записи настроек");
          return;
        }
        enclosure.feedback=Case20::Saved;
        if(page==PAGE_SIGNALS && !screenBlanked && edit<0)draw();
      }else if(action=="sound" || action=="light" || action=="silence"){
        if(currentTopAlertState()!=0 || (action!="light" && !player)){
          webServer.send(409,"text/plain; charset=utf-8","Проверка недоступна. Проверьте тревоги и состояние звука.");
          return;
        }
        String index=webServer.arg("event");
        if(index.length()!=1 || index[0]<'0' || index[0]>(action=="light"?'5':'3')){
          webServer.send(400,"text/plain; charset=utf-8","Выберите событие");
          return;
        }
        if(action=="light"){
          preview=index[0]-'0';
          testOptions=extra;
          testPalette=(next>>8)&3;
        }
        else{
          preview=soundAt(next,index[0]-'0');
          if(action=="silence")preview=SILENCE+(preview>>3);
          else preview=chosen(index[0]-'0',preview,extra);
        }
        pending=action=="light"?TEST_RGB:TEST_SOUND;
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
    bool changed=previous!=level,requested=pending!=NONE;
    if(changed){epoch=now;previous=level;}
    if(pending!=NONE){effect=pending;stamp=now;pending=NONE;}
    uint32_t age=now-stamp,t=now-epoch;
    if(age>=3200||level!=0)effect=NONE;
    bool valid=false;
    for(int i=0;i<3;i++)if(channelUiState(i)==1)valid=true;
    uint8_t light=0;
    if((flags&STATUS) && (level || !(flags&EVENTS)))
      light=lamp(level?level+1:valid?1:0,t,options,palette);
    if(effect==TEST_RGB)light=preview==6?(age<1500?1U<<(age/500):0):lamp(preview,age, testOptions,testPalette);
    if(effect==PRESS && (flags&FLASH) && age<(((options>>25)&3)?450:85))light=lamp(4,age,options,palette);
    if(effect==ACCEPT && (flags&SUCCESS) && age<(((options>>27)&3)?450:270))light=lamp(5,age,options,palette);
    rgb(enclosure.onboard(light,level,now));
    const bool fx=effect==TEST_RGB||(effect==PRESS&&(flags&FLASH)&&age<(((options>>25)&3)?450:85))||
      (effect==ACCEPT&&(flags&SUCCESS)&&age<(((options>>27)&3)?450:270));
    enclosure.frame(now,level,light,fx,flags&STATUS,flags&EVENTS,requested&&effect==PRESS,requested&&effect==ACCEPT,effect==TEST_RGB);
    bool enabled=level==2?(flags&ALARM):level==1&&(flags&WARN);
    if(enabled){
      int mode=(options>>(level==2?7:4))&7;
      if(changed || !alertPlaying || due(mode,plays,now-lastAlert)){
        if(changed || !alertPlaying)plays=0;
        play(chosen(level+1,sounds[level+1],options));
        lastAlert=now;
        if(plays<255)plays++;
      }
    }else if(!level && requested && effect==TEST_SOUND)play(preview);
    else if(level!=2 && requested && effect==PRESS && (flags&CLICK))play(chosen(0,sounds[0],options));
    else if(level!=2 && requested && effect==ACCEPT && (flags&SAVED))play(chosen(1,sounds[1],options));
    else if(changed || alertPlaying)play(-1);
    alertPlaying=enabled;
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
    uiLabel(19,y+20,ledTab?232:154,ledTab?led[i]:sound[i],uiText(),bg);
    if(!ledTab){
      char pct[8];snprintf(pct,sizeof(pct),"%u%%",unsigned(sounds[i]>>3));
      uiLabel(179,y+20,44,pct,(flags&bitFor(i))?uiAccent():uiMuted(),bg);
      uiLabel(230,y+20,20,">",uiAccent(),bg);
    }
    bool on=flags&bitFor(i);
    tft.fillRoundRect(257,y+5,44,20,10,on?uiAccent():uiBorder());
    tft.fillCircle(on?291:267,y+15,7,on?uiBg():uiText());
  }
  void drawVolume(){
    int pct=draft>>3;
    char label[32];
    snprintf(label,sizeof(label),"Громкость   %d%%",pct);
    tft.fillRect(8,90,304,68,uiBg());
    uiLabel(12,111,290,label,uiText(),uiBg());
    for(int i=0;i<2;i++){
      tft.fillRoundRect(8+266*i,119,38,36,6,uiPanel());
      uiLabel(20+266*i,143,20,i?"+":"-",uiAccent(),uiPanel());
    }
    int w=(200*pct)/100;
    tft.fillRoundRect(60,134,201,7,3,uiBorder());
    if(w)tft.fillRect(60,134,w,7,uiAccent());
    tft.fillCircle(60+w,137,10,uiAccent());
  }
  void slide(int x){
    int pct=constrain((x-60+1)/2,0,100);
    if(pct==(draft>>3))return;
    draft=(draft&7)|(pct<<3);
    lastUiActivity=millis();
    drawVolume();
  }
  void drawEditor(){
    const char* titles[]={"КАСАНИЕ","СОХРАНЕНИЕ","ПОРОГ ИЛИ СБОЙ","АВАРИЯ"};
    drawScreenHeader(titles[edit]);
    tft.fillRoundRect(8,45,304,42,6,uiPanel());
    uiLabel(20,72,25,"<",uiAccent(),uiPanel());
    const int melody=(upper?8:0)+(draft&7);
    char pos[8];snprintf(pos,sizeof(pos),"%d/16",melody+1);
    uiLabel(43,72,51,pos,uiMuted(),uiPanel());
    uiLabel(99,72,175,phrases[melody].name,uiText(),uiPanel());
    uiLabel(284,72,22,">",uiAccent(),uiPanel());
    drawVolume();
    for(int k=0;k<2;k++){
      tft.fillRoundRect(8+154*k,176,150,50,6,k?uiAccent():uiSelected());
      uiLabel(18+154*k,206,132,k?"Сохранить":"Слушать",k?uiBg():uiText(),k?uiAccent():uiSelected());
    }
  }
  void editTap(int x,int y){
    if(y<37){edit=-1;draw();return;}
    if(x<8||x>=312)return;
    if(y>=45&&y<87){
      int melody=((upper?8:0)+(draft&7)+(x<160?15:1))&15;
      upper=melody>=8;
      draft=(draft&~7)|(melody&7);
    }else if(y>=119&&y<155){
      slide(60+2*((draft>>3)+(x<48?-1:1)));return;
    }else if(y>=176&&y<226){
      if(x<160){
        if(currentTopAlertState()){uiLabel(10,171,300,"Тест заблокирован",uiText(),uiBg());return;}
        if(draft<8){uiLabel(10,171,300,"Громкость 0%",uiText(),uiBg());return;}
        preview=draft+(upper?1024:0);pending=TEST_SOUND;
        return;
      }
      if(editBase!=config() || editOptions!=options){
        edit=-1;draw();drawScreenFooter("Изменено. Откройте снова");return;
      }
      const unsigned shift=10+10*edit;
      if(!store((config()&~(1023ULL<<shift))|(uint64_t(draft)<<shift),(options&~(1U<<edit))|(uint32_t(upper)<<edit))){
        uiLabel(10,171,300,"Ошибка записи",uiText(),uiBg());return;
      }
      edit=-1;draw();return;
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
    uiLabel(23,227,280,ledTab?"Проверить RGB":player?"Проверить звук":"Звук недоступен",uiText(),uiSelected());
  }
  void tap(int x,int y){
    lastUiActivity=millis();screenAutoDim=false;
    if(edit>=0){editTap(x,y);return;}
    if(y<37){page=PAGE_MENU;drawMenu();return;}
    if(x<8||x>=312)return;
    if(y>=39&&y<72){ledTab=x>=160;draw();return;}
    if(y>=206){
      if(currentTopAlertState()!=0){drawScreenFooter("Тревога. Тест заблокирован");return;}
      preview=ledTab?6:chosen(1,sounds[1],options);
      pending=ledTab?TEST_RGB:TEST_SOUND;testButton();return;
    }
    if(y<76||y>=204||(!ledTab&&!player))return;
    int i=(y-76)/32;
    if(!ledTab && x<250){
      edit=i;editOptions=options;upper=(options>>i)&1;draft=sounds[i];editBase=config();drawEditor();return;
    }
    if(store(config()^bitFor(i))){row(i);testButton();return;}
    drawScreenFooter("Ошибка записи");
  }
};
static CydSignals cydSignals;

