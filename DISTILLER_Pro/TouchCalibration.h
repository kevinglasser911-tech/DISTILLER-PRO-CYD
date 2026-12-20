#pragma once
// Four corners define a signed 2D basis. The centre is an independent check.
struct CydCalibration {
  struct Matrix {float cx,cy,ux,uy,vx,vy;} m{}, previous{};
  bool calibrated=false,active=false,waitUp=false,done=false;
  bool returnToDisplay=false;
  int i=0,n=0,rx[5],ry[5],sx=0,sy=0;
  const int tx[5]={24,296,296,24,160}, ty[5]={24,24,216,216,120};
  uint32_t lastDown=0,lastSample=0;
  float det()const{return m.ux*m.vy-m.uy*m.vx;}
  bool valid()const{return fabsf(det())>2000000 && fabsf(det())<18000000 &&
      m.cx>900 && m.cx<3200 && m.cy>900 && m.cy<3200;}
  void project(int x,int y,int& px,int& py){
    float a=x-m.cx,b=y-m.cy;
    px=lroundf(160+272*(a*m.vy-b*m.vx)/det());
    py=lroundf(120+192*(b*m.ux-a*m.uy)/det());
  }
  const char* key(){return tftHardwareActive113.rotation==3?"land3":"land1";}
  void begin(){
    Preferences p;
    if(p.begin("cyd-touch",true)){
      bool ok=p.getBytes(key(),&m,sizeof m)==sizeof m && valid();
      p.end();if(ok){calibrated=true;return;}
    }
    start();
  }
  void start(bool fromDisplay=false){
    returnToDisplay=fromDisplay;
    previous=m;
    deferredPaint=PAINT_NONE;
    active=true;screenBlanked=true;done=false;i=0;show(false);
  }
  void finish(){
    active=false;
    lastUiActivity=millis();
    screenAutoDim=false;
    if(returnToDisplay){
      screenBlanked=false;
      page=PAGE_DISPLAY;
      drawDisplayPage();
    }else menuGoMain();
  }
  void show(bool retry,bool writeFailed=false){
    n=sx=sy=0;waitUp=true;lastDown=millis();
    tft.fillScreen(0);
    int x=tx[i],y=ty[i];
    tft.drawCircle(x,y,15,0x07ff); tft.drawCircle(x,y,9,0x07ff);
    tft.drawFastHLine(x-20,y,41,0xffff);tft.drawFastVLine(x,y-20,41,0xffff);
    tft.fillCircle(x,y,3,0xffe0);
    char label[80];snprintf(label,sizeof label,"КАЛИБРОВКА   %d / 5",i+1);
    uiLabel(75,70,240,label,0xffff,0);
    uiLabel(22,169,290,"Нажмите в центр мишени",0x07ff,0);
    if(calibrated)uiLabel(28,94,280,"Отмена: 30 с без касаний",0xffff,0);
    if(writeFailed)uiLabel(28,187,280,"Ошибка записи. Повторите",0xf800,0);
    else if(retry)uiLabel(62,187,250,"Повторите точнее",0xffe0,0);
  }
  bool fit(){
    m.cx=(rx[0]+rx[1]+rx[2]+rx[3])*.25f;
    m.cy=(ry[0]+ry[1]+ry[2]+ry[3])*.25f;
    m.ux=(rx[1]+rx[2]-rx[0]-rx[3])*.5f;
    m.uy=(ry[1]+ry[2]-ry[0]-ry[3])*.5f;
    m.vx=(rx[2]+rx[3]-rx[0]-rx[1])*.5f;
    m.vy=(ry[2]+ry[3]-ry[0]-ry[1])*.5f;
    if(!valid())return false;
    for(int k=0;k<5;k++){
      int x,y;project(rx[k],ry[k],x,y);
      if(abs(x-tx[k])>9||abs(y-ty[k])>8)return false;
    }
    return true;
  }
  void tick(){
    uint32_t now=millis();
    if(now-lastSample<8)return;
    lastSample=now;
    if(!panel.touched()){
      if(now-lastDown<70)return;
      if(done){if(now-lastDown>=600)finish();return;}
      if(calibrated && now-lastDown>=30000UL){m=previous;finish();return;}
      waitUp=false;n=sx=sy=0;return;
    }
    lastDown=now;
    if(waitUp)return;
    TS_Point p=panel.getPoint();
    if(n && (abs(p.x-sx/n)>115||abs(p.y-sy/n)>115))n=sx=sy=0;
    sx+=p.x;sy+=p.y;
    if(++n<6)return;
    rx[i]=sx/n;ry[i]=sy/n;
    if(++i<5){show(false);return;}
    if(!fit()){i=0;show(true);return;}
    Preferences pref;
    bool saved=false;
    if(pref.begin("cyd-touch",false)){
      saved=pref.putBytes(key(),&m,sizeof m)==sizeof m;
      pref.end();
    }
    if(!saved){i=0;show(false,true);return;}
    calibrated=true;
    waitUp=done=true;
    tft.fillScreen(0);
    uiLabel(101,125,215,"Сохранено",0x07e0,0);
  }
};
static CydCalibration cydCal;
