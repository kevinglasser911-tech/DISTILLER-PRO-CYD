#pragma once
#include "smart107.h"
// Advisory only. No changes to process control, thresholds, or OTA.
static void smartTick256(){
 static uint32_t tick=0,baseAt[3]={},lastSample=0,lastRevision=0; static float base[3]={NAN,NAN,NAN}; static bool ntp=false;
 static Smart107Channel monitor[3];static uint8_t previous[3]={},lastMode=255;static uint32_t lastLog[3]={};
 uint32_t now=millis(); if(now-tick<1000)return; tick=now;
 if(!ntp&&homeWifiConnectedNow()){configTime(0,0,"pool.ntp.org","time.nist.gov");ntp=true;}
 smartMode107=cfg.processMode;bool modeChanged=lastMode!=smartMode107;lastMode=smartMode107;
 const bool newSample=lastSample!=sensorSampleSeq110;lastSample=sensorSampleSeq110;const bool configChanged=lastRevision!=settingsRevision;lastRevision=settingsRevision;
 bool ready=false,all=true;
 for(uint8_t i=0;i<3;i++){
  smartFlags107[i]=0;smartBad107[i]=smartEpisodes107[i]=smartJumps107[i]=0;
  if(!channelMonitored(i)||sensorStarting(i)){smartState[i]=channelMonitored(i)?3:0;smartRate[i]=NAN;base[i]=NAN;monitor[i].reset();previous[i]=0;if(channelMonitored(i)){ready=true;all=false;}continue;}
  ready=true;float v=channelTemperature(i);bool valid=channelFound(i)&&channelReadOk(i)&&validTemperature(v);
  if(modeChanged||configChanged){monitor[i].reset();base[i]=NAN;smartRate[i]=NAN;previous[i]=0;}
  if(newSample)monitor[i].tick(now,sensorSampleValid110[i],sensorSampleRaw110[i]);
  smartBad107[i]=monitor[i].bad();smartEpisodes107[i]=monitor[i].episodes();smartJumps107[i]=monitor[i].jumps();
  if(!valid){smartState[i]=1;smartRate[i]=NAN;base[i]=NAN;all=false;continue;}
  smartState[i]=2;
  if(!isfinite(base[i])){base[i]=v;baseAt[i]=now;smartRate[i]=NAN;}
  else if(now-baseAt[i]>=30000UL){smartRate[i]=(v-base[i])*60000.0f/(now-baseAt[i]);base[i]=v;baseAt[i]=now;}
 }
 smartReady=ready&&all;
 for(uint8_t i=0;i<3;i++){
  if(smartState[i]!=2)continue;
  uint8_t flags=0;if(smartEpisodes107[i]>=3)flags|=1;if(smartJumps107[i]>=2)flags|=2;
  if(smartMode107&&monitor[i].mature(now)&&!smartBad107[i]&&monitor[i].span()<=0.10f){for(uint8_t j=0;j<3;j++){if(j!=i&&smartState[j]==2&&monitor[j].mature(now)&&!smartBad107[j]&&monitor[j].span()>=2.0f){flags|=4;break;}}}
  smartFlags107[i]=flags;
  if(flags!=previous[i]&&(!lastLog[i]||now-lastLog[i]>=60000UL)){
    char msg[128];snprintf(msg,sizeof(msg),"Самодиагностика: %s — %s",channelName(i),flags?"подозрительное изменение показаний":"признаки нестабильности исчезли");addWebEvent(msg,flags?1:0);lastLog[i]=now;previous[i]=flags;
  }
 }

}
// Dual-slot journal, independent of V25.5 history and backup formats.
struct Archive256 {uint32_t magic,seq,crc;uint8_t eh,ec,ph,pc,rh,rc,active,reserved;};
static const char* const archivePaths256[]={"/dp256a.bin","/dp256b.bin"};
static int8_t archiveSlot256=-1;static uint32_t archiveLast256=0,archiveSavedRev256=0;static bool archiveSavedActive256=false;
static bool archiveInspect256(uint8_t slot,Archive256 &h){
 File f=LittleFS.open(archivePaths256[slot],"r");if(!f||f.read((uint8_t*)&h,sizeof(h))!=sizeof(h))return false;
 const bool legacy=h.magic==0x44504136UL;const uint16_t cap=legacy?100:EVENT_CAPACITY;
 if((!legacy&&h.magic!=0x44504137UL)||f.size()!=sizeof(h)+sizeof(EventItem)*cap+sizeof(processArchive)+sizeof(runArchive)||h.eh>=cap||h.ec>cap||h.ph>=PROCESS_ARCHIVE_CAPACITY||h.pc>PROCESS_ARCHIVE_CAPACITY||h.rh>=RUN_ARCHIVE_CAPACITY||h.rc>RUN_ARCHIVE_CAPACITY||h.active>1)return false;
 uint32_t want=h.crc;h.crc=0;uint32_t crc=crc255(~0U,&h,sizeof(h));uint8_t b[256];while(f.available()){size_t n=f.read(b,sizeof(b));if(!n)return false;crc=crc255(crc,b,n);}h.crc=want;return ~crc==want;
}
static void archiveInit256(){
 if(!historyMounted)return;Archive256 a={},b={};bool va=archiveInspect256(0,a),vb=archiveInspect256(1,b);if(!va&&!vb){archiveFailed256=LittleFS.exists(archivePaths256[0])||LittleFS.exists(archivePaths256[1]);return;}
 uint8_t slot=vb&&(!va||(int32_t)(b.seq-a.seq)>0)?1:0;Archive256 h=slot?b:a;File f=LittleFS.open(archivePaths256[slot],"r");
 const uint16_t cap=h.magic==0x44504136UL?100:EVENT_CAPACITY;uint16_t restored=0;
 if(!f||!ringRead121(f,sizeof(h),cap,h.eh,h.ec,eventData,EVENT_CAPACITY,restored)||!f.seek(sizeof(h)+sizeof(EventItem)*cap)||f.read((uint8_t*)processArchive,sizeof(processArchive))!=sizeof(processArchive)||f.read((uint8_t*)runArchive,sizeof(runArchive))!=sizeof(runArchive)){archiveFailed256=true;return;}
 for(uint8_t i=0;i<EVENT_CAPACITY;i++)eventData[i].text[sizeof(eventData[i].text)-1]=0;
 eventHead=restored%EVENT_CAPACITY;eventCount=restored;processArchiveHead=h.ph;processArchiveCount=h.pc;runArchiveHead=h.rh;runArchiveCount=h.rc;archiveSlot256=slot;archiveSeq256=h.seq;
 if(h.active)addWebEvent("Последняя копия сделана во время активного процесса. Автовозобновление отключено",1);
}
static bool archiveSave256(){
 Archive256 h={0x44504137UL,archiveSeq256+1,0,eventHead,eventCount,processArchiveHead,processArchiveCount,runArchiveHead,runArchiveCount,(uint8_t)runArchiveActive,0};
 uint32_t crc=crc255(~0U,&h,sizeof(h));crc=crc255(crc,eventData,sizeof(eventData));crc=crc255(crc,processArchive,sizeof(processArchive));h.crc=~crc255(crc,runArchive,sizeof(runArchive));
 uint8_t target=archiveSlot256==0?1:0;File f=LittleFS.open(archivePaths256[target],"w");bool ok=f&&f.write((uint8_t*)&h,sizeof(h))==sizeof(h)&&f.write((uint8_t*)eventData,sizeof(eventData))==sizeof(eventData)&&f.write((uint8_t*)processArchive,sizeof(processArchive))==sizeof(processArchive)&&f.write((uint8_t*)runArchive,sizeof(runArchive))==sizeof(runArchive);if(f){f.flush();f.close();}Archive256 verify={};ok=ok&&archiveInspect256(target,verify);archiveFailed256=!ok;if(ok){archiveSlot256=target;archiveSeq256=h.seq;archiveSavedRev256=eventRevision;archiveSavedActive256=runArchiveActive;}return ok;
}
static void archiveTick256(){
 if(!historyMounted||onlineOtaBusy||otaStarted||otaRebootAt||wifiTrial||webWifiScanStarted||ESP.getFreeHeap()<28000)return;
 if(eventRevision==archiveSavedRev256&&runArchiveActive==archiveSavedActive256)return;
 uint32_t now=millis();if(now-archiveLast256<300000UL||now-historyLastAttempt<3000UL)return;archiveLast256=now;bool was=archiveFailed256;if(!archiveSave256()&&!was)addWebEvent("Не удалось записать журнал во Flash",1);
}
