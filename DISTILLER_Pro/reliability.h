#pragma once
// V25.5: history checkpoint in two independent LittleFS slots. No auto-format.
#include <LittleFS.h>
#include <memory>
#include <new>
#include "ring_migrate121.h"
static uint32_t crc255(uint32_t crc,const void* ptr,size_t n){const uint8_t* p=(const uint8_t*)ptr;while(n--){crc^=*p++;for(uint8_t k=0;k<8;k++)crc=(crc>>1)^(0xEDB88320UL & (0U-(crc&1U)));}return crc;}
struct HistoryCheckpoint {uint32_t magic,seq,clock,crc;uint16_t head,count,lhead,lcount;};
static const char* const histPaths[]={"/dp255a.bin","/dp255b.bin"};
static int8_t historySlot=-1;
static bool historyInspect(uint8_t slot,HistoryCheckpoint &h){
 File f=LittleFS.open(histPaths[slot],"r");if(!f||f.read((uint8_t*)&h,sizeof(h))!=sizeof(h))return false;
 const bool legacy=h.magic==0x44504835UL;const uint16_t cap=legacy?721:HISTORY_CAPACITY;
 if((!legacy&&h.magic!=0x44504836UL)||f.size()!=sizeof(h)+sizeof(HistoryPoint)*cap*(legacy?2:1)||h.head>=cap||h.count>cap||h.clock>UINT32_MAX-172800UL)return false;
 if(legacy?(h.lhead>=721||h.lcount>721):(h.lhead||h.lcount))return false;
 uint32_t expected=h.crc;h.crc=0;uint32_t crc=crc255(~0U,&h,sizeof(h));uint8_t buf[256];while(f.available()){size_t n=f.read(buf,sizeof(buf));if(!n)return false;crc=crc255(crc,buf,n);}h.crc=expected;return (~crc)==expected;
}
static void historyInit(){
 const esp_partition_t* part=esp_partition_find_first(ESP_PARTITION_TYPE_DATA,ESP_PARTITION_SUBTYPE_DATA_SPIFFS,"spiffs");
 if(!part){historyState119="partition missing";return;}
 historyMounted=LittleFS.begin(false);
 if(!historyMounted){
  // Read only; distinguish a factory-blank partition from unknown/corrupt contents.
  uint8_t block[256];bool blank=true;for(size_t off=0;off<part->size&&blank;off+=sizeof(block)){
   const size_t n=(part->size-off<sizeof(block))?part->size-off:sizeof(block);
   if(esp_partition_read(part,off,block,n)!=ESP_OK){historyState119="partition read failed";return;}
   for(size_t i=0;i<n;++i){if(block[i]!=0xff){blank=false;break;}}
   yield();
  }
  // Only an entirely erased data partition may be initialized automatically.
  // Existing or unreadable filesystems are never formatted automatically.
  if(!blank){historyState119="mount failed; existing data preserved";return;}
  historyMounted=LittleFS.begin(true);
  historyState119=historyMounted?"blank partition initialized":"blank initialization failed";
  if(!historyMounted)return;
 }else historyState119="mounted";
 auto load=[](uint8_t slot,const HistoryCheckpoint& h){
   File f=LittleFS.open(histPaths[slot],"r");
   uint16_t restored=0;
   const uint16_t cap=h.magic==0x44504835UL?721:HISTORY_CAPACITY;
   if(!f || !ringRead121(f,sizeof(h),cap,h.head,h.count,historyData,HISTORY_CAPACITY,restored))return false;
   historyCount=restored;
   historyHead=restored%HISTORY_CAPACITY;
   historySeq=h.seq;historySlot=slot;historyRestored=true;
   // No RTC: leave a visible gap in the relative timeline.
   historyClockOffset=h.clock+300UL;
   return true;
 };
 restoreSlots<HistoryCheckpoint>(histPaths,historyInspect,[](const char* path){return LittleFS.exists(path);},
                                 load,historyFallback,historyWriteFailed);
}
static bool historySave(){
 if(!historyMounted||!historyCount)return false;
 uint32_t began=millis();HistoryCheckpoint h={0x44504836UL,historySeq+1,historyClockSeconds(),0,historyHead,historyCount,0,0};
 uint32_t crc=crc255(~0U,&h,sizeof(h));h.crc=~crc255(crc,historyData,sizeof(historyData));
 uint8_t target=historySlot==0?1:0;File f=LittleFS.open(histPaths[target],"w");bool ok=f&&f.write((uint8_t*)&h,sizeof(h))==sizeof(h)&&f.write((uint8_t*)historyData,sizeof(historyData))==sizeof(historyData);if(f){f.flush();f.close();}HistoryCheckpoint check={};ok=ok&&historyInspect(target,check);historyWriteMs=millis()-began;historyWriteFailed=!ok;if(ok){historySlot=target;historySeq=h.seq;historySavedAt=millis();}return ok;
}
static void historyTick(){if(!historyMounted||!historyCount||onlineOtaBusy||otaStarted||otaRebootAt||wifiTrial||webWifiScanStarted||ESP.getFreeHeap()<28000)return;if(millis()-historyLastAttempt<900000UL)return;historyLastAttempt=millis();historySave();}
static bool maintenanceAllowed(){return !onlineOtaBusy&&cfg.processMode==0&&!tgBusy&&!wifiTrial&&!webWifiScanStarted&&!otaStarted&&!otaRebootAt;}
// Settings backup uses the EEPROM image with validated active channel/TG values and separate NVS settings.
// Same schema; cross-device restore requires explicit consent. CRC is not authentication.
struct FullBackup255 {uint32_t magic,chip,crc;uint8_t eeprom[EEPROM_SIZE];HaConfig ha;char title[49],subtitle[65],build[33],version[25];uint8_t theme;};
static void snapshot255(FullBackup255 &b){memset(&b,0,sizeof(b));b.magic=0x44504235UL;b.chip=chipId32();for(int i=0;i<EEPROM_SIZE;i++)b.eeprom[i]=EEPROM.read(i);memcpy(b.eeprom,&cfg,sizeof(cfg));memcpy(b.eeprom+SENSOR3_STORE_ADDR,&sensor3Cfg,sizeof(sensor3Cfg));memcpy(b.eeprom+TG_ADDR,&tg,sizeof(tg));b.ha=haCfg;memcpy(b.title,customTitle,sizeof(b.title));memcpy(b.subtitle,customSubtitle,sizeof(b.subtitle));memcpy(b.build,customBuild,sizeof(b.build));memcpy(b.version,customVersion,sizeof(b.version));b.theme=webTheme;b.crc=~crc255(~0U,&b,sizeof(b));}
static bool writeBackupNvs(const FullBackup255 &b){Preferences p;bool ok=haWrite281(b.ha);if(!ok||!p.begin("dp25-ui",false))return false;p.putString("title",b.title);p.putString("subtitle",b.subtitle);p.putString("build",b.build);p.putString("version",b.version);p.putUChar("theme",b.theme);ok=p.getString("title","!")==b.title&&p.getString("subtitle","!")==b.subtitle&&p.getString("build","!")==b.build&&p.getString("version","!")==b.version&&p.getUChar("theme",255)==b.theme;p.end();return ok;}
static bool writeBackupEeprom(const FullBackup255 &b){for(int i=0;i<EEPROM_SIZE;i++)EEPROM.write(i,b.eeprom[i]);return persistEeprom();}
static int hex255(char c){return c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:c>='A'&&c<='F'?c-'A'+10:-1;}
static bool validateBackup255(FullBackup255 &b,bool allowOther=false){uint32_t crc=b.crc;b.crc=0;bool ok=(~crc255(~0U,&b,sizeof(b)))==crc;b.crc=crc;uint32_t marker=0;memcpy(&marker,b.eeprom+RESET_SCHEMA_ADDR,4);Settings c;memcpy(&c,b.eeprom,sizeof(c));return ok&&b.magic==0x44504235UL&&(allowOther||b.chip==chipId32())&&marker==RESET_SCHEMA_MAGIC&&c.magic==SETTINGS_MAGIC&&b.theme<=7&&b.title[0]&&b.title[48]==0&&b.subtitle[64]==0&&b.build[32]==0&&b.version[24]==0&&*(const uint8_t*)&b.ha.enabled<=1&&b.ha.host[95]==0&&b.ha.user[63]==0&&b.ha.password[95]==0&&b.ha.port>0&&b.ha.period>=10&&b.ha.period<=300&&c.name1[24]==0&&c.name2[24]==0&&c.processMode<=3&&validChannel110(c.warning1,c.alarm1,c.offset1)&&validChannel110(c.warning2,c.alarm2,c.offset2);}
#include "CydBackup.h"
// A verified on-device pre-OTA copy, independent of the optional browser download.
struct OtaCheckpoint281 {FullBackup255 data;char appearance[385];uint32_t crc;};
static bool backupEnvelope281(FullBackup255& b){uint32_t crc=b.crc;b.crc=0;bool ok=(~crc255(~0U,&b,sizeof(b)))==crc;b.crc=crc;return ok&&b.magic==0x44504235UL;}
static bool checkpointRead281(OtaCheckpoint281& c){if(!safeRead281("preota",&c,sizeof(c)))return false;uint32_t crc=c.crc;c.crc=0;bool ok=(~crc255(~0U,&c,sizeof(c)))==crc;c.crc=crc;return ok&&backupEnvelope281(c.data)&&c.data.chip==chipId32()&&c.appearance[384]==0&&appearanceValid257(String(c.appearance));}
static bool syncIntegrations281(const FullBackup255& b){TgSettings t={};memcpy(&t,b.eeprom+TG_ADDR,sizeof(t));return safeWrite281("tg",&t,sizeof(t))&&safeWrite281("ha",&b.ha,sizeof(b.ha));}
static bool checkpointExtraSave117(uint32_t baseCrc);
struct CaseCheckpoint20 {Case20::Record lights;uint32_t baseCrc;};
struct CydCheckpoint {CydBackup settings; uint32_t baseCrc;};
static bool otaCheckpoint281(){
 const uint32_t started=millis();
 struct CheckpointTiming119 {uint32_t started;~CheckpointTiming119(){checkpointMs119=millis()-started;}} timer{started};
 checkpointStage119="storage ready";if(!settingsStorageReady||eepromBatch)return false;
 checkpointStage119="EEPROM commit";if(!persistEeprom())return false;
 checkpointStage119="allocate snapshot";std::unique_ptr<OtaCheckpoint281> c(new(std::nothrow) OtaCheckpoint281{});if(!c)return false;
 snapshot255(c->data);String a=appearanceRead257();a.toCharArray(c->appearance,sizeof(c->appearance));c->crc=~crc255(~0U,c.get(),sizeof(*c));TgSettings t={};memcpy(&t,c->data.eeprom+TG_ADDR,sizeof(t));
 checkpointStage119="validate settings";if(!validateBackup255(c->data))return false;
 checkpointStage119="validate appearance";if(!appearanceValid257(a))return false;
 checkpointStage119="validate Telegram";if(!tgRecord281(t))return false;
 checkpointStage119="validate MQTT";if(!haRecord281(c->data.ha))return false;
 // The complete snapshot already contains these integration records. A redundant
 // Wi-Fi/HA/TG mirror write must not be a separate mandatory OTA prerequisite.
 checkpointStage119="write preota";if(!safeWrite281("preota",c.get(),sizeof(*c)))return false;
 const uint32_t expected=c->crc;
 checkpointStage119="verify preota";if(!checkpointRead281(*c)||c->crc!=expected)return false;
 checkpointStage119="write/verify preota-extra";if(!checkpointExtraSave117(expected))return false;
 checkpointStage119="write CYD";
 CydCheckpoint cyd={};cyd.baseCrc=expected;
 if(!cyd.settings.read() || !safeWrite281("preota-cyd",&cyd,sizeof(cyd)))return false;
 CaseCheckpoint20 led={cydSignals.enclosure.snapshot(),expected};
 if(!safeWrite281("preota-case",&led,sizeof(led)))return false;
 checkpointStage119="verified";return true;
}
static String backupHex281(const FullBackup255& b){String out;if(!out.reserve(sizeof(b)*2+1))return out;const char* hex="0123456789abcdef";const uint8_t* p=(const uint8_t*)&b;for(size_t i=0;i<sizeof(b);i++){out+=hex[p[i]>>4];out+=hex[p[i]&15];}return out;}
static bool backupDecode281(const String& raw,FullBackup255& b){if(raw.length()!=sizeof(b)*2)return false;uint8_t* p=(uint8_t*)&b;for(size_t i=0;i<sizeof(b);i++){int hi=hex255(raw[2*i]),lo=hex255(raw[2*i+1]);if(hi<0||lo<0)return false;p[i]=(hi<<4)|lo;}return backupEnvelope281(b);}
static void backupError281(int code,const char* msg){webServer.send(code,"application/json; charset=utf-8",String("{\"ok\":false,\"error\":\"")+msg+"\"}");}
// V1.1.6 optional extension; full255 binary and old OTA checkpoints remain unchanged.
struct BackupExtra116 {uint32_t magic,profile; char repo[onlineRepoCapacity]; uint8_t autoCheck,includeRC; uint32_t crc;};
static void backupExtraRead116(BackupExtra116& b){memset(&b,0,sizeof(b));b.magic=0x44503136UL;b.profile=tftHardwarePack113(tftHardwareSaved113);strcpy(b.repo,onlineDefaultRepo);b.autoCheck=1;b.includeRC=0;Preferences p;if(p.begin("dp30-online",true)){String repo=p.getString("repo",onlineDefaultRepo);onlineNormalizeRepo(repo.c_str(),b.repo,sizeof(b.repo));p.end();}b.crc=~crc255(~0U,&b,sizeof(b));}
static bool backupExtraValid116(BackupExtra116& b){uint32_t crc=b.crc;b.crc=0;bool valid=(~crc255(~0U,&b,sizeof(b)))==crc;b.crc=crc;char repo[onlineRepoCapacity];return valid&&b.magic==0x44503136UL&&b.repo[sizeof(b.repo)-1]==0&&onlineNormalizeRepo(b.repo,repo,sizeof(repo))&&!strcmp(repo,b.repo)&&b.autoCheck<=1&&b.includeRC<=1&&tftHardwarePack113(tftHardwareUnpack113(b.profile))==b.profile;}
static bool backupExtraWrite116(const BackupExtra116& b){if(!tftHardwareSave113(tftHardwareUnpack113(b.profile)))return false;Preferences p;if(!p.begin("dp30-online",false))return false;p.putString("repo",b.repo);bool ok=p.getString("repo","")==b.repo;p.end();return ok;}
static String backupExtraHex116(const BackupExtra116& b){String s;const char* hex="0123456789abcdef";if(!s.reserve(sizeof(b)*2+1))return s;const uint8_t* p=(const uint8_t*)&b;for(size_t i=0;i<sizeof(b);i++){s+=hex[p[i]>>4];s+=hex[p[i]&15];}return s;}
static bool backupExtraDecode116(const String& s,BackupExtra116& b){if(s.length()!=sizeof(b)*2)return false;uint8_t* p=(uint8_t*)&b;for(size_t i=0;i<sizeof(b);i++){int hi=hex255(s[2*i]),lo=hex255(s[2*i+1]);if(hi<0||lo<0)return false;p[i]=(hi<<4)|lo;}return backupExtraValid116(b);}
struct CheckpointExtra117 {uint32_t baseCrc;BackupExtra116 extra;uint32_t crc;};
static bool checkpointExtraRead117(uint32_t baseCrc,CheckpointExtra117& e){if(!safeRead281("preota-extra",&e,sizeof(e)))return false;uint32_t crc=e.crc;e.crc=0;bool ok=crc==~crc255(~0U,&e,sizeof(e));e.crc=crc;return ok&&e.baseCrc==baseCrc&&backupExtraValid116(e.extra);}
static bool checkpointExtraSave117(uint32_t baseCrc){CheckpointExtra117 e={};e.baseCrc=baseCrc;backupExtraRead116(e.extra);if(!backupExtraValid116(e.extra))return false;e.crc=~crc255(~0U,&e,sizeof(e));return safeWrite281("preota-extra",&e,sizeof(e))&&checkpointExtraRead117(baseCrc,e);}
static bool privateRequest255(){return requireUiRequest();}
static void reliabilityRoutes(){
 webServer.on("/api/history/storage",HTTP_GET,[](){snprintf(loopCurrentHttpUri,sizeof(loopCurrentHttpUri),"%s","/api/history/storage");webServer.sendHeader("Cache-Control","no-store");String j="{\"mounted\":";j+=historyMounted?"true":"false";j+=",\"restored\":";j+=historyRestored?"true":"false";j+=",\"failed\":";j+=historyWriteFailed?"true":"false";j+=",\"archiveFailed\":";j+=archiveFailed256?"true":"false";j+=",\"checkpoints\":"+String(historySeq)+",\"writeMs\":"+String(historyWriteMs)+"}";webServer.send(200,"application/json",j);});
 webServer.on("/api/history/storage",HTTP_POST,[](){snprintf(loopCurrentHttpUri,sizeof(loopCurrentHttpUri),"%s","/api/history/storage");if(!privateRequest255())return;if(!maintenanceAllowed()){webServer.send(409,"application/json","{\"ok\":false}");return;}bool ok=false;if(webServer.arg("action")=="init"&&!historyMounted&&webServer.arg("confirm")=="FORMAT_HISTORY"){ok=LittleFS.begin(true);historyMounted=ok;historyState119=ok?"mounted":"explicit initialization failed";}else if(webServer.arg("action")=="save"&&historyMounted){historyLastAttempt=millis();ok=historySave();}webServer.send(ok?200:500,"application/json",ok?"{\"ok\":true}":"{\"ok\":false}");});
 webServer.on("/api/backup/extra",HTTP_POST,[](){if(!privateRequest255())return;if(webServer.arg("confirm")!="EXPORT_PRIVATE"||!maintenanceAllowed()){backupError281(409,"Контроллер занят");return;}BackupExtra116 b;backupExtraRead116(b);String s=backupExtraHex116(b);webServer.sendHeader("Cache-Control","no-store");if(s.length()!=sizeof(b)*2){backupError281(503,"Недостаточно памяти");return;}webServer.send(200,"text/plain",s);});
 webServer.on("/api/backup/lights",HTTP_POST,[](){
  if(!privateRequest255())return;
  if(webServer.arg("confirm")!="EXPORT_PRIVATE"||!maintenanceAllowed()){backupError281(409,"Контроллер занят");return;}
  webServer.sendHeader("Cache-Control","no-store");
  webServer.send(200,"text/plain",CaseLight::encode(cydSignals.enclosure.snapshot()));
 });
 webServer.on("/api/backup/cyd",HTTP_POST,[](){
  if(!privateRequest255())return;
  webServer.sendHeader("Cache-Control","no-store");
  if(webServer.arg("confirm")!="EXPORT_PRIVATE"||!maintenanceAllowed()||cydCal.active){
    backupError281(409,"Завершите калибровку и сетевые операции");return;
  }
  CydBackup settings;
  if(!settings.read()){backupError281(500,"Ошибка чтения сигналов или калибровки");return;}
  webServer.send(200,"text/plain",settings.encode());
 });
 webServer.on("/api/backup/full",HTTP_POST,[](){
  if(!privateRequest255())return;webServer.sendHeader("Cache-Control","no-store");
  if(webServer.arg("confirm")!="EXPORT_PRIVATE"||!maintenanceAllowed()||!settingsStorageReady||eepromBatch){backupError281(409,"Остановите процесс и завершите изменение настроек");return;}
  std::unique_ptr<FullBackup255> b(new(std::nothrow) FullBackup255);if(!b){backupError281(503,"Недостаточно памяти");return;}snapshot255(*b);String out=backupHex281(*b);if(out.length()!=sizeof(*b)*2){backupError281(503,"Недостаточно памяти");return;}webServer.send(200,"text/plain",out);
 });
 webServer.on("/api/backup/checkpoint",HTTP_POST,[](){
  if(!privateRequest255())return;webServer.sendHeader("Cache-Control","no-store");
  std::unique_ptr<OtaCheckpoint281> c(new(std::nothrow) OtaCheckpoint281{});if(!c){backupError281(503,"Недостаточно памяти");return;}
  if(!checkpointRead281(*c)){backupError281(404,"Страховочная копия ещё не создана");return;}
  if(webServer.arg("confirm")!="EXPORT_PRIVATE"){CheckpointExtra117 e={};webServer.send(200,"application/json",checkpointExtraRead117(c->crc,e)?"{\"ok\":true,\"full117\":true}":"{\"ok\":true,\"full117\":false}");return;}
  String raw=backupHex281(c->data);if(raw.length()!=sizeof(c->data)*2){backupError281(503,"Недостаточно памяти");return;}
  String result=String("{\"ok\":true,\"device\":\"")+raw+"\",\"appearance\":\""+c->appearance+"\"";
  CydCheckpoint cyd={};
  if(safeRead281("preota-cyd",&cyd,sizeof(cyd)) && cyd.baseCrc==c->crc && cyd.settings.valid()){
    result+=F(",\"cyd18\":\"");result+=cyd.settings.encode();result+='"';
  }
  CaseCheckpoint20 led={};
  if(safeRead281("preota-case",&led,sizeof(led)) && led.baseCrc==c->crc && led.lights.valid()){
    result+=F(",\"case20\":\"");result+=CaseLight::encode(led.lights);result+='"';
  }
  CheckpointExtra117 e={};if(checkpointExtraRead117(c->crc,e)){String extra=backupExtraHex116(e.extra);if(extra.length()!=sizeof(e.extra)*2){backupError281(503,"Недостаточно памяти");return;}result+=F(",\"extra\":\"");result+=extra;result+='"';}result+='}';webServer.send(200,"application/json",result);
 });
 webServer.on("/api/backup/restore",HTTP_POST,[](){
  if(!privateRequest255())return;webServer.sendHeader("Cache-Control","no-store");
  bool preview=webServer.arg("confirm")=="CHECK_PRIVATE";
  if(!preview&&(webServer.arg("confirm")!="RESTORE_PRIVATE"||!maintenanceAllowed()||apPendingAction||eepromBatch||cydCal.active||page!=PAGE_MAIN)){backupError281(409,"Остановите процесс, завершите сетевые операции и выйдите на главный экран TFT");return;}
  if(!settingsStorageReady){backupError281(503,"Хранилище настроек недоступно");return;}
  std::unique_ptr<FullBackup255> buf(new(std::nothrow) FullBackup255{}),prev(new(std::nothrow) FullBackup255{});if(!buf||!prev){backupError281(503,"Недостаточно памяти");return;}
  FullBackup255 &b=*buf,&old=*prev;
  if(!backupDecode281(webServer.arg("data"),b)){backupError281(400,"Неверный размер, формат или контрольная сумма копии (full255)");return;}
  TgSettings t={};memcpy(&t,b.eeprom+TG_ADDR,sizeof(t));bool tgOk=tgRecord281(t);bool haOk=haRecord281(b.ha);bool allOk=validateBackup255(b,true);
  BackupExtra116 extra={},oldExtra={};bool hasExtra=webServer.hasArg("extra");if(hasExtra&&!backupExtraDecode116(webServer.arg("extra"),extra)){backupError281(400,"Несовместимые настройки TFT/GitHub");return;}
  CydBackup board={},previousBoard={};
  const bool hasBoard=webServer.hasArg("cyd18");
  const bool hasLights=webServer.hasArg("case20");
  Case20::Record lights{};
  if(hasLights && (!hasBoard || !CaseLight::decode(webServer.arg("case20"),lights))){
    backupError281(400,"Повреждён профиль подсветки");return;
  }
  if(hasBoard&&!board.decode(webServer.arg("cyd18"),b.chip)){
    backupError281(400,"Повреждены настройки CYD");return;
  }
  if(preview){String j="{\"ok\":true,\"differentDevice\":";j+=(b.chip!=chipId32()||(hasBoard&&board.device!=ESP.getEfuseMac()))?"true":"false";
  j+=",\"touchMask\":";j+=String(board.localTouchMask());j+=",\"all\":";j+=allOk?"true":"false";j+=",\"telegram\":";j+=tgOk?"true":"false";j+=",\"mqtt\":";j+=haOk?"true":"false";j+=",\"telegramMode\":";j+=String(tgOk?t.mode:0);j+=",\"mqttEnabled\":";j+=haOk&&b.ha.enabled?"true":"false";j+= "}";webServer.send(200,"application/json",j);return;}
  if((b.chip!=chipId32()||(hasBoard&&board.device!=ESP.getEfuseMac()))&&webServer.arg("allowOther")!="1"){webServer.send(409,"application/json","{\"ok\":false,\"differentDevice\":true}");return;}
  String scope=webServer.hasArg("scope")?webServer.arg("scope"):"all";
  bool all=scope=="all",restoreTg=all||scope=="telegram"||scope=="integrations",restoreHa=all||scope=="mqtt"||scope=="integrations";
  if(!restoreTg&&!restoreHa){backupError281(400,"Неизвестный раздел восстановления");return;}
  if((all&&!allOk)||(!all&&restoreTg&&!tgOk)||(restoreHa&&!haOk)){backupError281(400,"Выбранный раздел отсутствует или несовместим с этой прошивкой");return;}
  String appearance=webServer.arg("appearance");bool restoreAppearance=all&&webServer.hasArg("appearance");if(restoreAppearance&&!appearanceValid257(appearance)){backupError281(400,"Несовместимые настройки оформления");return;}
  if(all&&hasBoard&&!previousBoard.read()){backupError281(500,"Не удалось сохранить прежние настройки CYD");return;}
  bool restoreExtra=all&&hasExtra;if(restoreExtra)backupExtraRead116(oldExtra);
  String oldAppearance=restoreAppearance?appearanceRead257():String();snapshot255(old);
  // Partial restore merges into a fresh snapshot; never touch Wi-Fi, thresholds or browser preferences.
  if(!all){HaConfig h=b.ha;b=old;if(restoreTg)memcpy(b.eeprom+TG_ADDR,&t,sizeof(t));if(restoreHa)b.ha=h;}
  else if(!tgOk){/* Legacy backup without Telegram: retain current integration rather than erase it. */memcpy(b.eeprom+TG_ADDR,old.eeprom+TG_ADDR,sizeof(TgSettings));}
  bool ok=true;if(all)ok=writeBackupNvs(b)&&writeBackupEeprom(b);else{if(restoreHa)ok=haWrite281(b.ha)&&safeWrite281("ha",&b.ha,sizeof(b.ha));if(ok&&restoreTg){EEPROM.put(TG_ADDR,t);ok=persistEeprom()&&safeWrite281("tg",&t,sizeof(t));}}
  if(ok&&restoreAppearance)ok=appearanceWrite257(appearance);if(ok&&all)ok=syncWifiMirrorFromEeprom();if(ok&&all)ok=syncIntegrations281(b);if(ok&&restoreExtra)ok=backupExtraWrite116(extra);
  const bool writeBoard=ok&&all&&hasBoard;
  if(writeBoard)ok=board.write(board.localTouchMask());
  const bool writeLights=ok&&all&&hasLights;
  if(writeLights)ok=CaseLight::persist(lights);
  if(!ok&&!all){bool rollback=true;if(restoreHa)rollback=haWrite281(old.ha)&&safeWrite281("ha",&old.ha,sizeof(old.ha));if(restoreTg){TgSettings previous={};memcpy(&previous,old.eeprom+TG_ADDR,sizeof(previous));EEPROM.put(TG_ADDR,previous);bool restored=persistEeprom()&&safeWrite281("tg",&previous,sizeof(previous));rollback=rollback&&restored;}webServer.send(500,"application/json",rollback?"{\"ok\":false,\"rollback\":true}":"{\"ok\":false,\"rollback\":false}");return;}
  if(!ok){bool nvsRollback=writeBackupNvs(old);if(writeLights)nvsRollback=CaseLight::persist(cydSignals.enclosure.snapshot())&&nvsRollback;if(writeBoard)nvsRollback=previousBoard.write(board.localTouchMask())&&nvsRollback;if(restoreExtra)nvsRollback=backupExtraWrite116(oldExtra)&&nvsRollback;if(restoreAppearance)nvsRollback=appearanceWrite257(oldAppearance)&&nvsRollback;bool eepromRollback=writeBackupEeprom(old);if(eepromRollback)eepromRollback=syncWifiMirrorFromEeprom();bool mirrors=syncIntegrations281(old);webServer.send(500,"application/json",(nvsRollback&&eepromRollback&&mirrors)?"{\"ok\":false,\"rollback\":true}":"{\"ok\":false,\"rollback\":false}");return;}
  webServer.send(200,"application/json","{\"ok\":true,\"restart\":true}");delay(500);ESP.restart();
 });
}
