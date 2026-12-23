#pragma once
#include <Update.h>

#include <esp_ota_ops.h>
#include "ota_guard.h"

// Local HTTP maintenance only. No polling, no network traffic in normal work.
static const char otaVersionMarker271[]="DISTILLER_FW_VERSION:" DISTILLER_FIRMWARE_VERSION;
// Local OTA flags live in the sketch, before status serialization.
static size_t otaExpected=0, otaWritten=0;
static int otaHttpCode=400;
static const char* otaMessage="Выберите файл прошивки";

static bool otaOlderAllowed=false;
// Browser OTA: HTTPS terminates in the browser. Check the streamed bytes
// before Update.end can select the new boot partition. No TLS heap needed.
static bool otaShaActive131=false,otaVerified131=false;
static char otaExpectedSha131[65]={},otaExpectedVersion131[32]={};
static void otaClearDigest131(){

  otaShaActive131=false;otaVerified131=false;otaExpectedSha131[0]=otaExpectedVersion131[0]=0;
}
static bool otaDigestBegin131(const String& sha,const String& version){
  if(sha.length()!=64||version.length()==0||version.length()>=sizeof(otaExpectedVersion131))return false;
  for(size_t i=0;i<64;i++){char c=sha[i];if(!((c>='0'&&c<='9')||(c>='a'&&c<='f')))return false;}
  if(otaCompareVersion(version.c_str(),DISTILLER_FIRMWARE_VERSION)<=0)return false;
  sha.toCharArray(otaExpectedSha131,sizeof(otaExpectedSha131));version.toCharArray(otaExpectedVersion131,sizeof(otaExpectedVersion131));
  otaShaActive131=true;
  return true;
}
static constexpr bool otaAutoRollbackSupported116(){
#if defined(CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE) && CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE
  return true;
#else
  return false;
#endif
}
// 0 checking, 1 pending, 2 confirmed, 3 failed, 4 no trial image.
static void otaBootStart(){
  if(!otaAutoRollbackSupported116()){rollbackState117=4;return;}
  esp_ota_img_states_t state;
  esp_err_t err=esp_ota_get_state_partition(esp_ota_get_running_partition(),&state);
  if(err==ESP_ERR_NOT_FOUND || (err==ESP_OK && state!=ESP_OTA_IMG_PENDING_VERIFY))rollbackState117=4;
  else rollbackState117=(err==ESP_OK)?1:0; // A failed state read cannot authorize confirmation.
}
static void otaBootTick(){
  static uint32_t previous=0,retryAt=0;
  static const uint32_t started=bootStableAt;
  static uint8_t attempts=0;
  const uint32_t now=millis();
  if(rollbackState117==4){
    if(now-bootStableAt>=30000U)bootTraceStage=0;
    return;
  }
  if(rollbackState117==3||rollbackState117==2)return;
  if(now-started>=85000U){
    rollbackState117=3;
    addWebEvent("OTA: нет 30 секунд стабильной работы. Проверьте питание, сеть и NVS",1);
    return;
  }
  // No network client or sensor is required. An active AP or STA suffices.
  const bool healthy=settingsStorageReady && !eepromBatch && !settingsWriteFailures &&
                     webServerStarted && (wifiAPEnabled || homeWifiConnectedNow());
  if(!healthy || now-(previous?previous:bootStableAt)>5000U)bootStableAt=now;
  previous=now;
  if(now-bootStableAt<30000U || (attempts && now-retryAt<5000U))return;
  retryAt=now;
  otaBootStart();
  if(rollbackState117==4){bootTraceStage=0;return;}
  if(rollbackState117==1 && esp_ota_mark_app_valid_cancel_rollback()==ESP_OK){
    rollbackState117=2;bootTraceStage=0;
    addWebEvent("OTA: запуск новой прошивки подтверждён",0);
  }else if(++attempts>=3){
    rollbackState117=3;
    addWebEvent("OTA: запуск не подтверждён. Проверьте плату",1);
  }
}
// Independent preflight sample. USB and invalid ADC readings are unknown,
// never evidence of a good battery. A known critical level blocks writing.
static int otaPower(){
  if(!batteryEnabled())return -1;
  if(batteryCritical())return 0;
  float v=readBatteryAdcAverage()*BATTERY_ADC_SCALE*batteryCfg.calibration;
  if(!isfinite(v)||v<2.5f||v>4.5f)return -1;
  return v>batteryCriticalVoltage()?1:0;
}
static OtaMarkerScan otaScan;
static uint8_t otaHeader[36];static size_t otaHeaderUsed=0;
static size_t otaCapacity(){
  const esp_partition_t* part=esp_ota_get_next_update_partition(nullptr);
  return part && part!=esp_ota_get_running_partition()?part->size:0;
}
static bool otaIdle(){
  return (rollbackState117==2||rollbackState117==4) && !recoveryOnly && !cydCal.active && settingsStorageReady && !batteryCritical() && !onlineOtaBusy && cfg.processMode==0 && !tgBusy && !wifiTrial && !webWifiScanStarted && !apPendingAction && !otaRebootAt;
}
static void otaFail(int code,const char* msg){
  if(otaStarted)Update.abort();
  otaClearDigest131();
  const bool held=network117.owner()==NET_LOCAL117;network117.release(NET_LOCAL117);if(held&&!onlineOtaBusy)haPause116.store(false);otaStarted=false;otaComplete=false;otaHttpCode=code;otaMessage=msg;
}
// Not authentication: custom header prevents ordinary cross-origin HTML form uploads.
static bool otaRequestOk(){return sameOrigin117()&&webServer.header("X-OTA-Request")=="1";}
static void otaUpload(){
  HTTPUpload &u=webServer.upload();
  if(u.status==UPLOAD_FILE_START){
    if(otaSeen){otaFail(400,"Допускается только один файл");return;}
    otaClearDigest131();otaSeen=true;otaComplete=false;otaWritten=0;otaExpected=0;otaHeaderUsed=0;otaScan=OtaMarkerScan{};otaOlderAllowed=webServer.header("X-OTA-Older")=="1";
    if(!otaRequestOk()){otaFail(403,"Откройте штатную веб-панель для обновления");return;}
    if(!otaIdle()){otaFail(409,"Остановите процесс и дождитесь завершения сетевых операций");return;}
    size_t cap=otaCapacity();
    if(!cap){otaFail(409,"Нет раздела OTA. Прошейте через USB с Minimal SPIFFS");return;}
    const String size=webServer.header("X-OTA-Size");
    if(size.length()==0||size.length()>8){otaFail(400,"Не указан размер файла");return;}
    for(size_t i=0;i<size.length();++i)if(size[i]<'0'||size[i]>'9'){otaFail(400,"Некорректный размер");return;}
    otaExpected=strtoul(size.c_str(),nullptr,10);
    if(otaExpected<32768||otaExpected>cap||!u.filename.endsWith(".bin")){otaFail(400,"Недопустимый размер или формат файла");return;}
    const String expectedSha=webServer.header("X-OTA-SHA256"),expectedVersion=webServer.header("X-OTA-Version");
    if(expectedSha.length()||expectedVersion.length()){
      if(recoveryOnly||otaOlderAllowed||!otaDigestBegin131(expectedSha,expectedVersion)){otaFail(400,"Некорректная SHA-256 или версия интернет-обновления");return;}
      if(batteryCritical()){otaFail(409,"Подключите стабильное питание USB");return;}
    }
    if(!network117.acquire(NET_LOCAL117)){otaFail(409,"Сеть занята, повторите загрузку");return;}
    tgCloseSession(); // otaIdle() ruled out an active Telegram worker.
    haPause116.store(true);
    if(!recoveryOnly&&(eepromBatch||(EEPROM.dirty()&&!persistEeprom()))){otaFail(500,"Ошибка записи настроек во Flash. Обновление остановлено");return;}
    if(otaPower()==0){otaFail(409,"Критически низкое питание");return;}
    if(!Update.begin(otaExpected,U_FLASH)){otaFail(500,"Не удалось выделить ресурсы или начать запись Flash. Проверьте RAM и раздел OTA");return;}
    otaStarted=true;
    if(otaShaActive131 && !Update.setSHA256(otaExpectedSha131)){
      otaFail(500,"Ошибка инициализации SHA-256");
      return;
    }
    otaHttpCode=400;otaMessage="Незавершённая загрузка";
  }else if(u.status==UPLOAD_FILE_WRITE && otaStarted){
    if(u.currentSize>otaExpected-otaWritten){otaFail(400,"Размер не совпадает");return;}
    size_t pos=0;otaScan.feed(u.buf,u.currentSize);
    if(otaHeaderUsed<sizeof(otaHeader)){while(pos<u.currentSize&&otaHeaderUsed<sizeof(otaHeader))otaHeader[otaHeaderUsed++]=u.buf[pos++];if(otaHeaderUsed==sizeof(otaHeader)){if(!otaAppHeader(otaHeader,sizeof(otaHeader))){otaFail(400,"Нужен образ приложения ESP32 CYD, не bootloader или merged BIN");return;}if(Update.write(otaHeader,sizeof(otaHeader))!=sizeof(otaHeader)){otaFail(500,"Ошибка записи заголовка");return;}}}
    if(pos<u.currentSize&&Update.write(u.buf+pos,u.currentSize-pos)!=u.currentSize-pos){otaFail(500,"Ошибка записи Flash");return;}
    otaWritten+=u.currentSize;cydSignals.enclosure.uploadTick();yield();
  }else if(u.status==UPLOAD_FILE_END && otaStarted){
    if(otaWritten!=otaExpected||u.totalSize!=otaExpected){otaFail(400,"Файл получен не полностью");return;}
    if(!otaScan.result()[0]){otaFail(400,"Нужен файл приложения CYD8 или новее");return;}
    if(!otaOlderAllowed&&otaCompareVersion(otaScan.result(),DISTILLER_FIRMWARE_VERSION)<0){otaFail(409,"Старая или неопределённая версия: требуется отдельное подтверждение");return;}
    if(otaShaActive131){
      if(strcmp(otaScan.result(),otaExpectedVersion131)){otaFail(400,"SHA-256 или версия образа не совпадает. Старая прошивка сохранена");return;}
      if(batteryCritical()){otaFail(409,"Питание нестабильно. Старая прошивка сохранена");return;}
      otaVerified131=true;
    }
    otaComplete=true; // Commit only in final POST handler.
  }else if(u.status==UPLOAD_FILE_ABORTED){
    otaFail(400,"Передача прервана");otaSeen=false;
  }
}
static void otaRoutes(){
  webServer.on("/api/ota",HTTP_GET,[](){ snprintf(loopCurrentHttpUri,sizeof(loopCurrentHttpUri),"%s","/api/ota");
    const bool idle=otaIdle();const uint8_t owner=network117.owner();const bool fresh=webServer.arg("prepare")=="1"&&idle&&owner==NET_NONE117;
    const int power=fresh?otaPower():(batteryCritical()?0:batterySensorOk?1:-1);
    String j;j.reserve(480);j=F("{\"capacity\":");j+=String(otaCapacity());j+=",\"autoRollbackSupported\":";j+=otaAutoRollbackSupported116()?"true":"false";j+=",\"idle\":";j+=idle?"true":"false";j+=",\"version\":\"";j+=DISTILLER_FIRMWARE_VERSION;j+=F("\",\"marker\":\"");j+=otaVersionMarker271;j+=F("\",\"powerOk\":");j+=power<0?"null":power?"true":"false";
    j+=F(",\"powerFresh\":");j+=fresh&&power>=0?"true":"null";
    j+=F(",\"bootState\":");j+=String(rollbackState117);
    j+=F(",\"networkOwner\":");j+=String(owner);j+=F(",\"storageReady\":");j+=(recoveryOnly||(settingsStorageReady&&!eepromBatch))?"true":"false";
    j+=F(",\"heapFree\":");j+=String(ESP.getFreeHeap());j+=F(",\"maxFreeBlock\":");j+=String(ESP.getMaxAllocHeap());j+=F(",\"recovery\":");j+=recoveryOnly?"true":"false";
    j+=F(",\"bootId\":");j+=String(eventBoot);j+="}";
    webServer.sendHeader("Cache-Control","no-store");webServer.send(200,"application/json",j);
  });
  webServer.on("/api/ota",HTTP_POST,[](){ snprintf(loopCurrentHttpUri,sizeof(loopCurrentHttpUri),"%s","/api/ota");
    if(!otaRequestOk())otaFail(403,"Откройте штатную веб-панель для обновления");
    else if(otaStarted && otaComplete && otaIdle() && (!otaShaActive131||otaVerified131)){
      if(otaPower()==0)otaFail(409,"Критически низкое питание");
      else if(!otaCheckpoint281())otaFail(500,"Не удалось проверить копию настроек. Проверьте NVS");
      else if(historyMounted && ((historyCount&&!historySave())||!archiveSave256()))
        otaFail(500,"Ошибка сохранения истории перед OTA");
      else if(Update.end(false)){addWebEvent(otaVerified131?"OTA: SHA-256 проверена, перезапуск":"OTA: прошивка записана, перезапуск",0);otaClearDigest131();otaStarted=false;otaHttpCode=200;otaMessage="Обновление записано. Перезагрузка";otaRebootAt=millis()+1200UL;}
      else otaFail(500,"Образ отклонён или ошибка проверки Flash");
    }else if(otaStarted)otaFail(409,"Загрузка не завершена или контроллер занят");
    else if(!otaSeen)otaFail(400,"Файл не получен");
    String j="{\"ok\":";j+=otaHttpCode==200?"true":"false";j+=",\"message\":\"";j+=otaMessage;j+="\"}";
    webServer.sendHeader("Cache-Control","no-store");webServer.send(otaHttpCode,"application/json; charset=utf-8",j);
    otaClearDigest131();network117.release(NET_LOCAL117);otaSeen=false;otaComplete=false;otaHttpCode=400;otaMessage="Выберите файл прошивки";
  },otaUpload);
}
