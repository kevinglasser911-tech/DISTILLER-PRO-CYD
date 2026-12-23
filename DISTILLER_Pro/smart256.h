#pragma once
#include "smart107.h"
// Only completed conversions advance the monitor. No process or alarm state
// is written here. Keep the NTP check independent of sample availability.
static void smartTick256(){
  static uint32_t lastSample=0,lastRevision=0,lastLog[3]={},clockCheck=0;
  static bool ntp=false;
  static Smart107Channel monitor[3];
  static uint8_t previous[3]={},lastMode=255;
  const uint32_t now=millis();
  if(!ntp && now-clockCheck>=1000U){
    clockCheck=now;
    if(homeWifiConnectedNow()){configTime(0,0,"pool.ntp.org","time.nist.gov");ntp=true;}
  }
  const uint32_t samples=sensorSampleSeq110-lastSample;
  const bool changed=lastMode!=cfg.processMode || lastRevision!=settingsRevision;
  if(!samples && !changed)return;
  lastSample=sensorSampleSeq110;
  lastRevision=settingsRevision;
  lastMode=cfg.processMode;
  SmartWindow windows[3];
  for(uint8_t i=0;i<3;i++){
    const bool waiting=!channelMonitored(i) || sensorStarting(i);
    if(changed || samples>1 || waiting){monitor[i].reset();previous[i]=0;lastLog[i]=0;}
    const bool good=channelReadOk(i) && sensorSampleValid110[i];
    if(!waiting && samples)monitor[i].tick(now,good,sensorSampleRaw110[i]);
    windows[i]=monitor[i].window();
    smartBad107[i]=windows[i].bad;
    smartEpisodes107[i]=windows[i].episodes;
    smartJumps107[i]=windows[i].jumps;
    smartFlags107[i]=0;smartEtaMin[i]=0;smartRate[i]=NAN;
  }
  for(uint8_t i=0;i<3;i++){
    if(!channelReadOk(i) || !samples || !sensorSampleValid110[i])continue;
    const bool moving=windows[(i+1)%3].moving || windows[(i+2)%3].moving;
    const uint8_t flags=monitor[i].flags(windows[i],lastMode!=0,moving);
    smartFlags107[i]=flags;
    smartEtaMin[i]=monitor[i].forecast(channelTemperature(i),*channelWarningPtr(i),
                                        *channelAlarmPtr(i),flags,smartRate[i]);
    if(flags==previous[i])continue;
    // Record a new kind of anomaly immediately. Avoid repeated journal
    // entries for a chattering sensor, without logging a false recovery.
    if(lastLog[i] && now-lastLog[i]<60000U && !(flags & ~previous[i]))continue;
    const char* cause=(flags&2)?"резкий скачок температуры":
                      (flags&4)?"показания не меняются, проверьте датчик":
                      (flags&1)?"повторные сбои чтения":"отклонений больше нет";
    char msg[128];
    snprintf(msg,sizeof(msg),"%s — %s",channelName(i),cause);
    addWebEvent(msg,flags?1:0);
    previous[i]=flags;lastLog[i]=now;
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
 if(!historyMounted)return;
 auto load=[](uint8_t slot,const Archive256& h){
   File f=LittleFS.open(archivePaths256[slot],"r");
   const uint16_t cap=h.magic==0x44504136UL?100:EVENT_CAPACITY;
   uint16_t restored=0;
   if(!f || !ringRead121(f,sizeof(h),cap,h.eh,h.ec,eventData,EVENT_CAPACITY,restored) ||
      !f.seek(sizeof(h)+sizeof(EventItem)*cap) ||
      f.read((uint8_t*)processArchive,sizeof(processArchive))!=sizeof(processArchive) ||
      f.read((uint8_t*)runArchive,sizeof(runArchive))!=sizeof(runArchive))return false;
   for(uint8_t i=0;i<restored;i++)eventData[i].text[sizeof(eventData[i].text)-1]=0;
   eventHead=restored%EVENT_CAPACITY;eventCount=restored;
   processArchiveHead=h.ph;processArchiveCount=h.pc;runArchiveHead=h.rh;runArchiveCount=h.rc;
   archiveSlot256=slot;archiveSeq256=h.seq;
   if(h.active)addWebEvent("Последняя копия сделана во время активного процесса. Автовозобновление отключено",1);
   return true;
 };
 restoreSlots<Archive256>(archivePaths256,archiveInspect256,[](const char* path){return LittleFS.exists(path);},
                          load,archiveFallback,archiveFailed256);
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
