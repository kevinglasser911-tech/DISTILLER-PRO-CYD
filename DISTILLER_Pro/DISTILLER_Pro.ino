#include <time.h>
#include <atomic>
#include "online_repo111.h"
#include "stability116.h"
#include "stability117.h"
#include "tft_night.h"
#include "settings_guard110.h"
#include "sensor_link112.h"
#include "StorageTypes.h" // Типы EEPROM до автопрототипов Arduino IDE
#include "DisplayTypes.h" // Типы TFT до автоматических прототипов Arduino IDE
#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7789.h>
#include "tft_compact113.h"
#include "tft_font130.h"
#include <U8g2_for_Adafruit_GFX.h>
#include <OneWire.h>
#include <DallasTemperature.h>
#include "verified_eeprom119.h"
#include <Preferences.h>
#include <nvs.h>
#include <esp_err.h>
#include <memory>
#include <utility>
#include <esp_partition.h>
#include <esp_ota_ops.h>
#include <new>
#include <math.h>
#include <string.h>
#include <stdlib.h>
#include <WiFi.h>
#include <lwip/sockets.h>
#include <errno.h>
#include <esp_timer.h>
#include <WebServer.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <esp_system.h>
#include <esp_wifi.h>
#include <esp_attr.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/queue.h>
#if !defined(CONFIG_IDF_TARGET_ESP32)
#error Select ESP32 Dev Module
#endif
static uint32_t chipId32(){return (uint32_t)ESP.getEfuseMac();}
static unsigned heapFragmentation(){uint32_t h=ESP.getFreeHeap();return h?100U-(uint32_t)((uint64_t)ESP.getMaxAllocHeap()*100U/h):0;}


// Sample scheduled task occupancy on the single-core C3. Not exact CPU cycle accounting.
// The tick ISR must remain safe with the flash cache disabled (including OTA).
#if INCLUDE_xTaskGetIdleTaskHandle && INCLUDE_xTaskGetCurrentTaskHandle && !configUSE_TICKLESS_IDLE
#include <esp_freertos_hooks.h>
#include <esp_memory_utils.h>
static DRAM_ATTR TaskHandle_t healthIdleTask=nullptr;
static DRAM_ATTR volatile uint32_t healthTicks=0, healthBusyTicks=0;
static portMUX_TYPE healthMux=portMUX_INITIALIZER_UNLOCKED;
static bool healthCpuAvailable=false;
static uint32_t healthLastMs=0,healthPrevTicks=0,healthPrevBusy=0;
static int healthCpuPercent=-1;
static void IRAM_ATTR healthTickHook(){
  if(xTaskGetCurrentTaskHandle()!=healthIdleTask)healthBusyTicks=healthBusyTicks+1;
  healthTicks=healthTicks+1;
}
static void healthCpuBegin(){
  if(!esp_ptr_in_iram(reinterpret_cast<const void*>(xTaskGetCurrentTaskHandle)))return;
  healthIdleTask=xTaskGetIdleTaskHandle();
  if(!healthIdleTask)return;
  healthLastMs=millis();
  healthCpuAvailable=esp_register_freertos_tick_hook_for_cpu(healthTickHook,0)==ESP_OK;
}
static void healthCpuSample(){
  if(!healthCpuAvailable)return;
  const uint32_t now=millis();
  if(now-healthLastMs<2000U)return;
  portENTER_CRITICAL(&healthMux);
  const uint32_t ticks=healthTicks,busy=healthBusyTicks;
  portEXIT_CRITICAL(&healthMux);
  const uint32_t dt=ticks-healthPrevTicks,db=busy-healthPrevBusy;
  healthPrevTicks=ticks;healthPrevBusy=busy;healthLastMs=now;
  healthCpuPercent=dt>=10U&&db<=dt?int((uint64_t(db)*100U+dt/2U)/dt):-1;
}
static int healthCpuValue(){return healthCpuAvailable?healthCpuPercent:-1;}
#else
static void healthCpuBegin(){}
static void healthCpuSample(){}
static int healthCpuValue(){return -1;}
#endif

#define DISTILLER_FIRMWARE_VERSION "V1.1.36-CYD7"
#define DISTILLER_DEVICE_MODEL "ESP32-2432S028R"

// ESP32-2432S028R: explicit GPIO mapping; avoid boot straps 2/8/9.
#define TFT_CS 15
#define TFT_DC 2
#define TFT_RST -1 // dedicated display reset
#define TFT_SCK 14
#define TFT_MOSI 13
#define ONE_WIRE_PIN 27
#define BATTERY_ADC_PIN 35
// CYD 2USB: ST7789 on the display SPI bus
#include <XPT2046_Touchscreen.h>
SPIClass touchBus(HSPI);
XPT2046_Touchscreen panel(33);
Adafruit_ST7789 tftWide113(TFT_CS, TFT_DC, TFT_RST);
Adafruit_ST7735 tftSmall113(TFT_CS, TFT_DC, TFT_RST);
TftCompact113 tftCompact113(tftSmall113);
static Adafruit_GFX* activeTft113=&tftWide113;
#define tft (*activeTft113) // common GFX surface; native path unchanged for ST7789
static TftHardware113 tftHardwareActive113, tftHardwareSaved113;
static void tftHardwareLoad113(){Preferences p;if(p.begin("dp113-tft",true)){tftHardwareSaved113=tftHardwareUnpack113(p.getUInt("profile",0));p.end();}tftHardwareActive113=tftHardwareSaved113;}
static bool tftHardwareSave113(const TftHardware113& next){Preferences p;if(!p.begin("dp113-tft",false))return false;uint32_t packed=tftHardwarePack113(next);bool ok=p.putUInt("profile",packed)==sizeof(uint32_t)&&p.getUInt("profile",0)==packed;p.end();if(ok)tftHardwareSaved113=next;return ok;}

U8G2_FOR_ADAFRUIT_GFX u8g2;
U8G2_FOR_ADAFRUIT_GFX compactFont113;

OneWire oneWire(ONE_WIRE_PIN);
DallasTemperature sensors(&oneWire);

const char *processModes[] = {"ОЖИДАНИЕ", "НАГРЕВ", "ОТБОР", "ОХЛАЖДЕНИЕ"};

// ---------- ТЁМНАЯ ПРОМЫШЛЕННАЯ ТЕМА (как в макете) ----------
// Глубокий графитовый фон, тёмные карточки, бирюзовые рабочие акценты.
// Цвета RGB565 для ST7789.
#define BLACK    0x0863  // RGB565: глубокий графит #08131B
#define WHITE    0xF7DF  // RGB565: мягкий белый #F7FAFC
#define CYAN     0x5F1A  // RGB565: премиальная мята #5CE6C8
#define GREEN    0x6F56  // RGB565: зелёный #6BE3A5
#define ORANGE   0xFD6A  // RGB565: шампань #FFB96B
#define RED      0xF986  // RGB565: аварийный коралл #FF6678
#define GRAY     0x9D76  // RGB565: вторичный текст #9EAFBA
#define BLUE     0x65BF  // RGB565: холодный синий #66B8FF
#define YELLOW   0xFE8A  // RGB565: золотой #FFD16B
#define PANEL    0x112A  // RGB565: карточки #14232E
#define HEADER   0x0926  // RGB565: верхняя панель #0B1922
#define SELECTED 0x1A0D  // RGB565: выбранная строка #1A3B45
#define BORDER   0x2A0D  // RGB565: границы #29404B

// ---------- EEPROM ----------
#define EEPROM_SIZE 1024
static VerifiedEeprom119<EEPROM_SIZE> settingsEeprom119;
#define EEPROM settingsEeprom119
static const int RESET_SCHEMA_ADDR=1020;
static const uint32_t RESET_SCHEMA_MAGIC=0x54433242UL;
static bool settingsStorageReady=false;
static void storageNote119(const char* area,esp_err_t err);
static const char* checkpointStage119="not attempted";
static uint32_t checkpointMs119=0;
static const char* historyState119="not attempted";
// Stable NVS namespace; never change names on version updates.
static bool safeRead281(const char* key,void* data,size_t n){Preferences p;if(!p.begin("dp28-safe",true))return false;bool ok=p.getBytesLength(key)==n&&p.getBytes(key,data,n)==n;p.end();return ok;}
static bool storageBlob119(const char* ns,const char* key,const void* data,size_t n){
  char area[48];snprintf(area,sizeof(area),"%s/%s",ns,key);
  std::unique_ptr<uint8_t[]> check(new(std::nothrow) uint8_t[n]);if(!check){storageNote119(area,ESP_ERR_NO_MEM);return false;}
  nvs_handle_t h;esp_err_t e=nvs_open(ns,NVS_READWRITE,&h);if(e!=ESP_OK){storageNote119(area,e);return false;}
  size_t len=n;e=nvs_get_blob(h,key,check.get(),&len);
  if(e==ESP_OK&&len==n&&!memcmp(check.get(),data,n)){nvs_close(h);return true;}
  if(e!=ESP_OK&&e!=ESP_ERR_NVS_NOT_FOUND&&e!=ESP_ERR_NVS_INVALID_LENGTH){nvs_close(h);storageNote119(area,e);return false;}
  e=nvs_set_blob(h,key,data,n);if(e==ESP_OK)e=nvs_commit(h);nvs_close(h);
  if(e==ESP_OK){e=nvs_open(ns,NVS_READONLY,&h);if(e==ESP_OK){len=n;e=nvs_get_blob(h,key,check.get(),&len);nvs_close(h);if(e==ESP_OK&&(len!=n||memcmp(check.get(),data,n)))e=ESP_FAIL;}}
  if(e!=ESP_OK)storageNote119(area,e);
  return e==ESP_OK;
}
static bool safeWrite281(const char* key,const void* data,size_t n){return storageBlob119("dp28-safe",key,data,n);}
static bool safeClear281(){Preferences p;if(!p.begin("dp28-safe",false))return false;bool ok=p.clear();p.end();return ok;}

// RTC marker is diagnostic only; no flash writes on every boot.
RTC_NOINIT_ATTR static uint32_t bootTraceMagic;
RTC_NOINIT_ATTR static uint32_t bootTraceStage;
RTC_NOINIT_ATTR static uint32_t radioTestRequest;
static const uint32_t RADIO_TEST_MAGIC=0x52414434UL;
static uint8_t radioReportCount=0;
static uint32_t radioReportAt=0;
static const uint32_t BOOT_TRACE_MAGIC=0x54434235UL;
static bool recoveryOnly=false;
static bool onlineOtaBusy=false; // main loop only
// Local upload state declared before status JSON and Arduino generated prototypes.
static bool otaStarted=false, otaComplete=false, otaSeen=false;
static uint32_t otaRebootAt=0;
static std::atomic<bool> haPause116{false}, haActive116{false};
static NetGate117 network117;
static RamPolicy117 ram117;
static uint32_t previousStage117=0;
static uint8_t resetCode117=0,rollbackState117=0;
struct BootEntry117 {uint32_t stage;uint8_t reason;uint8_t pad[3];};
struct BootHistory117 {uint32_t magic;uint8_t count,head;uint8_t pad[2];BootEntry117 items[8];};
RTC_NOINIT_ATTR static BootHistory117 bootHistory117;
static void recordBoot117(uint8_t reason,uint32_t stage){if(bootHistory117.magic!=0x44503137UL||bootHistory117.count>8||bootHistory117.head>=8||reason==ESP_RST_POWERON){memset(&bootHistory117,0,sizeof(bootHistory117));bootHistory117.magic=0x44503137UL;}bootHistory117.items[bootHistory117.head]={stage,reason,{0,0,0}};bootHistory117.head=(bootHistory117.head+1)%8;if(bootHistory117.count<8)++bootHistory117.count;}

static const char* resetText117(uint8_t code){switch(code){case ESP_RST_POWERON:return "power on";case ESP_RST_SW:return "software restart";case ESP_RST_PANIC:return "panic";case ESP_RST_INT_WDT:return "interrupt watchdog";case ESP_RST_TASK_WDT:return "task watchdog";case ESP_RST_WDT:return "watchdog";case ESP_RST_BROWNOUT:return "brownout";case ESP_RST_DEEPSLEEP:return "deep sleep";default:return "other / unknown";}}

static bool onlineOtaWriting=false; // main-loop flag: only installation locks editing
static uint32_t recoveryStage=0;
static uint32_t recoveryRetryAt=0;
static uint32_t bootStableAt=0;
static void bootStage(uint32_t stage,const char* label){
  bootTraceMagic=BOOT_TRACE_MAGIC;bootTraceStage=stage;
  Serial.printf("BOOT %lu: %s; heap=%lu\n",(unsigned long)stage,label,(unsigned long)ESP.getFreeHeap());
}
#define SETTINGS_MAGIC 0x82661032UL
#define SETTINGS_MAGIC_OLD 0x82661031UL

struct Settings {
  uint32_t magic;
  uint8_t address1[8];
  uint8_t address2[8];
  char name1[25];
  char name2[25];
  float alarm1;       // аварийный порог канала 1
  float alarm2;       // аварийный порог канала 2
  float warning1;     // порог предупреждения канала 1
  float warning2;     // порог предупреждения канала 2
  float offset1;      // калибровочная поправка канала 1
  float offset2;      // калибровочная поправка канала 2
  uint8_t processMode; // 0 ожидание, 1 нагрев, 2 отбор, 3 охлаждение
};
Settings cfg;
// Ревизия конфигурации: общая форма не перезаписывает свежие изменения из другой вкладки/TFT.
uint32_t settingsRevision = 1;
void bumpSettingsRevision() { if (++settingsRevision == 0) settingsRevision = 1; }


// AP сохраняет прежние имя и пароль. Домашняя сеть хранится отдельно от cfg,
 // чтобы обновление V2 не затрагивало калибровки и адреса датчиков.
WebServer webServer(80);
bool wifiAPEnabled = false;
bool webServerStarted = false;
bool wifiStaConfigured = false;
bool wifiStaConnected = false;
String homeSSID, homePassword;
unsigned long wifiConnectStarted = 0;
uint8_t homeBssid[6] = {0};
int homeChannel = 1;
bool homeNetworkFound = false;
bool webWifiScanStarted = false;
String trialSSID, trialPassword;
bool wifiTrial = false, trialStarted = false, apManual = false, apManualOff = false;
uint32_t apEmptyAt = 0;
uint32_t trialAt = 0, trialGoodAt = 0, offlineAt = 0, onlineAt = 0, apAttemptAt = 0;
String wifiResult = "idle";
uint8_t trialAttempt = 0;
uint32_t trialAttemptAt = 0;
IPAddress trialGoodIp(0,0,0,0);
static const uint8_t WIFI_TRIAL_MAX_ATTEMPTS = 3;
static const uint32_t WIFI_TRIAL_ATTEMPT_MS = 22000UL;
static const uint32_t WIFI_TRIAL_STABLE_MS = 3000UL;
static const uint32_t WIFI_TRIAL_TOTAL_MS = 75000UL;

unsigned long webWifiScanStartMs = 0;
uint32_t minFreeHeap = 0xFFFFFFFFUL;
char wifiApSsid[33] = "THERMO-CONTROL";
char wifiApPassword[64] = "";
bool apAutoStart = false;
uint16_t webUpdateIntervalMs = 2000;
static const int AP_PREFS_ADDR = 256;
static const int SENSOR3_STORE_ADDR = 384;
// Separate EEPROM field; preserve all pre-existing ROM / Wi-Fi / display settings.
static const int THIRD_MONITOR_PREF_ADDR = 496; // 496..500, after DisplayPrefsStore
static const uint32_t THIRD_MONITOR_PREF_MAGIC = 0x334D4F4EUL;
uint8_t sensorMask=0, sensorKnownMask=0;
uint8_t busRoms[8][8]; uint8_t busRomCount=0;
unsigned long sensorGraceUntil[3]={0,0,0};

// Отсутствие резервного третьего датчика не считается аварией после краткого подключения.

static const int WEB_PREFS_ADDR = 448; // свободная область EEPROM после настроек третьего датчика
static const int BATTERY_PREFS_ADDR = 360; // 24 байта между AP prefs и Sensor3Store
static const uint32_t WEB_PREFS_MAGIC = 0x57425034UL;
static const uint32_t WEB_PREFS_MAGIC_V28 = 0x57425033UL;
static const uint32_t WEB_PREFS_MAGIC_V21 = 0x57425032UL;
static const uint32_t SENSOR3_STORE_MAGIC = 0x53334433UL;
static const uint32_t AP_PREFS_MAGIC = 0x41505033UL;
struct ApPrefsStore {
  uint32_t magic;
  char ssid[33];
  char password[64];
  uint8_t autoStart;
  uint16_t updateIntervalMs;
};
static const int WIFI_STORE_ADDR = 128;
static const int FONT_STORE_ADDR = 240;
static const uint32_t WIFI_STORE_MAGIC = 0x57494632UL;
static bool validWifiStore(const WifiStore& ws);
static bool syncWifiMirror(const WifiStore& ws);
uint8_t displayFontChoice = 0;
struct WebPrefsStore { uint32_t magic; uint8_t displaySensorCount; uint8_t dashboardVisibleMask; uint8_t dashboardOrder[5]; uint8_t primaryChannel; uint8_t smartOrder; };
static_assert(sizeof(WebPrefsStore)<=20,"WebPrefs must not overlap display settings");
uint8_t displaySensorCount = 3;
uint8_t displayPrimaryChannel = 0;  // 0: первый найденный, 1..3: закрепить канал при одном датчике
// TFT 320x240 ST7789 не имеет управляемого GPIO подсветки в этой схеме.
// Яркость и сон регулируют цвет пикселей; физическая подсветка остаётся включена.
static const uint32_t DISPLAY_PREFS_MAGIC = 0x44535036UL;
static const int DISPLAY_PREFS_ADDR = 468; // 468..487 внутри EEPROM 512, после WEB 448..459
struct DisplayPrefsStore {
  uint32_t magic;
  uint8_t theme, accent, layout, brightness, autoDim, sleepCode, returnCode;
  uint8_t showIp, showWifi, showBattery, showTimer, blinkAlarm, animations;
};
DisplayPrefsStore screenCfg = {DISPLAY_PREFS_MAGIC, 0,0,0,0,0,0,2,1,1,1,1,1,0}; // autoDim off for new/reset settings; preserve stored preferences
// 488..495 was unused. Preserve all old offsets and full255 backup size.
static const int TFT_NIGHT_ADDR=488;
static TftNightPrefs tftNight={TFT_NIGHT_MAGIC,0,22,7,0};
static bool tftNightActive=false;
static uint8_t effectiveTftTheme(){return tftNightActive?1:screenCfg.theme;}
unsigned long lastUiActivity = 0;
bool screenBlanked = false;
bool screenAutoDim = false;
int8_t shownScreenDim = -1;

uint8_t dashboardVisibleMask = 0x3F; // sensors, network, battery, process, analytics, self-diagnostics
uint8_t dashboardOrder[6] = {5,0,3,2,1,4};
void resetDashboardPrefs() { dashboardVisibleMask = 0x3F; const uint8_t defaults[6]={5,0,3,2,1,4}; memcpy(dashboardOrder,defaults,6); }


// Настройки аккумулятора хранятся в свободном диапазоне EEPROM 360..383.
static const uint32_t BATTERY_PREFS_MAGIC = 0x42545432UL;
// Previously unused EEPROM bytes, preserved by full255 backups. Old firmware ignores them.
static const int BATTERY_CAL_DATE_ADDR=376;
struct BatteryCalDate {uint32_t magic,epoch;};
static const uint32_t BATTERY_CAL_DATE_MAGIC=0x42434432UL;
BatteryPrefsStore batteryCfg = {BATTERY_PREFS_MAGIC, 1.0f, 3.30f, 1, {0,0,0}};

struct Sensor3Store {
  uint32_t magic;
  uint8_t address[8];
  char name[25];
  float warning;
  float alarm;
  float offset;
};
Sensor3Store sensor3Cfg;
static_assert(sizeof(Settings)<=WIFI_STORE_ADDR,"Settings overlap Wi-Fi");
static_assert(WIFI_STORE_ADDR+sizeof(WifiStore)<=FONT_STORE_ADDR,"Wi-Fi overlap font");
static_assert(AP_PREFS_ADDR+sizeof(ApPrefsStore)<=BATTERY_PREFS_ADDR,"AP overlap battery");
static_assert(BATTERY_PREFS_ADDR+sizeof(BatteryPrefsStore)<=BATTERY_CAL_DATE_ADDR,"Battery overlap date");
static_assert(BATTERY_CAL_DATE_ADDR+sizeof(BatteryCalDate)<=SENSOR3_STORE_ADDR,"Battery date overlap sensor3");
static_assert(SENSOR3_STORE_ADDR+sizeof(Sensor3Store)<=WEB_PREFS_ADDR,"Sensor3 overlap web");
static_assert(WEB_PREFS_ADDR+sizeof(WebPrefsStore)<=DISPLAY_PREFS_ADDR,"Web overlap TFT");
static_assert(DISPLAY_PREFS_ADDR+sizeof(DisplayPrefsStore)<=TFT_NIGHT_ADDR,"TFT overlap night");
static_assert(TFT_NIGHT_ADDR+sizeof(TftNightPrefs)<=THIRD_MONITOR_PREF_ADDR,"Night overlap monitor");

struct LegacySettings {
  uint32_t magic;
  uint8_t address1[8];
  uint8_t address2[8];
  char name1[25];
  char name2[25];
  float alarm1;
  float alarm2;
};

// ---------- ТЕМПЕРАТУРЫ ----------
float temp1 = DEVICE_DISCONNECTED_C;
float temp2 = DEVICE_DISCONNECTED_C;
float temp3 = DEVICE_DISCONNECTED_C;
bool sensor1Found = false;
bool sensor2Found = false;
bool sensor3Found = false;
bool sensorReadOk[3] = {false,false,false};
uint8_t sensorReadFailures[3] = {0,0,0};
static SensorLink112 sensorLink112[3];
static uint32_t sensorSampleSeq110=0;
static bool sensorSampleValid110[3]={};
static float sensorSampleRaw110[3]={NAN,NAN,NAN};
uint8_t sensorMissingScans[3] = {0,0,0};
uint8_t detectedSensorCount = 0; // число устройств по свежему поиску OneWire, не кэш DallasTemperature
unsigned long lastValidRead1 = 0, lastValidRead2 = 0, lastValidRead3 = 0;
int8_t lastEventState3 = -1;
// Лимитируем только запись в журнал; счётчик замедлений не подавляется.
unsigned long lastLoopStallEvent = 0;
bool loopStallEventWritten = false;
uint32_t loopLastSlowGapMs = 0;
static int64_t loopLastSlowAtUs=0;
static bool loopSlowRecent282(){return loopLastSlowAtUs>0 && esp_timer_get_time()-loopLastSlowAtUs<300000000LL;}
const char *loopLastSlowSource = "—";
char loopLastSlowHttpUri[48] = "—";
// Время компонентов ПРЕДЫДУЩЕГО прохода, чтобы атрибутировать gap следующего.
uint32_t loopPrevHttpMs = 0, loopPrevWifiMs = 0, loopPrevSensorMs = 0;
uint32_t loopPrevTelemetryMs = 0, loopPrevMenuMs = 0, loopPrevDisplayMs = 0;
uint32_t loopPrevDurationMs = 0, loopPrevTelegramMs = 0, loopPrevFlashMs = 0;
char loopPrevHttpUri[48] = "/";
unsigned long lastScan = 0;
unsigned long lastConversion = 0;
unsigned long conversionStarted = 0;
bool conversionPending = false;
bool sensorScanRequested = false;

// ---------- ЭКРАН ----------
float shownTemp1 = 999.0f;
float shownTemp2 = 999.0f;
float shownTemp3 = 999.0f;
bool shownSensor1 = false;
bool shownSensor2 = false;
bool shownChannel1 = false;
bool shownChannel2 = false;
int8_t shownState[3] = {-1,-1,-1};
static bool shownStale112[3]={};
char shownNames[3][25] = {{0},{0},{0}};
unsigned long lastDisplay = 0;
unsigned long shownTimerSecond = 0xFFFFFFFFUL;

// ---------- СТРАНИЦЫ ----------
enum Page { PAGE_MAIN, PAGE_MENU, PAGE_SUBMENU, PAGE_ALARM, PAGE_OFFSET, PAGE_MODE, PAGE_BATTERY, PAGE_DISPLAY, PAGE_CHANNEL_DETAIL, PAGE_DISPLAY_GROUP, PAGE_DISPLAY_CHOICE, PAGE_TIMER_RESET, PAGE_SYSTEM_INFO, PAGE_REBOOT, PAGE_SIGNALS, PAGE_DISPLAY_TOUCH };
Page page = PAGE_MAIN;
DeferredPagePaint deferredPaint = PAINT_NONE;
uint8_t deferredRow = 0;
static uint16_t deferredDrawn117=0;
void queuePaint(DeferredPagePaint kind) { deferredPaint=kind; deferredRow=0; deferredDrawn117=0; }

int menuPosition = 0;
int alarmChannel = 0;
uint32_t tftDraftRevision=0;
static bool menuScanPending=false;
static bool scheduleTftRestart();
int menuTop = 0;
int submenuPosition = 0;
int submenuTop = 0;
uint8_t batteryMenuItem = 0;
uint8_t displayMenuItem = 0;
uint8_t displayGroup = 0; // оформление / карточки / поведение / индикаторы
uint8_t displayGroupItem = 0; // 0..3 опции, 4 назад
uint8_t displayChoiceOption = 0;
uint8_t displayChoiceItem = 0; // индекс варианта, последний — назад
uint8_t timerResetChoice = 1; // 0 подтвердить, 1 отменить (безопасное значение)
bool batteryEditing = false;
BatteryPrefsStore batteryDraft;
static uint32_t batteryRevision=1;
static void resetBatteryMeasurements();
static bool batteryLow();
static float batteryCriticalVoltage();
static bool batteryCritical();
static void batterySummary(char *out,size_t size);
static bool commitBatteryPrefs(const BatteryPrefsStore& next,bool calibrated=false);
uint8_t valueFocus = 0; // 0 = значение, 1 = сохранить, 2 = назад
bool valueEditing = false;
float valueDraft = 0;
uint8_t modeFocus = 0;
bool modeEditing = false;
uint8_t modeDraft = 0;
bool editingWarning = false;
unsigned long processElapsed = 0;
unsigned long processStarted = 0;

bool processTimerRunning = false;

// ---------- WEB TELEMETRY: история и журнал в RAM ----------
// Температуры хранятся в десятых долях градуса: экономия 6 байт на точку.
// INT16_MIN означает отсутствие корректного измерения.
struct HistoryPoint { uint32_t seconds; int16_t t1; int16_t t2; int16_t t3; };
static const int16_t HISTORY_INVALID = INT16_MIN;
static const uint16_t HISTORY_CAPACITY = 121; // 60 минут при шаге 30 секунд
static const uint32_t HISTORY_INTERVAL_MS = 30000UL; // без изменения опроса DS18B20
HistoryPoint historyData[HISTORY_CAPACITY];
uint16_t historyHead = 0, historyCount = 0;
static_assert(sizeof(HistoryPoint)==12,"Unexpected history layout");
static uint32_t historyClockOffset=0;
static bool historyMounted=false,historyRestored=false,historyWriteFailed=false;
static uint32_t historySeq=0,historySavedAt=0,historyLastAttempt=0,historyWriteMs=0;
static uint32_t historyClockSecondsAt(uint32_t now){static uint32_t previous=0;static uint64_t elapsed=0;elapsed+=(uint32_t)(now-previous);previous=now;return historyClockOffset+(uint32_t)(elapsed/1000ULL);}
static uint32_t historyClockSeconds(){return historyClockSecondsAt(millis());}
static uint32_t configEpoch=1;
static uint32_t settingsWriteFailures=0;
static bool eepromBatch=false;
static bool wifiIndependent124=false,wifiPrimaryPending124=false;
// Storage errors are never hidden by a successful RAM-only update. No auto-erase.
static char storageLastError118[160]="",wifiStorageError118[192]="";
static esp_err_t storageLastCode119=ESP_OK;
static void storageNote119(const char* area,esp_err_t err){
  storageLastCode119=err;
  nvs_stats_t st={};const esp_err_t stats=nvs_get_stats("nvs",&st);
  if(stats==ESP_OK)snprintf(storageLastError118,sizeof(storageLastError118),"%s: %s; NVS free=%lu/%lu",area,esp_err_to_name(err),(unsigned long)st.free_entries,(unsigned long)st.total_entries);
  else snprintf(storageLastError118,sizeof(storageLastError118),"%s: %s; NVS stats: %s",area,esp_err_to_name(err),esp_err_to_name(stats));
  Serial.println(storageLastError118);
}
static void storageFailure118(const char* area,esp_err_t err){++settingsWriteFailures;storageNote119(area,err);}
static void storageReply118(){
  String msg=String("Ошибка записи Flash. ")+storageLastError118;
  webServer.send(500,"application/json; charset=utf-8",String("{\"ok\":false,\"error\":\"")+msg+"\"}");
}
static bool persistEeprom(){if(eepromBatch)return true;const bool changed=EEPROM.dirty();bool ok=settingsStorageReady && EEPROM.commit();if(ok){wifiPrimaryPending124=false;if(changed)++configEpoch;}else storageFailure118(EEPROM.stage(),settingsStorageReady?EEPROM.error():ESP_ERR_INVALID_STATE);return ok;}
// Preserve Preferences key types and names. Report the actual NVS error, and
// verify after commit. An unchanged field never causes a Flash write.
static esp_err_t storageString118(nvs_handle_t h,const char* key,const char* next){
  char value[385];size_t n=sizeof(value);esp_err_t err=nvs_get_str(h,key,value,&n);
  if(err==ESP_OK&&!strcmp(value,next))return ESP_OK;
  if(err!=ESP_OK&&err!=ESP_ERR_NVS_NOT_FOUND&&err!=ESP_ERR_NVS_INVALID_LENGTH)return err;
  err=nvs_set_str(h,key,next);if(err!=ESP_OK)return err;
  err=nvs_commit(h);if(err!=ESP_OK)return err;
  n=sizeof(value);err=nvs_get_str(h,key,value,&n);return err!=ESP_OK?err:strcmp(value,next)?ESP_FAIL:ESP_OK;
}
static esp_err_t storageTheme118(nvs_handle_t h,uint8_t next){
  uint8_t value=255;esp_err_t err=nvs_get_u8(h,"theme",&value);
  if(err==ESP_OK&&value==next)return ESP_OK;
  if(err!=ESP_OK&&err!=ESP_ERR_NVS_NOT_FOUND)return err;
  err=nvs_set_u8(h,"theme",next);if(err!=ESP_OK)return err;
  err=nvs_commit(h);if(err!=ESP_OK)return err;
  err=nvs_get_u8(h,"theme",&value);return err!=ESP_OK?err:value!=next?ESP_FAIL:ESP_OK;
}
static bool finishEepromBatch(){eepromBatch=false;return persistEeprom();}
static bool checkEepromWrite(uint32_t before){if(before==settingsWriteFailures)return true;webServer.send(500,"application/json; charset=utf-8","{\"ok\":false,\"error\":\"Ошибка записи Flash: значения в RAM могли измениться, проверьте настройки и повторите сохранение\"}");return false;}

static char customTitle[49]="DISTILLER PRO", customSubtitle[65]="Stable", customBuild[33]="", customVersion[25]="";
static uint8_t webTheme=0;
static bool titleChanged=true;
static void loadPersonalization(){
  Preferences p; if(!p.begin("dp25-ui",true))return;
  p.getString("title","DISTILLER PRO").toCharArray(customTitle,sizeof(customTitle));
  p.getString("subtitle","Stable").toCharArray(customSubtitle,sizeof(customSubtitle));
  p.getString("build","").toCharArray(customBuild,sizeof(customBuild));
  p.getString("version","").toCharArray(customVersion,sizeof(customVersion));
  webTheme=p.getUChar("theme",0); if(webTheme>7)webTheme=0; p.end();
}

unsigned long lastHistorySample = 0;
float sessionMaxTemp[3] = {NAN,NAN,NAN};
static uint32_t eventBoot=0, eventRevision=0;
struct EventItem { uint32_t seconds, epoch, boot; char text[160]; uint8_t level; };
static const uint8_t EVENT_CAPACITY = 40; // последние события, кольцевой буфер
EventItem eventData[EVENT_CAPACITY];
uint8_t eventHead = 0, eventCount = 0;
int8_t lastEventState1 = -1, lastEventState2 = -1;
uint8_t lastEventMode = 255;

// Архив сегментов процесса в RAM (последние 8 записей; без RTC время указано от старта ESP).
struct ProcessRecord { uint32_t startedAt; uint32_t duration; uint8_t mode; float peak1; float peak2; float peak3; };
static const uint8_t PROCESS_ARCHIVE_CAPACITY = 8;
ProcessRecord processArchive[PROCESS_ARCHIVE_CAPACITY];
uint8_t processArchiveHead = 0, processArchiveCount = 0;
bool processArchiveActive = false;
uint32_t processArchiveStarted = 0;

float processArchivePeak1 = NAN, processArchivePeak2 = NAN, processArchivePeak3 = NAN;

// V16: архив полных запусков (от первого ненулевого режима до возврата в ожидание).
struct RunRecord { uint32_t startedAt; uint32_t duration; float peak1; float peak2; float peak3; };
static const uint8_t RUN_ARCHIVE_CAPACITY = 4;
RunRecord runArchive[RUN_ARCHIVE_CAPACITY];
uint8_t runArchiveHead=0, runArchiveCount=0;
bool runArchiveActive=false;
uint32_t runArchiveStarted=0;
float runArchivePeak1=NAN, runArchivePeak2=NAN, runArchivePeak3=NAN;



// ---------- V16: автоэтапы, Wi-Fi recovery, health ----------

enum AutoStage : uint8_t { STAGE_STANDBY, STAGE_HEATING, STAGE_STABILIZING, STAGE_COLLECTION, STAGE_COOLING, STAGE_SENSOR_WAIT };
AutoStage autoStage = STAGE_STANDBY;
AutoStage lastAutoStage = (AutoStage)255;
float previousStageTemp = NAN;
unsigned long previousStageSample = 0;
float stageRateCMin = 0.0f;
int8_t previousStageSensor = -1;
uint32_t stageChanges = 0;

uint32_t wifiReconnectCount = 0;
uint32_t wifiDisconnectCount = 0;
uint32_t wifiLastConnectedAt = 0;
uint32_t wifiLastDisconnectedAt = 0;
unsigned long wifiNextRetryAt = 0;
uint8_t wifiRetryExponent = 0;
bool wifiWasConnected = false;
// Фильтр кратковременных колебаний статуса STA: не считаем Wi-Fi потерянным
// из-за одиночного WL_DISCONNECTED во время переподключения SDK.
bool wifiCandidateConnected = false;
bool wifiStateInitialized = false;
unsigned long wifiCandidateSince = 0;
static const uint32_t WIFI_STATE_DEBOUNCE_MS = 3000UL;

bool homeWifiConnectedNow() {
  if(!wifiStaConfigured && !wifiTrial) return false;
  const wl_status_t status = WiFi.status();
  if (status == WL_CONNECTED) {
    const IPAddress ip=WiFi.localIP();
    return ip != IPAddress(0,0,0,0) && (!(WiFi.getMode() & WIFI_AP) || ip != WiFi.softAPIP());
  }
  return false;
}

unsigned long loopLastStart = 0;
uint32_t loopMaxGapMs = 0;
uint32_t loopSlowCount = 0;
uint32_t loopOver100=0,loopOver500=0,loopOver1000=0;
uint32_t loopCount = 0;
uint32_t loopMaxDurationMs = 0;
unsigned long loopCurrentStart = 0;
// Диагностика длительности участков loop(): только измерение времени, без изменения логики.
uint32_t loopMaxWebMs = 0;
uint32_t loopMaxHttpClientMs = 0;
static uint32_t jsonQueued115=0,jsonAborted115=0,jsonBusy115=0,jsonBuildMax115=0;
// Separate first-page transfers from cheap revalidation, without changing OTA.
static uint32_t uiFullResponses=0,uiCachedResponses=0,uiLastSendMs=0,uiMaxSendMs=0;
static uint32_t uiAbortedResponses=0,uiBusyResponses=0,uiMaxPumpMs=0;
uint32_t loopMaxWifiMaintainMs = 0;
char loopMaxHttpUri[48] = "/"; // no heap allocation
uint32_t loopMaxSensorMs = 0;
uint32_t loopMaxTelemetryMs = 0, loopMaxFlashMs = 0;
uint32_t loopMaxMenuMs = 0;
uint32_t loopMaxDisplayMs = 0;
uint32_t loopMaxOtherMs = 0;
uint32_t loopCurrentHttpMs = 0, loopCurrentWifiMs = 0;
char loopCurrentHttpUri[48] = "/";

static inline void trackSectionMax(uint32_t &maxValue, uint32_t startedAt) {
  const uint32_t elapsed = (uint32_t)(millis() - startedAt);
  if (elapsed > maxValue) maxValue = elapsed;
}



// ---------- СОБЫТИЯ УПРАВЛЕНИЯ ----------
bool buttonClick = false;
bool buttonHold = false;

// ---------- ПРОТОТИПЫ ----------
void saveSettings();
void loadSettings();
bool validTemperature(float t);
void scanSensors();
void updateSensors();

void updateButton();

void drawDisplayPage();
void drawMainStatic();
void updateMainDisplay();
void drawMenu();
void drawAlarm();
void handleMenu();
void updateProcessTimer();
void drawMainStatus();
void startAccessPoint();
void stopAccessPoint();
void handleWebServer();
void loadNetworkSettings();
String jsonEscape(const char *src);
void saveDisplayFontSettings();
void loadApPrefs();
void saveApPrefs();
void handleApSettingsPost();
void handleApToggle();
void handleSettingsReset();
void applyApSettings(bool restartAp);
void applyDisplayFont();
void handleWifiConnect();
String buildWifiJson();
void handleHistoryRequest();
void handleEventsRequest();
String buildDiagnosticsJson();
void sampleWebTelemetry();
void addWebEvent(const char *text, uint8_t level);
void updateAutoStage();
String buildRunCompareJson();
void updateWifiHealth();
void updateLoopHealth();
void saveSensor3Settings();
void loadSensor3Settings();
void batteryTask();
void loadBatteryPrefs();
void saveBatteryPrefs();
float *channelOffsetPtr(uint8_t channel);
float *channelWarningPtr(uint8_t channel);
float *channelAlarmPtr(uint8_t channel);
const char *channelName(uint8_t channel);
float channelTemperature(uint8_t channel);
bool channelFound(uint8_t channel);
bool channelReadOk(uint8_t channel);
void russianText(int x, int y, const char *str, uint16_t color, uint16_t background = BLACK);
void uiLabel(int x,int baseline,int maxWidth,const char *label,uint16_t color,uint16_t bg);
String addressToString(const uint8_t *address);
void drawChannelFrame(CardBox box,uint8_t channel);
void drawChannelValue(CardBox box,uint8_t channel);

// ============================================================
// EEPROM
// ============================================================
void saveSettings() {
  cfg.magic = SETTINGS_MAGIC;
  EEPROM.put(0, cfg);
  persistEeprom();
  bumpSettingsRevision();
}

void loadSensor3Settings() {
  Sensor3Store stored; memset(&stored, 0, sizeof(stored));
  EEPROM.get(SENSOR3_STORE_ADDR, stored);
  if (stored.magic == SENSOR3_STORE_MAGIC) sensor3Cfg = stored;
  else {
    memset(&sensor3Cfg, 0, sizeof(sensor3Cfg));
    sensor3Cfg.magic = SENSOR3_STORE_MAGIC;
    strcpy(sensor3Cfg.name, "ДАТЧИК 3");
    sensor3Cfg.warning = 78.0f; sensor3Cfg.alarm = 90.0f; sensor3Cfg.offset = 0.0f;
    saveSensor3Settings();
  }
  sensor3Cfg.name[24] = '\0';
  if (!sensor3Cfg.name[0]) strcpy(sensor3Cfg.name, "ДАТЧИК 3");
  normalizeChannel110(sensor3Cfg.warning,sensor3Cfg.alarm,sensor3Cfg.offset,78.0f,90.0f);
}
uint8_t* sensorRom(uint8_t c){return c==0?cfg.address1:c==1?cfg.address2:sensor3Cfg.address;}
void loadThirdMonitorPref(){
  uint32_t magic=0; EEPROM.get(THIRD_MONITOR_PREF_ADDR,magic);
  sensorMask=0; sensorKnownMask=0;
  if(magic==0x344D4F4EUL){sensorMask=EEPROM.read(500)&7;sensorKnownMask=EEPROM.read(501)&7;}
  else {
    // Existing first/second bindings remain mandatory, including missing sensors.
    for(uint8_t c=0;c<2;c++) {bool empty=true;for(uint8_t j=0;j<8;j++)if(sensorRom(c)[j])empty=false;if(!empty){sensorMask|=1<<c;sensorKnownMask|=1<<c;}}
    if(magic==THIRD_MONITOR_PREF_MAGIC && EEPROM.read(500)==1){sensorMask|=4;sensorKnownMask|=4;}
  }
  for(uint8_t c=0;c<3;c++)sensorGraceUntil[c]=millis()+5000UL;
}
void saveThirdMonitorPref(){
  EEPROM.put(THIRD_MONITOR_PREF_ADDR,(uint32_t)0x344D4F4EUL);
  EEPROM.write(500,sensorMask);EEPROM.write(501,sensorKnownMask);persistEeprom();
}
bool channelMonitored(uint8_t ch){return ch<3 && (sensorMask&(1<<ch));}
bool sensorStarting(uint8_t c){if(c>=3||!sensorGraceUntil[c])return false;if((int32_t)(sensorGraceUntil[c]-millis())<=0){sensorGraceUntil[c]=0;return false;}return true;}
void saveSensor3Settings() {
  sensor3Cfg.magic = SENSOR3_STORE_MAGIC;
  EEPROM.put(SENSOR3_STORE_ADDR, sensor3Cfg);
  persistEeprom();
  bumpSettingsRevision();
}
void loadWebPrefs() {
  struct LegacyWebPrefs { uint32_t magic; uint8_t displaySensorCount; uint8_t reserved[3]; } legacy;
  memset(&legacy,0,sizeof(legacy)); EEPROM.get(WEB_PREFS_ADDR,legacy);
  WebPrefsStore prefs; memset(&prefs,0,sizeof(prefs)); EEPROM.get(WEB_PREFS_ADDR,prefs);
  bool modern = prefs.magic==WEB_PREFS_MAGIC;
  bool v28 = prefs.magic==WEB_PREFS_MAGIC_V28;
  bool previous = prefs.magic==WEB_PREFS_MAGIC_V21;
  if ((modern || v28 || previous || legacy.magic==0x57425031UL) &&
      prefs.displaySensorCount>=1 && prefs.displaySensorCount<=3) displaySensorCount=prefs.displaySensorCount;
  else displaySensorCount=3;
  displayPrimaryChannel=((modern||v28) && prefs.primaryChannel<=3)?prefs.primaryChannel:0;
  resetDashboardPrefs();
  bool valid=(modern||v28||previous) && (prefs.dashboardVisibleMask & (modern?0x3F:0x1F))!=0;
  uint8_t order[6]={0,0,0,0,0,prefs.smartOrder}; memcpy(order,prefs.dashboardOrder,5);
  bool seen[6]={}; const uint8_t count=modern?6:5;
  if(valid) for(uint8_t i=0;i<count;i++){uint8_t n=order[i];if(n>=count||seen[n]){valid=false;break;}seen[n]=true;}
  if(valid&&modern){dashboardVisibleMask=prefs.dashboardVisibleMask&0x3F;memcpy(dashboardOrder,order,6);}
  else if(valid){
    // V28.4 placed self-diagnostics above the dashboard. Preserve its old visibility.
    bool smart=true; Preferences p;
    if(p.begin("dp25-ui",true)){String raw=p.getString("appearance","");p.end();int pos=0;for(uint8_t i=0;i<6&&pos>=0;i++){int comma=raw.indexOf(',',pos);pos=comma<0?-1:comma+1;}if(pos>=0&&raw.substring(pos,raw.indexOf(',',pos))=="0")smart=false;}
    dashboardVisibleMask=(prefs.dashboardVisibleMask&0x1F)|(smart?0x20:0);
    dashboardOrder[0]=5;memcpy(dashboardOrder+1,order,5);
  }
  if(!valid||!modern)saveWebPrefs();
}
void saveWebPrefs() {
  WebPrefsStore prefs; memset(&prefs,0,sizeof(prefs));
  prefs.magic=WEB_PREFS_MAGIC; prefs.displaySensorCount=displaySensorCount;
  prefs.dashboardVisibleMask=dashboardVisibleMask;
  prefs.primaryChannel=displayPrimaryChannel;
  memcpy(prefs.dashboardOrder,dashboardOrder,5);prefs.smartOrder=dashboardOrder[5];
  EEPROM.put(WEB_PREFS_ADDR,prefs); if(persistEeprom())bumpSettingsRevision();
}

void saveDisplayPrefs() {
  screenCfg.magic=DISPLAY_PREFS_MAGIC;
  EEPROM.put(DISPLAY_PREFS_ADDR,screenCfg);persistEeprom();
}
void loadDisplayPrefs() {
  DisplayPrefsStore stored; memset(&stored,0,sizeof(stored));
  EEPROM.get(DISPLAY_PREFS_ADDR,stored);
  if (stored.magic==DISPLAY_PREFS_MAGIC && stored.theme<=5 && stored.accent<=2 &&
      stored.layout<=2 && stored.brightness<=2 && stored.autoDim<=1 &&
      stored.sleepCode<=4 && stored.returnCode<=4 && stored.showIp<=1 &&
      stored.showWifi<=1 && stored.showBattery<=1 && stored.showTimer<=1 &&
      stored.blinkAlarm<=1 && stored.animations<=1) screenCfg=stored;
  else saveDisplayPrefs();
  TftNightPrefs n={};EEPROM.get(TFT_NIGHT_ADDR,n);if(validTftNight(n))tftNight=n;
}
uint16_t tint565(uint16_t c,uint8_t pct) {
  uint8_t r=(uint8_t)(((c>>11)&31)*pct/100);
  uint8_t g=(uint8_t)(((c>>5)&63)*pct/100);
  uint8_t b=(uint8_t)((c&31)*pct/100);
  return (uint16_t)((r<<11)|(g<<5)|b);
}
uint16_t uiColor(uint16_t c) {
  uint8_t level=screenCfg.brightness==0?100:screenCfg.brightness==1?78:55;
  if(screenAutoDim)level=(uint8_t)(level*60/100);
  return tint565(c,level);
}
uint16_t uiBg(){if(effectiveTftTheme()>=3)return uiColor(effectiveTftTheme()==3?0x08A4:effectiveTftTheme()==4?0x20C2:0x2125);return uiColor(effectiveTftTheme()==1?0x0000:effectiveTftTheme()==2?0x1082:BLACK);}
uint16_t uiPanel(){if(effectiveTftTheme()>=3)return uiColor(effectiveTftTheme()==3?0x19C9:effectiveTftTheme()==4?0x3984:0x39E7);return uiColor(effectiveTftTheme()==1?0x0841:effectiveTftTheme()==2?0x2965:PANEL);}
uint16_t uiHeader(){if(effectiveTftTheme()>=3)return uiColor(effectiveTftTheme()==3?0x1145:effectiveTftTheme()==4?0x2943:0x2926);return uiColor(effectiveTftTheme()==1?0x0000:effectiveTftTheme()==2?0x18E3:HEADER);}
uint16_t uiBorder(){return uiColor(effectiveTftTheme()==2?0x630C:BORDER);}
uint16_t uiText(){return uiColor(WHITE);}
uint16_t uiMuted(){return uiColor(effectiveTftTheme()==2?WHITE:GRAY);}
uint16_t uiAccent(){return uiColor(screenCfg.accent==1?BLUE:screenCfg.accent==2?YELLOW:CYAN);}
uint16_t uiSelected(){return uiColor(effectiveTftTheme()==2?0x3289:SELECTED);}
uint16_t uiSeverity(uint8_t state){return uiColor(state==3?RED:state==2||state==4||state==0?ORANGE:GREEN);}
// Profiler of TFT work executed from encoder navigation.
static uint32_t menuRenderElapsedMs=0;
static uint32_t loopMaxMenuRenderMs=0,loopMaxMenuLogicMs=0;
static uint8_t menuRenderDepth=0;
static bool measuringMenuRender=false;
struct MenuRenderScope {
  uint32_t started;
  MenuRenderScope():started(millis()){++menuRenderDepth;}
  ~MenuRenderScope(){
    if(--menuRenderDepth==0 && measuringMenuRender)
      menuRenderElapsedMs+=(uint32_t)(millis()-started);
  }
};
// Keep the editor and its draft visible. Only repaint the header when severity changes.
static char menuTitle[64]={};
static int menuAlertKey=-1;
void drawScreenHeader(const char *title) {
  snprintf(menuTitle,sizeof(menuTitle),"%s",title);
  menuAlertKey=0;
  MenuRenderScope _menuPaint;
  // Завершаем предыдущую очередь: новый экран всегда начинает собственную отрисовку.
  deferredPaint=PAINT_NONE;
  tft.fillScreen(uiBg()); tft.fillRect(0,0,320,37,uiHeader());
  uiLabel(12,25,224,title,uiText(),uiHeader());
  uiLabel(246,25,72,"< Назад",uiAccent(),uiHeader());
  tft.drawFastHLine(10,36,300,uiBorder());
  if(screenCfg.animations){
    for(uint16_t w=60;w<=300;w+=60){tft.drawFastHLine(10,36,w,uiAccent());delay(2);}
    tft.drawFastHLine(10,36,300,uiBorder());
  }
}
void drawScreenFooter(const char *label) {
  MenuRenderScope _menuPaint;
  tft.fillRect(0,210,320,30,uiBg());
  tft.drawFastHLine(10,210,300,uiBorder());
  if(!strcmp(label,"TOUCH_EDIT")){
    for(int i=0;i<3;i++){
      tft.fillRoundRect(3+i*106,211,102,28,5,uiSelected());
      uiLabel(37+i*106,231,65,i==0?" - ":i==1?"OK":" + ",uiText(),uiSelected());
    }
  }else uiLabel(12,228,296,label,uiMuted(),uiBg());
}


void loadBatteryPrefs() {
  BatteryPrefsStore stored; memset(&stored, 0, sizeof(stored));
  EEPROM.get(BATTERY_PREFS_ADDR, stored);
  if (stored.magic == BATTERY_PREFS_MAGIC && isfinite(stored.calibration) &&
      stored.calibration >= 0.70f && stored.calibration <= 1.30f &&
      isfinite(stored.lowVoltage) && stored.lowVoltage >= 3.00f && stored.lowVoltage <= 3.60f &&
      stored.chargingDetection <= 1U) {
    batteryCfg = stored;
  } else {
    batteryCfg.magic = BATTERY_PREFS_MAGIC;
    batteryCfg.calibration = 1.0f;
    batteryCfg.lowVoltage = 3.30f;
    batteryCfg.chargingDetection = 1;
    memset(batteryCfg.reserved, 0, sizeof(batteryCfg.reserved));
    saveBatteryPrefs();
  }
}
void saveBatteryPrefs() {
  batteryCfg.magic = BATTERY_PREFS_MAGIC;
  EEPROM.put(BATTERY_PREFS_ADDR, batteryCfg);
  persistEeprom();
}

float *channelOffsetPtr(uint8_t c) { return c==0 ? &cfg.offset1 : c==1 ? &cfg.offset2 : &sensor3Cfg.offset; }
float *channelWarningPtr(uint8_t c) { return c==0 ? &cfg.warning1 : c==1 ? &cfg.warning2 : &sensor3Cfg.warning; }
float *channelAlarmPtr(uint8_t c) { return c==0 ? &cfg.alarm1 : c==1 ? &cfg.alarm2 : &sensor3Cfg.alarm; }
const char *channelName(uint8_t c) { return c==0 ? cfg.name1 : c==1 ? cfg.name2 : sensor3Cfg.name; }
float channelTemperature(uint8_t c) { return c==0 ? temp1 : c==1 ? temp2 : temp3; }
bool channelFound(uint8_t c) { return c==0 ? sensor1Found : c==1 ? sensor2Found : sensor3Found; }
bool channelReadOk(uint8_t c) {
  return c<3 && channelMonitored(c) && sensorLink112[c].fresh(millis()) && validTemperature(channelTemperature(c));
}

static bool validWifiStore(const WifiStore& ws) {
  if(ws.magic!=WIFI_STORE_MAGIC || ws.ssid[32]!=0 || ws.password[63]!=0 || !ws.ssid[0])return false;
  size_t len=strlen(ws.password);return len==0 || (len>=8 && len<=63);
}
static esp_err_t readWifiIndependent124(WifiStore& ws){
  nvs_handle_t h;esp_err_t e=nvs_open("dp26-net",NVS_READONLY,&h);if(e!=ESP_OK)return e;
  size_t len=sizeof(ws);e=nvs_get_blob(h,"wifi124",&ws,&len);nvs_close(h);
  if(e==ESP_OK&&(len!=sizeof(ws)||!validWifiStore(ws)))return ESP_ERR_INVALID_SIZE;
  return e;
}
static bool eraseWifiKey124(const char* key){
  nvs_handle_t h;esp_err_t e=nvs_open("dp26-net",NVS_READWRITE,&h);
  if(e!=ESP_OK){storageNote119("dp26-net/open",e);return false;}
  e=nvs_erase_key(h,key);if(e==ESP_ERR_NVS_NOT_FOUND)e=ESP_OK;else if(e==ESP_OK)e=nvs_commit(h);nvs_close(h);
  if(e==ESP_OK){e=nvs_open("dp26-net",NVS_READONLY,&h);if(e==ESP_OK){size_t n=0;e=nvs_get_blob(h,key,nullptr,&n);nvs_close(h);if(e==ESP_ERR_NVS_NOT_FOUND)e=ESP_OK;else if(e==ESP_OK)e=ESP_FAIL;}else if(e==ESP_ERR_NVS_NOT_FOUND)e=ESP_OK;}
  if(e!=ESP_OK)storageNote119("dp26-net/erase verify",e);return e==ESP_OK;
}
static bool syncWifiMirror(const WifiStore& ws){
  // Explicit backup restore/reset and verified reboot: maintain both record formats.
  if(validWifiStore(ws)){
    if(!storageBlob119("dp26-net","wifi124",&ws,sizeof(ws)))return false;
    wifiIndependent124=true;
    if(!storageBlob119("dp26-net","wifi",&ws,sizeof(ws))){++settingsWriteFailures;Serial.println("Legacy Wi-Fi mirror write failed");}
    return true;
  }
  // An explicit reset must not resurrect old credentials on next boot.
  bool legacy=eraseWifiKey124("wifi");bool independent=legacy&&eraseWifiKey124("wifi124");
  if(independent)wifiIndependent124=false;
  return independent;
}
static bool syncWifiMirrorFromEeprom(){WifiStore ws={};EEPROM.get(WIFI_STORE_ADDR,ws);return syncWifiMirror(ws);}
void loadNetworkSettings(){
  WifiStore ws={},independent={};EEPROM.get(WIFI_STORE_ADDR,ws);
  const esp_err_t result=readWifiIndependent124(independent);
  if(result==ESP_OK){
    wifiIndependent124=true;
    // Explicitly saved V1.1.24 record wins over stale legacy EEPROM.
    if(memcmp(&ws,&independent,sizeof(ws))!=0){ws=independent;EEPROM.put(WIFI_STORE_ADDR,ws);wifiPrimaryPending124=true;}
  }else if(result==ESP_ERR_NVS_NOT_FOUND){
    if(!validWifiStore(ws)){
      Preferences p;WifiStore mirror={};
      if(p.begin("dp26-net",true)){if(p.getBytesLength("wifi")==sizeof(mirror))p.getBytes("wifi",&mirror,sizeof(mirror));p.end();}
      if(validWifiStore(mirror)){ws=mirror;EEPROM.put(WIFI_STORE_ADDR,ws);wifiPrimaryPending124=true;}
    }
  }else{
    // Do not silently use older credentials if the authoritative record is unreadable.
    storageFailure118("dp26-net/wifi124 read",result);ws={};
  }
  if(validWifiStore(ws)){homeSSID=ws.ssid;homePassword=ws.password;wifiStaConfigured=true;}
  else{homeSSID="";homePassword="";wifiStaConfigured=false;}
  uint8_t font=0;EEPROM.get(FONT_STORE_ADDR,font);displayFontChoice=font<=2?font:0;
}
void saveDisplayFontSettings() {
  // Existing callers here save the TFT font, not network credentials.
  EEPROM.write(FONT_STORE_ADDR,displayFontChoice);persistEeprom();
}
static bool saveWifiCredentials(const String& ssid,const String& password){
  WifiStore next={};next.magic=WIFI_STORE_MAGIC;
  ssid.toCharArray(next.ssid,sizeof(next.ssid));password.toCharArray(next.password,sizeof(next.password));
  wifiStorageError118[0]=0;
  if(!validWifiStore(next)){snprintf(wifiStorageError118,sizeof(wifiStorageError118),"Invalid Wi-Fi record");return false;}
  // Write and verify the small independent record BEFORE touching the large EEPROM.
  // Never claim Wi-Fi saved if this record cannot be reopened and read back.
  if(!storageBlob119("dp26-net","wifi124",&next,sizeof(next))){
    ++settingsWriteFailures;snprintf(wifiStorageError118,sizeof(wifiStorageError118),"%s",storageLastError118);return false;
  }
  wifiIndependent124=true;
  EEPROM.put(WIFI_STORE_ADDR,next);
  wifiPrimaryPending124=!persistEeprom();
  if(wifiPrimaryPending124){
    snprintf(wifiStorageError118,sizeof(wifiStorageError118),"%s; Wi-Fi independent record verified",storageLastError118);
    Serial.println("Wi-Fi saved independently; EEPROM pending. No rollback/repeated write.");
  }else if(!storageBlob119("dp26-net","wifi",&next,sizeof(next))){
    ++settingsWriteFailures;Serial.println("Legacy Wi-Fi mirror write failed");
  }
  return true;
}
void loadApPrefs() {
  ApPrefsStore p; memset(&p, 0, sizeof(p)); EEPROM.get(AP_PREFS_ADDR, p);
  if (p.magic != AP_PREFS_MAGIC) {
    strcpy(wifiApSsid, "THERMO-CONTROL");
    wifiApPassword[0] = 0;
    apAutoStart = false;
    webUpdateIntervalMs = 2000;
    saveApPrefs();
    return;
  }
  p.ssid[32] = '\0'; p.password[63] = '\0';
  size_t sn = strlen(p.ssid), pn = strlen(p.password);
  if (sn < 1 || sn > 32) strcpy(p.ssid, "THERMO-CONTROL");
  if ((pn != 0 && pn < 8) || pn > 63) p.password[0] = 0;
  strcpy(wifiApSsid, p.ssid); strcpy(wifiApPassword, p.password);
  apAutoStart = p.autoStart ? true : false;
  if (p.updateIntervalMs != 1000 && p.updateIntervalMs != 2000 &&
      p.updateIntervalMs != 5000 && p.updateIntervalMs != 10000) p.updateIntervalMs = 2000;
  webUpdateIntervalMs = p.updateIntervalMs;
}

void saveApPrefs() {
  ApPrefsStore p; memset(&p, 0, sizeof(p)); p.magic = AP_PREFS_MAGIC;
  strncpy(p.ssid, wifiApSsid, sizeof(p.ssid)-1);
  strncpy(p.password, wifiApPassword, sizeof(p.password)-1);
  p.autoStart = apAutoStart ? 1 : 0;
  p.updateIntervalMs = webUpdateIntervalMs;
  EEPROM.put(AP_PREFS_ADDR, p); persistEeprom();bumpSettingsRevision();
}

void applyDisplayFont() {
  if (displayFontChoice == 1) u8g2.setFont(u8g2_font_6x12_t_cyrillic);
  else if (displayFontChoice == 2) u8g2.setFont(u8g2_font_8x13_t_cyrillic);
  else u8g2.setFont(u8g2_font_7x13_t_cyrillic);
}
String buildWifiJson() {
  String j = "{\"ap\":";
  j += (WiFi.getMode() & WIFI_AP) ? "true" : "false";
  j += ",\"staConfigured\":"; j += wifiStaConfigured ? "true" : "false";
  const bool staUp = homeWifiConnectedNow();
  j += ",\"staConnected\":"; j += staUp ? "true" : "false";
  IPAddress staIp = WiFi.localIP();
  IPAddress staGw = WiFi.gatewayIP();
  bool subnetConflict = staUp &&
                        staIp[0] == 192 && staIp[1] == 168 && staIp[2] == 4;
  j += ",\"ssid\":\"" + jsonEscape(homeSSID.c_str()) + "\",\"staIp\":\"" + staIp.toString();
  j += "\",\"staGateway\":\"" + staGw.toString();
  j += "\",\"subnetConflict\":"; j += subnetConflict ? "true" : "false";
  j += ",\"apIp\":\"" + WiFi.softAPIP().toString() + "\"";
  j += ",\"apSsid\":\"" + jsonEscape(wifiApSsid) + "\"";
  j += ",\"apActualSsid\":\"" + jsonEscape(WiFi.softAPSSID().c_str()) + "\"";
  j += ",\"apSecure\":"; j += wifiApPassword[0] ? "true" : "false";
  j += ",\"apAutoStart\":"; j += apAutoStart ? "true" : "false";
  j += ",\"apClients\":"; j += String(WiFi.softAPgetStationNum());
  j += ",\"apManualOff\":"; j += apManualOff ? "true" : "false";
  j += ",\"apAutoRemaining\":"; j += String(apEmptyAt ? (60000UL-min(60000UL,(unsigned long)(millis()-apEmptyAt)) + 999UL)/1000UL : 60UL);
  IPAddress clientIp = webServer.client().remoteIP();
  bool clientViaAp = clientIp[0] == 192 && clientIp[1] == 168 && clientIp[2] == 4;
  j += ",\"clientViaAp\":"; j += clientViaAp ? "true" : "false";
  j += ",\"trial\":"; j += wifiTrial ? "true" : "false";
  j += ",\"trialAttempt\":"; j += String(trialAttempt);
  j += ",\"trialMaxAttempts\":"; j += String(WIFI_TRIAL_MAX_ATTEMPTS);
  j += ",\"result\":\"" + wifiResult + "\"";
  j+=F(",\"firmwareVersion\":\"" DISTILLER_FIRMWARE_VERSION "\"");
  j+=F(",\"wifiIndependent\":");j+=wifiIndependent124?"true":"false";
  j+=F(",\"settingsPending\":");j+=EEPROM.dirty()?"true":"false";
  if(wifiResult=="storage_failed"||(wifiPrimaryPending124&&EEPROM.dirty())){j+=F(",\"storageError\":\"");j+=jsonEscape(wifiStorageError118[0]?wifiStorageError118:storageLastError118);j+='"';}
  j += ",\"target\":\"" + jsonEscape(trialSSID.c_str()) + "\"";
  j += ",\"rssi\":"; j += String(staUp ? WiFi.RSSI() : 0);
  j += "}";
  return j;
}
// ESP32-C3 использует один радиоканал для AP и STA. Сканируем домашнюю сеть,
// затем выставляем SoftAP на тот же канал, чтобы подключение STA не уводило
// телефон с канала точки доступа.
void connectHomeNetwork(bool restartAp) {
  (void)restartAp; // Точку доступа не перезапускаем: это обрывало HTTP-сессию.
  if (!wifiStaConfigured || homeSSID.length() == 0) return;

  // ESP32-C3 имеет один радиоканал для AP и STA. Сканирование выполняется
  // только асинхронно отдельным HTTP-обработчиком; loop() не блокируется.
  // Не пересоздаём SoftAP — сохраняем DHCP/IP и подключённых клиентов.
  // Не вызываем WiFi.mode(): смена режима может сбросить уже работающий STA.
  // Режим интерфейсов задаётся при старте/явном включении AP.
  WiFi.setSleep(false);
  WiFi.setAutoReconnect(true);
  WiFi.begin(homeSSID.c_str(), homePassword.c_str());
  wifiConnectStarted = millis();
  wifiNextRetryAt = wifiConnectStarted + 5000UL;
  wifiRetryExponent = 0;
}

static bool sameOrigin117(){const String site=webServer.header("Sec-Fetch-Site");if(site=="cross-site")return false;const String origin=webServer.header("Origin");if(!origin.length())return true;const String host=webServer.hostHeader();return host.length()&&(origin==String("http://")+host||origin==String("https://")+host);}
bool requireUiRequest() {
  // В локальной веб-панели больше нет логина/пароля на изменение настроек.
  // ВАЖНО: HTTP не аутентифицирован, не открывать порт 80 в интернет.
  if(sameOrigin117()&&webServer.header("X-Requested-With")=="MoonshineMonitor"){if(onlineOtaWriting){webServer.send(409,"application/json; charset=utf-8","{\"ok\":false,\"error\":\"Идёт запись прошивки. Настройки временно заблокированы\"}");return false;}return true;}
  webServer.send(403,"application/json; charset=utf-8","{\"ok\":false,\"error\":\"Требуется запрос локальной панели\"}");return false;
}

void handleDashboardPrefsGet() {
  String j; j.reserve(64); j += F("{\"visibleMask\":"); j += String(dashboardVisibleMask); j += F(",\"order\":[");
  for(uint8_t i=0;i<6;i++){ if(i) j+=','; j+=String(dashboardOrder[i]); }
  j += F("]}"); webServer.sendHeader("Cache-Control","no-store"); webServer.send(200,"application/json; charset=utf-8",j);
}
void handleDashboardPrefsPost() {
  if (!requireUiRequest()) return;
  if (!webServer.hasArg("visibleMask") || !webServer.hasArg("order")) { webServer.send(400,"application/json","{\"ok\":false,\"error\":\"Не заданы параметры раскладки\"}"); return; }
  String maskRaw=webServer.arg("visibleMask"); int mask=maskRaw.toInt(); String raw=webServer.arg("order"); uint8_t order[6]; bool seen[6]={};
  if(mask<1 || mask>63 || maskRaw!=String(mask)) { webServer.send(400,"application/json","{\"ok\":false,\"error\":\"Нужно оставить хотя бы одну плитку\"}"); return; }
  int pos=0;
  for(uint8_t i=0;i<6;i++){ int comma=raw.indexOf(',',pos); String part=(comma<0)?raw.substring(pos):raw.substring(pos,comma); if(part.length()!=1 || part[0]<'0' || part[0]>'5'){webServer.send(400,"application/json","{\"ok\":false,\"error\":\"Некорректный порядок плиток\"}");return;} uint8_t v=(uint8_t)(part[0]-'0'); if(seen[v]){webServer.send(400,"application/json","{\"ok\":false,\"error\":\"Плитки не должны повторяться\"}");return;} seen[v]=true; order[i]=v; if(i<5 && comma<0){webServer.send(400,"application/json","{\"ok\":false,\"error\":\"Не хватает плиток в порядке\"}");return;} if(i==5 && comma>=0){webServer.send(400,"application/json","{\"ok\":false,\"error\":\"Лишние элементы порядка\"}");return;} pos=comma+1; }
  if(dashboardVisibleMask==mask&&!memcmp(dashboardOrder,order,6)){webServer.send(200,"application/json","{\"ok\":true}");return;}
  const uint32_t failures=settingsWriteFailures;const uint8_t oldMask=dashboardVisibleMask;uint8_t oldOrder[6];memcpy(oldOrder,dashboardOrder,6);
  dashboardVisibleMask=(uint8_t)mask;memcpy(dashboardOrder,order,6);saveWebPrefs();
  if(settingsWriteFailures!=failures){dashboardVisibleMask=oldMask;memcpy(dashboardOrder,oldOrder,6);const uint32_t before=settingsWriteFailures;saveWebPrefs();webServer.send(500,"application/json; charset=utf-8",before==settingsWriteFailures?"{\"ok\":false,\"error\":\"Ошибка записи. Прежняя раскладка восстановлена\"}":"{\"ok\":false,\"error\":\"Ошибка записи и отката Flash\"}");return;}
  webServer.send(200,"application/json","{\"ok\":true}");
}

void handleWifiConnect() {
  if (!requireUiRequest()) return;
  if (!webServer.hasArg("ssid")) { webServer.send(400,"application/json","{\"ok\":false,\"error\":\"SSID не указан\"}"); return; }
  String ssid = webServer.arg("ssid"), pass = webServer.arg("password");
  if (wifiTrial || WiFi.scanComplete() == -1) { webServer.send(409,"application/json","{\"ok\":false,\"error\":\"Дождитесь окончания поиска или подключения\"}"); return; }
  if (!ssid.length() || ssid.length()>32 || pass.length()>63 || (pass.length()>0 && pass.length()<8)) {
    webServer.send(400,"application/json","{\"ok\":false,\"error\":\"Имя 1–32 байта, пароль 8–63 байта или пустой для открытой сети\"}"); return;
  }
  trialSSID=ssid; trialPassword=pass; wifiTrial=true; trialStarted=false;
  trialAt=millis(); trialGoodAt=0; trialAttempt=0; trialAttemptAt=0; trialGoodIp=IPAddress(0,0,0,0); wifiResult="connecting";
  webServer.send(200,"application/json","{\"ok\":true,\"saved\":false}");

}

static bool bringUpAP();
static uint32_t apChangeAt=0;
static uint8_t apPendingAction=0; // 1 restart, 2 stop
void applyApSettings(bool restartAp) {
  if (!restartAp || !wifiAPEnabled) return;
  wifiAPEnabled = false;
  wifiAPEnabled = bringUpAP();
  addWebEvent("Параметры точки доступа изменены", 1);
}

void handleApSettingsPost() {
  if (!requireUiRequest()) return;
  if(wifiTrial || WiFi.scanComplete()==-1){webServer.send(409,"application/json","{\"ok\":false,\"error\":\"Дождитесь окончания подключения или поиска\"}");return;}
  String ssid = webServer.arg("ssid");
  String pass = webServer.arg("password");
  ssid.trim();
  const bool open = webServer.arg("open") == "1";
  if (open) pass = "";
  else if (pass.length() == 0) pass = String(wifiApPassword);
  if (ssid.length() < 1 || ssid.length() > 32 || (!open && pass.length() < 8) || pass.length() > 63) {
    webServer.send(400, "application/json", "{\"ok\":false,\"error\":\"Имя: 1–32 символа, пароль: 8–63 символа\"}"); return;
  }
  bool autoStart = webServer.arg("autoStart") == "1";
  bool credentialsChanged = ssid != String(wifiApSsid) || pass != String(wifiApPassword);
  char oldSsid[sizeof(wifiApSsid)],oldPass[sizeof(wifiApPassword)];memcpy(oldSsid,wifiApSsid,sizeof(oldSsid));memcpy(oldPass,wifiApPassword,sizeof(oldPass));const bool oldAuto=apAutoStart,oldManual=apManual,oldOff=apManualOff;const uint32_t oldEmpty=apEmptyAt;
  strncpy(wifiApSsid, ssid.c_str(), sizeof(wifiApSsid)-1); wifiApSsid[32] = '\0';
  strncpy(wifiApPassword, pass.c_str(), sizeof(wifiApPassword)-1); wifiApPassword[63] = '\0';
  apAutoStart = autoStart;
  apManual = false; apManualOff=false; apEmptyAt=0;
  const uint32_t failures=settingsWriteFailures;saveApPrefs();if(settingsWriteFailures!=failures){memcpy(wifiApSsid,oldSsid,sizeof(oldSsid));memcpy(wifiApPassword,oldPass,sizeof(oldPass));apAutoStart=oldAuto;apManual=oldManual;apManualOff=oldOff;apEmptyAt=oldEmpty;saveApPrefs();storageReply118();return;}
  webServer.send(200, "application/json", "{\"ok\":true}");
  if(credentialsChanged && wifiAPEnabled){apPendingAction=1;apChangeAt=millis();}
  addWebEvent("Настройки точки доступа сохранены", 0);
}

void handleApToggle() {
  if (!requireUiRequest()) return;
  bool enable = webServer.arg("enabled") == "1";
  if (!enable) {
    if (wifiTrial || !homeWifiConnectedNow()) {
      webServer.send(400, "application/json", "{\"ok\":false,\"error\":\"Сначала подключите устройство к домашнему Wi-Fi\"}"); return;
    }
    if(WiFi.softAPgetStationNum()>0 || webWifiScanStarted){webServer.send(409,"application/json; charset=utf-8","{\"ok\":false,\"error\":\"Отключите клиентов точки доступа и завершите поиск сетей\"}");return;}
    IPAddress client = webServer.client().remoteIP();
    if (client[0] == 192 && client[1] == 168 && client[2] == 4) {
      webServer.send(400, "application/json", "{\"ok\":false,\"error\":\"Откройте панель по домашнему IP, а не через AP\"}"); return;
    }
    webServer.send(200, "application/json", "{\"ok\":true}");
    apPendingAction=2;apChangeAt=millis();
    return;
  }
  wifiAPEnabled = bringUpAP();
  webServer.send(wifiAPEnabled ? 200 : 500, "application/json", wifiAPEnabled ? "{\"ok\":true}" : "{\"ok\":false,\"error\":\"Не удалось запустить AP\"}");
  if (wifiAPEnabled) { apManual=false;apManualOff=false;apEmptyAt=0; addWebEvent("Точка доступа включена", 0); }
  else addWebEvent("Ошибка запуска точки доступа", 2);
}

#include "telegram_notify.h"

void handleSettingsReset() {
  // Telegram settings are reset only after confirmation below.
  if (!requireUiRequest()) return;
  if (webServer.arg("confirm") != "RESET") {
    webServer.send(400, "application/json", "{\"ok\":false,\"error\":\"Не подтверждён сброс\"}"); return;
  }
  if(onlineOtaBusy || cfg.processMode!=0 || tgBusy || wifiTrial || webWifiScanStarted){webServer.send(409,"application/json","{\"ok\":false,\"error\":\"Остановите процесс и дождитесь завершения сетевых операций\"}");return;}
  if(EEPROM.readbackBlocked()){webServer.send(503,"application/json","{\"ok\":false,\"error\":\"EEPROM readback failed; reset refused. Back up Flash via USB.\"}");return;}
  {Preferences local; if(!local.begin("dp30-ha",false)){webServer.send(500,"application/json","{\"ok\":false,\"error\":\"Не удалось открыть настройки HACS\"}");return;}bool erased=local.clear();local.end();if(!erased){webServer.send(500,"application/json","{\"ok\":false,\"error\":\"Не удалось удалить ключ HACS\"}");return;}}
  if(!safeClear281()){webServer.send(500,"application/json","{\"ok\":false,\"error\":\"Не удалось удалить страховочную копию\"}");return;}
  WifiStore emptyWifi={};if(!syncWifiMirror(emptyWifi)){webServer.send(500,"application/json","{\"ok\":false,\"error\":\"Ошибка очистки резервных настроек Wi-Fi\"}");return;}
  for(int i=0;i<EEPROM_SIZE;i++) EEPROM.write(i,0xFF);
  // Only an explicit factory reset erases records.
  EEPROM.put(RESET_SCHEMA_ADDR,RESET_SCHEMA_MAGIC);
  if(!persistEeprom()){webServer.send(500,"application/json","{\"ok\":false,\"error\":\"Ошибка сохранения сброса\"}");return;}
  Preferences ui; if(ui.begin("dp25-ui",false)){ui.clear();ui.end();} if(ui.begin("dp25-ha",false)){ui.clear();ui.end();} if(ui.begin("dp30-online",false)){ui.clear();ui.end();} if(ui.begin("dp113-tft",false)){ui.clear();ui.end();}
  webServer.send(200,"application/json","{\"ok\":true}");
  delay(150); ESP.restart();
}

bool addressEmpty(const uint8_t *addr) {
  for (uint8_t i = 0; i < 8; i++) if (addr[i] != 0) return false;
  return true;
}

void loadSettings() {
  settingsStorageReady=EEPROM.begin(EEPROM_SIZE);
  if(!settingsStorageReady){storageFailure118(EEPROM.stage(),EEPROM.error());Serial.println("EEPROM begin FAILED; settings not erased; check NVS/partition");return;}
  eepromBatch=true; // coalesce startup defaults and migrations into one verified write
  uint32_t resetMarker=0; EEPROM.get(RESET_SCHEMA_ADDR,resetMarker);
  if(resetMarker!=RESET_SCHEMA_MAGIC){
    // A missing marker is not a request to erase other valid records.
    EEPROM.put(RESET_SCHEMA_ADDR,RESET_SCHEMA_MAGIC);
    Serial.println("Storage marker queued for verified startup commit");
  }

  // После однократной миграции настройки сохраняются при перезагрузке и OTA.
  // RESET_SCHEMA_MAGIC должен оставаться неизменным в последующих версиях.

  uint32_t storedMagic = 0;
  EEPROM.get(0, storedMagic);

  if (storedMagic == SETTINGS_MAGIC_OLD) {
    // Перенос настроек из версии 4 без потери адресов и имён датчиков.
    LegacySettings old;
    EEPROM.get(0, old);
    memset(&cfg, 0, sizeof(cfg));
    memcpy(cfg.address1, old.address1, 8);
    memcpy(cfg.address2, old.address2, 8);
    memcpy(cfg.name1, old.name1, sizeof(cfg.name1));
    memcpy(cfg.name2, old.name2, sizeof(cfg.name2));
    cfg.alarm1 = old.alarm1;
    cfg.alarm2 = old.alarm2;
    cfg.warning1 = old.alarm1 - 5.0f;
    cfg.warning2 = old.alarm2 - 5.0f;
    cfg.offset1 = 0.0f;
    cfg.offset2 = 0.0f;
    cfg.processMode = 0;
    saveSettings();
  } else if (storedMagic != SETTINGS_MAGIC) {
    memset(&cfg, 0, sizeof(cfg));
    strcpy(cfg.name1, "КУБ");
    strcpy(cfg.name2, "КОЛОННА");
    cfg.warning1 = 75.0f;
    cfg.warning2 = 78.0f;
    cfg.alarm1 = 85.0f;
    cfg.alarm2 = 90.0f;
    cfg.offset1 = 0.0f;
    cfg.offset2 = 0.0f;
    cfg.processMode = 0;
    saveSettings();
  } else {
    EEPROM.get(0, cfg);
  }

  cfg.name1[24] = '\0';
  cfg.name2[24] = '\0';
  if (cfg.name1[0] == '\0') strcpy(cfg.name1, "КУБ");
  if (cfg.name2[0] == '\0') strcpy(cfg.name2, "КОЛОННА");
  normalizeChannel110(cfg.warning1,cfg.alarm1,cfg.offset1,75.0f,85.0f);
  normalizeChannel110(cfg.warning2,cfg.alarm2,cfg.offset2,78.0f,90.0f);
  if (cfg.processMode > 3) cfg.processMode = 0;
  // После включения питания таймер не продолжает старую сессию сам.
  cfg.processMode = 0;
  loadSensor3Settings();
  loadThirdMonitorPref();
  loadWebPrefs();
  loadDisplayPrefs();
  loadBatteryPrefs();
}

// ============================================================
// DS18B20: обнаружение при подключении без перезагрузки
// ============================================================
bool sameAddress(const uint8_t *a, const uint8_t *b) {
  return memcmp(a, b, 8) == 0;
}

void scanSensors() {
  // DallasTemperature::getDeviceCount() хранит результат begin() и не
  // выполняет поиск заново. Перебираем ROM на живой шине, иначе датчик
  // после подключения может оставаться "потерянным" до перезагрузки.
  DeviceAddress found[8];
  uint8_t foundCount = 0;
  DeviceAddress address;
  oneWire.reset_search();
  for (uint8_t attempt=0; attempt<16 && oneWire.search(address); ++attempt) {
    yield();
    if (OneWire::crc8(address, 7) != address[7]) continue;
    // Известные семейства DS18x20. Не записываем другие устройства как термометры.
    if (address[0] != 0x28 && address[0] != 0x22 && address[0] != 0x10 &&
        address[0] != 0x3B && address[0] != 0x42) continue;
    if (foundCount < 8) memcpy(found[foundCount++], address, 8);
    yield();
  }
  oneWire.reset_search();
  detectedSensorCount = foundCount; busRomCount=foundCount; memcpy(busRoms,found,foundCount*8);
  bool present[3] = {false,false,false};
  bool assigned[8] = {false,false,false,false,false,false,false,false};
  uint8_t *saved[3] = {cfg.address1, cfg.address2, sensor3Cfg.address};
  for (uint8_t c=0;c<3;c++) {
    if (addressEmpty(saved[c])) continue;
    for (uint8_t i=0;i<foundCount;i++)
      if (sameAddress(found[i],saved[c])) { present[c]=true; assigned[i]=true; break; }
  }
  bool changed12=false, changed3=false;
  // Не подменяем сохранённые адреса автоматически: иначе два канала
  // могут поменяться местами после краткого обрыва контакта.
  for (uint8_t i=0;i<foundCount&&!onlineOtaWriting;i++) {
    if (assigned[i]) continue;
    for (uint8_t c=0;c<3;c++) {
      if (addressEmpty(saved[c]) && !(sensorKnownMask&(1<<c))) {
        memcpy(saved[c],found[i],8); present[c]=true; assigned[i]=true;
        sensors.setResolution(found[i],12); // и для горячего подключения
        if (c==2) changed3=true; else changed12=true;
        break;
      }
    }
  }
  // Один/два кратких сбоя поиска не считаем отсоединением.
  bool *wasFound[3] = {&sensor1Found,&sensor2Found,&sensor3Found};
  for (uint8_t c=0;c<3;c++) {
    if(addressEmpty(saved[c])){sensorMissingScans[c]=0;continue;}
    if (present[c]) sensorMissingScans[c] = 0;
    else {
      SensorLink112::increment(sensorLink112[c].scanMisses);
      if(sensorMissingScans[c]<255)++sensorMissingScans[c];
      if(*wasFound[c] && (sensorMissingScans[c]<3 || sensorLink112[c].fresh(millis()))) present[c]=true;
    }
  }
  sensor1Found=present[0]; sensor2Found=present[1]; sensor3Found=present[2];

  if (changed12) saveSettings();
  if (changed3) saveSensor3Settings();
  bool maskChanged=false; for(uint8_t c=0;c<3;c++) if(!onlineOtaWriting && present[c] && !(sensorKnownMask&(1<<c))){sensorKnownMask|=1<<c;sensorMask|=1<<c;maskChanged=true;}
  if(maskChanged)saveThirdMonitorPref();
}

bool validTemperature(float t) {
  return SensorLink112::rawValid(t);
}

void updateSensors() {
  unsigned long now = millis();
  bool linkProblem=false;
  for(uint8_t c=0;c<3;c++){
    sensorLink112[c].expire(now);
    if(channelMonitored(c)&&(!channelFound(c)||sensorLink112[c].stale))linkProblem=true;
  }
  // Search never interrupts a conversion. Direct ROM reads are attempted
  // even when a search misses a bound sensor; a valid scratchpad proves presence.
  if (!conversionPending && (sensorScanRequested || now - lastScan >= (linkProblem ? 4000UL : 10000UL))) {
    sensorScanRequested = false;scanSensors();lastScan=millis();now=lastScan;
  }
  if (!conversionPending && now - lastConversion >= 1500UL) {
    sensors.requestTemperatures();conversionStarted=millis();lastConversion=conversionStarted;conversionPending=true;
  }
  if (conversionPending && now - conversionStarted >= 800UL) {
    float *temps[3] = {&temp1,&temp2,&temp3};
    float offsets[3] = {cfg.offset1,cfg.offset2,sensor3Cfg.offset};
    bool *found[3]={&sensor1Found,&sensor2Found,&sensor3Found};
    unsigned long *lastGood[3] = {&lastValidRead1,&lastValidRead2,&lastValidRead3};
    for (uint8_t i=0;i<3;i++) {
      auto &link=sensorLink112[i];sensorSampleValid110[i]=false;sensorSampleRaw110[i]=NAN;
      if (addressEmpty(sensorRom(i))) {
        link=SensorLink112();sensorReadOk[i]=false;sensorReadFailures[i]=0;*temps[i]=DEVICE_DISCONNECTED_C;*lastGood[i]=0;continue;
      }
      float raw=sensors.getTempC(sensorRom(i));
      if(!validTemperature(raw)){
        SensorLink112::increment(link.retries);raw=sensors.getTempC(sensorRom(i));
        if(validTemperature(raw))SensorLink112::increment(link.recoveredRetries);
      }
      if(validTemperature(raw)){*found[i]=true;sensorMissingScans[i]=0;}
      else if(sensorMissingScans[i]>=3)*found[i]=false;
      const bool accepted=link.sample(raw,millis());
      if(accepted){
        sensorSampleValid110[i]=true;sensorSampleRaw110[i]=raw;
        // Calibration must not turn a valid endpoint measurement into a link fault.
        float corrected=raw+offsets[i];*temps[i]=fmaxf(-55.0f,fminf(125.0f,corrected));
        *lastGood[i]=link.lastGood;
      }
      sensorReadOk[i]=link.online;sensorReadFailures[i]=link.failures;
    }
    ++sensorSampleSeq110;conversionPending=false;
  }
}

// ============================================================
// Текст TFT и меню
void russianText(int x,int y,const char *str,uint16_t color,uint16_t background) {
  if(tftHardwareActive113.model==1){
    tft.fillRect(x,y-12,u8g2.getUTF8Width(str),14,background);
    u8g2.setFontMode(1);
  }else u8g2.setFontMode(0);
  u8g2.setForegroundColor(color);u8g2.setBackgroundColor(background);
  u8g2.drawUTF8(x,y,str);
}
// Укорачивает текст по границе UTF-8, чтобы не обрезать кириллицу.
void uiLabel(int x,int baseline,int maxWidth,const char *label,uint16_t color,uint16_t bg) {
  // Без динамических String: при листании меню раньше создавались десятки
  // мелких heap-объектов и постоянно переразмещалась память ESP32-C3.
  char text[96];
  if (!label) label="";
  size_t bytes=strlen(label);
  if(bytes>=sizeof(text)) bytes=sizeof(text)-1;
  // Не разрезать символ UTF-8 посередине при обрезке по лимиту буфера.
  while(bytes>0 && (((uint8_t)label[bytes]&0xC0)==0x80)) --bytes;
  memcpy(text,label,bytes); text[bytes]='\0';
  applyDisplayFont();
  if(u8g2.getUTF8Width(text)>maxWidth)u8g2.setFont(u8g2_font_6x12_t_cyrillic);
  while(bytes>0 && u8g2.getUTF8Width(text)>maxWidth){
    do { --bytes; } while(bytes>0 && (((uint8_t)text[bytes]&0xC0)==0x80));
    text[bytes]='\0';
  }
  russianText(x,baseline,text,color,bg);
  applyDisplayFont();
}
// Символы: home / thermometer / threshold / sliders / display / battery.
void drawUiIcon(uint8_t id,int x,int y,uint16_t c) {
  switch(id){
  case 0: tft.drawLine(x-9,y,x,y-8,c);tft.drawLine(x,y-8,x+9,y,c);
    tft.drawRoundRect(x-7,y,14,11,2,c);tft.drawRoundRect(x-2,y+5,4,6,1,c);break;
  case 1: tft.drawRoundRect(x-3,y-9,6,14,3,c);tft.fillCircle(x,y+8,5,c);
    tft.drawFastVLine(x,y-4,10,c);tft.drawFastHLine(x+4,y-4,5,c);break;
  case 2: tft.drawCircle(x,y,10,c);tft.drawFastVLine(x,y-6,7,c);tft.drawLine(x,y,x+6,y+4,c);break;
  case 3: tft.drawFastHLine(x-10,y-7,20,c);tft.drawFastHLine(x-10,y,20,c);tft.drawFastHLine(x-10,y+7,20,c);
    tft.fillCircle(x-3,y-7,3,c);tft.fillCircle(x+5,y,3,c);tft.fillCircle(x-5,y+7,3,c);break;
  case 4: tft.drawRoundRect(x-11,y-8,22,15,3,c);tft.drawFastHLine(x-4,y+10,8,c);
    tft.drawFastVLine(x,y+7,3,c);break;
  case 5: tft.drawRoundRect(x-11,y-7,20,14,3,c);tft.fillRect(x+9,y-3,3,6,c);
    tft.fillRoundRect(x-8,y-4,11,8,2,c);break;
  case 7: tft.fillCircle(x,y+6,2,c);
    for(int r=4;r<=10;r+=3){tft.drawLine(x-r,y+6-r/2,x,y+6-r,c);tft.drawLine(x,y+6-r,x+r,y+6-r/2,c);}break;
  case 6: tft.drawCircle(x,y,9,c);tft.drawFastHLine(x-4,y,8,c);
    tft.drawLine(x,y-4,x-4,y,c);tft.drawLine(x,y+4,x-4,y,c);break;
  }
}
// Native 320x240 status bar. The 160x128 screen has its own compact renderer.
static void drawPhoneWifi136(int bars){
  const int x=235;
  uint16_t color=bars<0?uiColor(ORANGE):bars==0?uiMuted():uiText();
  tft.fillRect(223,2,24,19,uiHeader());
  if(!bars){tft.drawLine(x-6,5,x+6,17,color);tft.drawLine(x-6,17,x+6,5,color);return;}
  for(int n=1;n<=3;++n){
    const int r=n*3;
    uint16_t c=bars<0||bars>=n?color:uiBorder();
    tft.drawLine(x-r,16-2*n,x-n,16-3*n,c);
    tft.drawFastHLine(x-n,16-3*n,2*n+1,c);
    tft.drawLine(x+n,16-3*n,x+r,16-2*n,c);
  }
  tft.fillCircle(x,18,1,color);
}
static uint8_t tftBatteryPercent=0;
static bool tftBatteryValid=false;
static int8_t batteryChargeState=0;
static int8_t shownBatteryPercent=-1;
static bool shownBatteryValid=false;
static bool tftBatteryLow=false,tftBatteryCritical=false;
bool updateTftBatteryLevel();
static void drawPhoneBattery136(){
  const uint16_t bg=uiHeader();
  const uint16_t ink=uiColor(!tftBatteryValid?GRAY:tftBatteryCritical?RED:tftBatteryLow?YELLOW:GREEN);
  tft.fillRect(249,1,69,20,bg);
  char pct[8]="--%";
  if(tftBatteryValid)snprintf(pct,sizeof(pct),"%u%%",(unsigned)tftBatteryPercent);
  tft.setTextSize(1);tft.setTextColor(tftBatteryLow||tftBatteryCritical?ink:uiText(),bg);
  tft.setCursor(281-6*(int)strlen(pct),8);tft.print(pct);
  tft.drawRoundRect(286,5,24,13,3,uiText());
  tft.fillRect(311,9,2,5,uiMuted());
  if(!tftBatteryValid)return;
  const int w=(tftBatteryPercent*20U+50U)/100U;
  if(w)tft.fillRect(288,7,w,9,ink);
  if(batteryChargeState==1){
    const uint16_t c=w>13?bg:uiText();
    tft.drawLine(298,8,295,12,c);tft.drawFastHLine(295,12,6,c);tft.drawLine(300,12,297,15,c);
  }
}
bool usableStaAddress(const IPAddress &ip){
  if(ip[0]==0&&ip[1]==0&&ip[2]==0&&ip[3]==0)return false;
  if(wifiAPEnabled && ip==WiFi.softAPIP())return false;
  return true;
}
char shownTopIp[20]="";
int8_t shownWifiState=-1,shownAlertState=-1;
int8_t shownTopReadySensors=-1,shownTopExpectedSensors=-1;
unsigned long lastTopBarRefresh=0,lastAlertBlinkAt=0;
bool alertBlinkOn=true,shownAlertBlinkOn=true;
int8_t currentTopAlertState(){
  int8_t level=0;
  for(uint8_t ch=0;ch<3;ch++){
    const uint8_t *rom=ch==0?cfg.address1:ch==1?cfg.address2:sensor3Cfg.address;
    if(channelMonitored(ch) && addressEmpty(rom)) { if(!sensorStarting(ch))level=1; continue; }
    if(addressEmpty(rom) || !channelMonitored(ch))continue; // резервный слот не поднимает тревогу
    float t=channelTemperature(ch);
    if(!channelFound(ch)||!channelReadOk(ch)||!validTemperature(t)){if(!sensorStarting(ch))level=1;}
    else if(t>=*channelAlarmPtr(ch))return 2;
    else if(t>=*channelWarningPtr(ch))level=1;
  }
  return level;
}
static int tftMinute136(time_t epoch,int utcQuarter){
  if(epoch<1700000000||utcQuarter<-48||utcQuarter>56)return -1;
  return (int)(((int64_t)epoch/60+utcQuarter*15)%1440);
}
void drawTopStatusBar(bool force){
  static int oldMinute=-2,oldBars=-9;
  const uint32_t now=millis();
  if(!force&&!titleChanged&&now-lastTopBarRefresh<300U)return;
  lastTopBarRefresh=now;
  const bool batteryChanged=updateTftBatteryLevel();
  const uint16_t bg=uiHeader();
  if(force){
    tft.fillRect(0,0,320,40,bg);
    tft.drawFastHLine(0,39,320,uiBorder());
  }
  const int minute=tftMinute136(time(nullptr),tftNight.utcQuarter);
  if(force||minute!=oldMinute){
    char label[8]="--:--";
    if(minute>=0)snprintf(label,sizeof(label),"%02d:%02d",minute/60,minute%60);
    tft.setTextSize(2);tft.setTextColor(uiText(),bg);tft.setCursor(9,4);tft.print(label);tft.setTextSize(1);
    oldMinute=minute;
  }
  if(force||titleChanged){
    tft.fillRect(73,1,148,20,bg);
    uiLabel(81,16,136,customTitle,uiAccent(),bg);
    titleChanged=false;
  }
  const IPAddress sta=WiFi.localIP();
  const int network=WiFi.status()==WL_CONNECTED&&usableStaAddress(sta)?2:wifiAPEnabled?1:0;
  const IPAddress addr=network==2?sta:WiFi.softAPIP();
  char ip[20]={};
  if(network)snprintf(ip,sizeof(ip),"%u.%u.%u.%u",addr[0],addr[1],addr[2],addr[3]);
  if(force||shownWifiState!=network||strcmp(shownTopIp,ip)!=0){
    // 18 ASCII characters at 6 px each, including "IP " and a full IPv4.
    tft.fillRect(6,22,145,16,bg);
    if(screenCfg.showIp&&network){
      char full[24];snprintf(full,sizeof(full),"IP %s",ip);
      u8g2.setFont(u8g2_font_6x12_t_cyrillic);
      russianText(9,34,full,uiText(),bg);applyDisplayFont();
    }else if(screenCfg.showWifi||screenCfg.showIp){
      uiLabel(9,34,138,network==2?"Wi-Fi":network==1?"ТОЧКА ДОСТУПА":"НЕТ СЕТИ",uiMuted(),bg);
    }
    strcpy(shownTopIp,ip);shownWifiState=network;
  }
  if(screenCfg.showWifi){
    const int r=network==2?WiFi.RSSI():0;
    const int bars=network==1?-1:network==0?0:r>=-60?3:r>=-75?2:1;
    if(force||bars!=oldBars){drawPhoneWifi136(bars);oldBars=bars;}
  }
  if(screenCfg.showBattery&&(force||batteryChanged))drawPhoneBattery136();
  uint8_t ready=0,total=0;
  for(uint8_t ch=0;ch<3;ch++)if(channelMonitored(ch)){
    ++total;
    if(channelFound(ch)&&channelReadOk(ch)&&!sensorLink112[ch].stale&&validTemperature(channelTemperature(ch)))++ready;
  }
  const int8_t a=currentTopAlertState();
  if(force||ready!=shownTopReadySensors||total!=shownTopExpectedSensors||shownAlertState!=a){
    char summary[36];
    snprintf(summary,sizeof(summary),"%s %u/%u",a==2?"АВАРИЯ":a==1?"ВНИМАНИЕ":"ДАТЧИКИ",ready,total);
    tft.fillRect(154,22,135,16,bg);
    uint16_t ink=a==2?uiColor(RED):a==1||ready<total?uiColor(ORANGE):total?uiAccent():uiMuted();
    u8g2.setFont(u8g2_font_6x12_t_cyrillic);
    russianText(286-u8g2.getUTF8Width(summary),34,summary,ink,bg);applyDisplayFont();
    shownTopReadySensors=ready;shownTopExpectedSensors=total;
  }
  if(a==2&&screenCfg.blinkAlarm){
    if(now-lastAlertBlinkAt>=430U){lastAlertBlinkAt=now;alertBlinkOn=!alertBlinkOn;}
  }else alertBlinkOn=true;
  if(force||shownAlertState!=a||shownAlertBlinkOn!=alertBlinkOn){
    const uint16_t c=uiColor(a==2?RED:a==1?ORANGE:GREEN);
    tft.fillRect(294,21,19,17,bg);
    if(alertBlinkOn){
      tft.drawLine(297,25,303,23,c);tft.drawLine(303,23,309,25,c);
      tft.drawFastVLine(297,25,6,c);tft.drawFastVLine(309,25,6,c);
      tft.drawLine(297,31,303,36,c);tft.drawLine(309,31,303,36,c);
      if(a){tft.drawFastVLine(303,26,4,c);tft.drawPixel(303,32,c);}
      else{tft.drawLine(300,29,302,31,c);tft.drawLine(302,31,306,27,c);}
    }
    shownAlertState=a;shownAlertBlinkOn=alertBlinkOn;
  }
}
CardBox visibleCards[3];
uint8_t currentMap[3]={255,255,255},currentCount=0;
uint8_t getVisibleSensorChannels(uint8_t out[3]){
  uint8_t count=0,limit=(displaySensorCount>=1&&displaySensorCount<=3)?displaySensorCount:3;
  if(limit==1 && displayPrimaryChannel>=1&&displayPrimaryChannel<=3&&channelMonitored(displayPrimaryChannel-1)){out[0]=displayPrimaryChannel-1;return 1;}
  // Stable channel order, independent of temporary loss of contact.
  for(uint8_t c=0;c<3&&count<limit;c++)if(channelMonitored(c))out[count++]=c;
  if(count==0)out[count++]=0; // пустой стартовый слот, без ложной тревоги
  return count;
}
uint8_t channelUiState(uint8_t ch){
  const uint8_t *rom=ch==0?cfg.address1:ch==1?cfg.address2:sensor3Cfg.address;
  if(!channelMonitored(ch))return 5;
  if(sensorStarting(ch)&&!channelReadOk(ch))return 5;
  if(!channelFound(ch))return 0;
  float temp=channelTemperature(ch);
  if(!channelReadOk(ch)||!validTemperature(temp))return 4;
  return temp>=*channelAlarmPtr(ch)?3:temp>=*channelWarningPtr(ch)?2:1;
}
// A single geometry rule for every font and value, including negative temperatures.
bool horizontalTftCards(){return screenCfg.layout==1 || (screenCfg.layout==2 && currentCount>1);}
static TftNumberScale130 currentNumberScale130={1,1};
static void formatTftTemperature130(uint8_t ch,char* value,size_t size){
  const uint8_t state=channelUiState(ch);const bool valid=state>=1&&state<=3;
  const bool stale=channelMonitored(ch)&&sensorLink112[ch].hasGood&&(!valid||sensorLink112[ch].stale);
  if(valid||stale)snprintf(value,size,stale?"~%.1f":"%.1f",channelTemperature(ch));else snprintf(value,size,"--");
}
static bool refreshTftScale130(){
  unsigned longest=2;
  for(uint8_t i=0;i<currentCount;++i){char val[22];formatTftTemperature130(currentMap[i],val,sizeof(val));unsigned len=strlen(val);if(len>longest)longest=len;}
  const auto next=tftLayoutScale130(tftHardwareActive113.model==1,screenCfg.layout,currentCount,displayFontChoice,longest);
  const bool changed=next.x!=currentNumberScale130.x||next.y!=currentNumberScale130.y;
  currentNumberScale130=next;return changed;
}
void drawTftNumber(const char *val,int x,int y,int w,int h,uint16_t color,uint16_t bg){
  const auto scale=currentNumberScale130;
  int tw=(int)strlen(val)*6*scale.x;
  tft.setTextSize(scale.x,scale.y);tft.setTextColor(color,bg);
  tft.setCursor(x+(w-tw)/2,y+(h-8*scale.y)/2);tft.print(val);
  tft.setTextSize(1);
}
void drawChannelFrame(CardBox b,uint8_t ch){
  MenuRenderScope _menuPaint;
  if(screenCfg.layout==2){
    const uint16_t bg=uiBg();
    tft.fillRect(b.x,b.y,b.w,b.h,bg);
    tft.drawFastHLine(b.x+5,b.y+b.h-1,b.w-10,uiBorder());
    uiLabel(b.x+8,b.y+18,horizontalTftCards()?126:b.w-16,channelName(ch),uiText(),bg);
    return;
  }
  tft.fillRoundRect(b.x,b.y,b.w,b.h,9,uiPanel());
  tft.drawRoundRect(b.x,b.y,b.w,b.h,9,uiBorder());
  tft.fillRoundRect(b.x+7,b.y+4,b.w-14,3,2,uiColor(ch==0?CYAN:ch==1?BLUE:ORANGE));
  char num[10];snprintf(num,sizeof(num),"%02u",(unsigned)(ch+1));
  tft.setTextSize(1);tft.setTextColor(uiMuted(),uiPanel());tft.setCursor(b.x+10,b.y+13);tft.print(num);
  uiLabel(b.x+29,b.y+23,horizontalTftCards()?112:b.w-38,channelName(ch),uiText(),uiPanel());
  if(!horizontalTftCards())tft.drawFastHLine(b.x+8,b.y+30,b.w-16,uiBorder());
}
void drawChannelValue(CardBox b,uint8_t ch){
  MenuRenderScope _menuPaint;
  float t=channelTemperature(ch);uint8_t state=channelUiState(ch);
  uint16_t bg=uiPanel();const bool valid=state>=1&&state<=3;
  const uint16_t color=uiColor(state==3?RED:state==2?ORANGE:WHITE);
  const char *status=state==3?"АВАРИЯ":state==2?"ВНИМАНИЕ":state==1?"НОРМА":state==5?(channelMonitored(ch)?"ОЖИДАНИЕ":"РЕЗЕРВ"):state==4?"СБОЙ ЧТЕНИЯ":"НЕТ СВЯЗИ";
  const bool stale=channelMonitored(ch)&&sensorLink112[ch].hasGood&&(!valid||sensorLink112[ch].stale);
  if(stale&&valid&&state==1)status="СТАРЫЕ ДАННЫЕ";
  char val[22];formatTftTemperature130(ch,val,sizeof(val));
  if(screenCfg.layout==2){
    bg=uiBg();
    if(horizontalTftCards()){
      tft.fillRect(b.x+5,b.y+21,128,b.h-23,bg);
      tft.fillRect(b.x+138,b.y+3,b.w-144,b.h-5,bg);
      uiLabel(b.x+8,b.y+b.h-5,122,status,valid?uiSeverity(state):uiMuted(),bg);
      drawTftNumber(val,b.x+138,b.y+3,b.w-144,b.h-5,valid?color:uiMuted(),bg);
    }else{
      tft.fillRect(b.x+5,b.y+24,b.w-10,b.h-26,bg);
      drawTftNumber(val,b.x+7,b.y+25,b.w-14,b.h-55,valid?color:uiMuted(),bg);
      uiLabel(b.x+8,b.y+b.h-9,b.w-16,status,valid?uiSeverity(state):uiMuted(),bg);
    }
    return;
  }
  if(horizontalTftCards()){
    tft.fillRect(b.x+9,b.y+26,134,b.h-29,bg);
    tft.fillRect(b.x+146,b.y+8,b.w-155,b.h-15,bg);
    uiLabel(b.x+10,b.y+b.h-5,132,status,valid?uiSeverity(state):uiMuted(),bg);
    drawTftNumber(val,b.x+146,b.y+8,b.w-155,b.h-15,valid?color:uiMuted(),bg);
    return;
  }
  tft.fillRect(b.x+3,b.y+34,b.w-6,b.h-41,bg);
  drawTftNumber(val,b.x+8,b.y+34,b.w-16,b.h-80,valid?color:uiMuted(),bg);
  uiLabel(b.x+9,b.y+b.h-32,b.w-18,status,state==5?uiMuted():uiSeverity(state),bg);
  int bw=b.w-20;
  tft.fillRoundRect(b.x+10,b.y+b.h-15,bw,4,2,uiBorder());
  if(valid){
    float warn=*channelWarningPtr(ch),alarm=*channelAlarmPtr(ch);
    float r=(alarm>warn)?(t-warn)/(alarm-warn):0;
    if(r<0)r=0;if(r>1)r=1;
    int fill=(int)(r*bw);
    if(fill>0)tft.fillRoundRect(b.x+10,b.y+b.h-15,fill,4,2,uiSeverity(state));
  }
}
// Native-resolution home screen for ST7735S: text stays readable, unlike
// the scaled legacy settings screens. Only changed cards are repainted.
static void compactLabel113(int x,int y,int maxWidth,const char* label,uint16_t color,uint16_t bg){
  char text[96];size_t n=strlen(label);if(n>=sizeof(text))n=sizeof(text)-1;
  while(n&&((uint8_t)label[n]&0xc0)==0x80)--n;memcpy(text,label,n);text[n]=0;
  compactFont113.setFont(u8g2_font_6x12_t_cyrillic);
  while(n&&compactFont113.getUTF8Width(text)>maxWidth){do{--n;}while(n&&((uint8_t)text[n]&0xc0)==0x80);text[n]=0;}
  compactFont113.setForegroundColor(color);compactFont113.setBackgroundColor(bg);compactFont113.setFontMode(1);compactFont113.drawUTF8(x,y,text);
}
static void compactTop113(bool force){
  uint32_t now=millis();bool changed=updateTftBatteryLevel();static char previous[64]={};static uint16_t oldColor=0;static uint32_t last=0;
  if(!force&&!changed&&now-last<300UL)return;last=now;
  IPAddress sta=WiFi.localIP();bool connected=usableStaAddress(sta);IPAddress ip=connected?sta:WiFi.softAPIP();
  char status[40]={};if(screenCfg.showIp&&(connected||wifiAPEnabled))snprintf(status,sizeof(status),"%u.%u.%u.%u",ip[0],ip[1],ip[2],ip[3]);else if(screenCfg.showWifi)snprintf(status,sizeof(status),"%s",connected?"Wi-Fi OK":wifiAPEnabled?"AP":"Wi-Fi --");
  char bat[8]={};if(screenCfg.showBattery){if(tftBatteryValid)snprintf(bat,sizeof(bat),"%u%%",(unsigned)tftBatteryPercent);else strcpy(bat,"--%");}
  int8_t alert=currentTopAlertState();uint16_t color=uiColor(alert==2?RED:alert==1?ORANGE:GREEN);bool blink=alert==2&&screenCfg.blinkAlarm&&((now/430UL)&1);
  if(blink)color=uiHeader();char sig[64];snprintf(sig,sizeof(sig),"%s|%s|%d",status,bat,(int)alert);
  if(!force&&!titleChanged&&!changed&&oldColor==color&&!strcmp(previous,sig))return;
  strcpy(previous,sig);oldColor=color;titleChanged=false;
  tftSmall113.fillRect(0,0,160,22,uiHeader());tftSmall113.drawFastHLine(0,21,160,uiBorder());
  compactLabel113(3,10,screenCfg.showBattery?116:150,customTitle,uiAccent(),uiHeader());
  compactLabel113(3,20,125,status,uiText(),uiHeader());
  if(screenCfg.showBattery)compactLabel113(130,10,30,bat,uiColor(tftBatteryCritical?RED:tftBatteryLow?YELLOW:WHITE),uiHeader());
  tftSmall113.fillCircle(151,17,3,color);
}
static void compactCard113(uint8_t index,uint8_t ch){
  const int count=currentCount,h=86/count,y=23+index*h;const uint16_t bg=screenCfg.layout==2?uiBg():uiPanel();
  tftSmall113.fillRoundRect(2,y,156,h-2,4,bg);tftSmall113.drawRoundRect(2,y,156,h-2,4,uiBorder());
  uint8_t st=channelUiState(ch);bool valid=st>=1&&st<=3;bool stale=channelMonitored(ch)&&sensorLink112[ch].hasGood&&(!valid||sensorLink112[ch].stale);
  const char* status=st==3?"АВАРИЯ":st==2?"ВНИМАНИЕ":st==1?(stale?"СТАРЫЕ":"НОРМА"):st==4?"СБОЙ ЧТЕНИЯ":st==0?"НЕТ СВЯЗИ":channelMonitored(ch)?"ОЖИДАНИЕ":"РЕЗЕРВ";
  uint16_t color=stale&&!valid?uiColor(ORANGE):st==3?uiColor(RED):st==2?uiColor(ORANGE):valid?uiText():uiMuted();
  char val[22];formatTftTemperature130(ch,val,sizeof(val));
  int x=74,w=80,ty=y,th=h-2;
  if(count==1){x=6;w=148;ty=y+17;th=h-37;compactLabel113(6,y+13,148,channelName(ch),uiText(),bg);compactLabel113(6,y+h-7,148,status,color,bg);}
  else{compactLabel113(6,y+11,66,channelName(ch),uiText(),bg);compactLabel113(6,y+h-5,66,status,color,bg);}
  const auto scale=currentNumberScale130;int tw=strlen(val)*6*scale.x;
  tftSmall113.setTextSize(scale.x,scale.y);tftSmall113.setTextColor(color,bg);tftSmall113.setCursor(x+(w-tw)/2,ty+(th-8*scale.y)/2);tftSmall113.print(val);tftSmall113.setTextSize(1);
}
void drawMainStatus(){
  MenuRenderScope _menuPaint;
  if(tftHardwareActive113.model==1){tftSmall113.fillRect(0,110,160,18,uiBg());tftSmall113.drawFastHLine(2,110,156,uiBorder());compactLabel113(3,123,screenCfg.showTimer?98:154,processModes[cfg.processMode],cfg.processMode?uiAccent():uiMuted(),uiBg());shownTimerSecond=0xFFFFFFFFUL;return;}
  const uint16_t bg=uiHeader(),ink=cfg.processMode?uiAccent():uiMuted();
  tft.fillRect(0,202,320,38,bg);
  tft.drawFastHLine(0,202,320,uiBorder());
  tft.fillCircle(14,221,4,ink);
  uiLabel(27,226,screenCfg.showTimer?134:278,processModes[cfg.processMode],uiText(),bg);
  if(screenCfg.showTimer){
    tft.drawCircle(181,222,7,uiMuted());tft.drawFastHLine(179,212,5,uiMuted());
    tft.drawFastVLine(181,217,5,uiMuted());tft.drawLine(181,222,184,224,uiMuted());
  }
  shownTimerSecond=0xFFFFFFFFUL;
}
void drawMainTimer(){
  if(!screenCfg.showTimer)return;
  unsigned long seconds=processElapsed/1000UL;
  if(processTimerRunning)seconds+=(millis()-processStarted)/1000UL;
  if(seconds==shownTimerSecond)return;
  shownTimerSecond=seconds;
  char buf[20];snprintf(buf,sizeof(buf),"%02lu:%02lu:%02lu",seconds/3600UL,(seconds/60UL)%60UL,seconds%60UL);
  if(tftHardwareActive113.model==1){tftSmall113.fillRect(105,112,55,16,uiBg());compactLabel113(106,123,54,buf,uiText(),uiBg());return;}
  const int len=(int)strlen(buf);
  // Fixed right edge, including timers longer than 99 hours.
  static int oldLen=0;
  if(len!=oldLen){tft.fillRect(192,213,122,18,uiHeader());oldLen=len;}
  tft.setTextSize(2);tft.setTextColor(uiText(),uiHeader());
  tft.setCursor(312-len*12,214);tft.print(buf);tft.setTextSize(1);
}
void drawMainStatic(){
  MenuRenderScope _menuPaint;
  if(tftHardwareActive113.model==1){
    tftSmall113.fillScreen(uiBg());compactTop113(true);uint8_t channels[3];currentCount=getVisibleSensorChannels(channels);
    for(uint8_t i=0;i<3;i++){currentMap[i]=i<currentCount?channels[i]:255;shownState[i]=-1;}
    refreshTftScale130();for(uint8_t i=0;i<currentCount;i++)compactCard113(i,currentMap[i]);drawMainStatus();return;
  }
  tft.fillRect(0,36,320,204,uiBg());
  shownWifiState=-1;drawTopStatusBar(true);
  uint8_t channels[3];currentCount=getVisibleSensorChannels(channels);
  for(uint8_t i=0;i<3;i++)currentMap[i]=(i<currentCount)?channels[i]:255;
  if(horizontalTftCards()){
    const int h=screenCfg.layout==2?(150-(currentCount-1)*6)/currentCount:46;
    for(uint8_t i=0;i<currentCount;i++){visibleCards[i]={10,(int16_t)(45+i*(h+6)),300,(int16_t)h};}
  }else if(currentCount==1)visibleCards[0]={12,46,296,150};
  else if(currentCount==2){visibleCards[0]={9,46,148,150};visibleCards[1]={163,46,148,150};}
  else for(uint8_t i=0;i<currentCount;i++)visibleCards[i]={(int16_t)(4+i*106),46,100,150};
  for(uint8_t i=0;i<currentCount;i++){
    drawChannelFrame(visibleCards[i],channels[i]);shownState[i]=-1;shownTemp1=shownTemp2=shownTemp3=999.0f;
  }
  drawMainStatus();
}
void updateMainDisplay(){
  if(screenBlanked)return;
  uint8_t channels[3];uint8_t count=getVisibleSensorChannels(channels);bool change=count!=currentCount;
  for(uint8_t i=0;i<count&&!change;i++)if(currentMap[i]!=channels[i])change=true;
  if(change)drawMainStatic();
  const bool fontChanged=refreshTftScale130();
  if(tftHardwareActive113.model==1)compactTop113(false);else drawTopStatusBar(false);
  for(uint8_t i=0;i<currentCount;i++){
    uint8_t ch=currentMap[i],st=channelUiState(ch);
    float val=channelTemperature(ch);
    float *shown=ch==0?&shownTemp1:ch==1?&shownTemp2:&shownTemp3;
    bool stale=channelMonitored(ch)&&sensorLink112[ch].hasGood&&(sensorLink112[ch].stale||!channelReadOk(ch));
    if(fontChanged || shownState[i]!=st || shownStale112[i]!=stale || ((st>=1&&st<=3)&&fabs(val-*shown)>=0.1f)){
      if(tftHardwareActive113.model==1)compactCard113(i,ch);else drawChannelValue(visibleCards[i],ch);shownState[i]=st;shownStale112[i]=stale;*shown=val;
    }
  }
}
void updateProcessTimer(){
  const bool shouldRun=cfg.processMode!=0;const unsigned long now=millis();
  if(shouldRun&&!processTimerRunning){processElapsed=0;processStarted=now;processTimerRunning=true;shownTimerSecond=0xFFFFFFFFUL;addWebEvent("Начат новый запуск",0);}
  else if(!shouldRun&&processTimerRunning){processElapsed+=now-processStarted;processTimerRunning=false;shownTimerSecond=0xFFFFFFFFUL;}
}
// Главное меню: единый вертикальный список, управляемый энкодером.
static void refreshMenuAlert(){
  if(page==PAGE_MAIN || screenBlanked)return;
  uint8_t level=0,channel=0;
  for(uint8_t i=0;i<3;i++){
    uint8_t state=channelUiState(i);
    uint8_t priority=state==3?3:(state==4||state==0)?2:state==2?1:0;
    if(priority>level){level=priority;channel=i+1;}
  }
  bool battery=batteryCritical();
  int key=(level<<4)|(channel<<1)|battery;
  if(key==menuAlertKey)return;
  menuAlertKey=key;
  uint16_t bg=key?(level==3||battery?0xB104:0x9340):uiHeader();
  tft.fillRect(0,0,242,35,bg);
  char title[64];
  if(level)snprintf(title,sizeof(title),"%s %u%s",level==3?"АВАРИЯ":level==2?"СБОЙ ДАТЧИКА":"ПОРОГ",
    (unsigned)channel,battery?" АКБ!":"");
  else snprintf(title,sizeof(title),"%s",battery?"КРИТИЧЕСКИЙ ЗАРЯД":menuTitle);
  uiLabel(12,25,224,title,key?0xffff:uiText(),bg);
}
#include "CydSignals.h"
#define MENU_COUNT 8
#define SUBMENU_VISIBLE 5
const char *menuShortLabels[MENU_COUNT]={"НА ГЛАВНУЮ","ДАТЧИКИ","ПРОЦЕСС","СЕТЬ","ДИСПЛЕЙ","БАТАРЕЯ","СИСТЕМА","СИГНАЛЫ"};
const char *menuDescriptions[MENU_COUNT]={"Мониторинг","Каналы и пороги","Режим и время","Wi-Fi","Вид экрана","Заряд","CYD7","Звук и свет"};
const char *processLabels[3]={"РЕЖИМ АППАРАТА","СБРОС ТАЙМЕРА","НАЗАД"};
const char *networkLabels[4]={"ДОМАШНЯЯ СЕТЬ","ТОЧКА ДОСТУПА","IP-АДРЕС","НАЗАД"};
const char *systemLabels[4]={"ВЕРСИЯ ПРОШИВКИ","ДИАГНОСТИКА","ПЕРЕЗАГРУЗКА","НАЗАД"};
// One grid for rendering and hit testing, row-major.
static constexpr uint8_t tileOrder[8]={1,2,7,4,3,5,6,0};
static int tileAt(int x,int y){
  if(x<6||x>=314||y<40||y>=236||x==159||x==160)return -1;
  int row=(y-40)/49;
  if((y-40)%49>=46)return -1;
  return tileOrder[row*2+(x>=161)];
}
void drawMenuRow(uint8_t index,bool selected){
  MenuRenderScope _menuPaint;
  if(index>=MENU_COUNT)return;
  int slot=0;while(slot<8&&tileOrder[slot]!=index)slot++;
  if(slot==8)return;
  int x=6+155*(slot%2),y=40+49*(slot/2);
  uint16_t bg=selected?uiSelected():uiPanel(),c=uiAccent();
  tft.fillRoundRect(x,y,153,46,9,bg);
  if(selected)tft.drawRoundRect(x,y,153,46,9,c);
  if(index==7){
    for(int k=-2;k<=2;k++){int h=10-abs(k)*3;tft.drawFastVLine(x+19+4*k,y+22-h,2*h+1,c);}
  }else drawUiIcon(index==6?3:index==3?7:index,x+19,y+21,c);
  uiLabel(x+36,y+19,114,menuShortLabels[index],uiText(),bg);
  char value[24];const char *detail=menuDescriptions[index];uint16_t detailColor=uiMuted();
  if(index==1){unsigned ready=0,total=0;for(uint8_t ch=0;ch<3;ch++)if(channelMonitored(ch)){++total;if(channelFound(ch)&&channelReadOk(ch)&&validTemperature(channelTemperature(ch)))++ready;}snprintf(value,sizeof(value),"%u/%u",ready,total);detail=value;detailColor=ready==total&&total?uiAccent():uiColor(YELLOW);}
  else if(index==2)detail=processModes[cfg.processMode];
  else if(index==3)detail=homeWifiConnectedNow()?"Wi-Fi OK":wifiAPEnabled?"AP":"НЕТ СЕТИ";
  else if(index==4){const char *themes[]={"ГРАФИТ","ЧЕРНЫЙ","КОНТРАСТ","ИЗУМРУД","ЯНТАРЬ","ИНДУСТРИЯ"};detail=themes[screenCfg.theme<6?screenCfg.theme:0];}
  else if(index==5){if(tftBatteryValid)snprintf(value,sizeof(value),"%u%%",(unsigned)tftBatteryPercent);else snprintf(value,sizeof(value),"--%%");detail=value;}
  uiLabel(x+36,y+37,111,detail,detailColor,bg);
}
void drawMenu(){
  MenuRenderScope _menuPaint;
  menuTop=0;
  drawScreenHeader("МЕНЮ");
  queuePaint(PAINT_MENU);
}
uint8_t submenuCount(){return menuPosition==1?5:menuPosition==2?3:4;}
void drawSubmenuRow(uint8_t i,bool selected){
  MenuRenderScope _menuPaint;
  if(i>=submenuCount())return;
  const int step=198/submenuCount();int y=40+i*step+(step-34)/2;uint16_t bg=selected?uiSelected():uiPanel();
  tft.fillRoundRect(10,40+i*step,300,step-4,7,bg);
  tft.drawRoundRect(10,40+i*step,300,step-4,7,selected?uiAccent():uiBorder());
  const char *label=menuPosition==1?(i==4?"НАЗАД":i==3?"ПОИСК ДАТЧИКОВ":channelName(i)):
                    menuPosition==2?processLabels[i]:menuPosition==3?networkLabels[i]:systemLabels[i];
  drawUiIcon(i==submenuCount()-1?6:menuPosition==1?1:menuPosition==2?2:menuPosition==3?7:3,27,y+16,selected?uiAccent():uiMuted());
  uiLabel(46,y+22,157,label,selected?uiAccent():uiText(),bg);
  if(menuPosition==1&&i<3){char val[24];uint8_t st=channelUiState(i);
    snprintf(val,sizeof(val),"%s",st==5?(channelMonitored(i)?"СТАРТ":"РЕЗЕРВ"):st==0?"НЕТ СВЯЗИ":st==4?"ОШИБКА":st==3?"АВАРИЯ":st==2?"ПОРОГ":"НОРМА");
    uiLabel(205,y+22,96,val,uiSeverity(st),bg);
  }else if(menuPosition==2&&i==0){
    uiLabel(205,y+22,89,processModes[cfg.processMode],uiAccent(),bg);
  }else if(menuPosition==1&&i==3){
    char count[28];snprintf(count,sizeof(count),"Найдено %u",(unsigned)detectedSensorCount);
    uiLabel(201,y+22,102,menuScanPending?"Поиск...":count,uiAccent(),bg);
  }else if(menuPosition==3&&i==0){
    uiLabel(207,y+22,94,homeWifiConnectedNow()?"В СЕТИ":"НЕТ СВЯЗИ",uiAccent(),bg);
  }else if(menuPosition==3&&i==1){
    uiLabel(249,y+22,49,wifiAPEnabled?"ВКЛ":"ВЫКЛ",uiAccent(),bg);
  }
}
void drawSubmenu(){
  MenuRenderScope _menuPaint;
  submenuTop=0;
  drawScreenHeader(menuShortLabels[menuPosition]);
  queuePaint(PAINT_SUBMENU);

}
void moveSubmenuSelection(int oldPosition){
  if(oldPosition==submenuPosition)return;
  if(deferredPaint!=PAINT_SUBMENU||(deferredDrawn117&(1U<<oldPosition)))drawSubmenuRow((uint8_t)oldPosition,false);
  drawSubmenuRow((uint8_t)submenuPosition,true);if(deferredPaint==PAINT_SUBMENU)deferredDrawn117|=1U<<submenuPosition;
}
void drawSystemInfo(){
  MenuRenderScope _menuPaint;
  const bool net=menuPosition==3;
  drawScreenHeader(net?networkLabels[submenuPosition]:systemLabels[submenuPosition]);
  char text[80];
  if(net){
    bool connected=homeWifiConnectedNow();
    uiLabel(14,65,288,"Домашняя сеть",uiMuted(),uiBg());
    String ssid=connected?WiFi.SSID():"Нет подключения";
    uiLabel(14,90,288,ssid.c_str(),uiText(),uiBg());
    uiLabel(14,115,288,connected?WiFi.localIP().toString().c_str():"—",uiAccent(),uiBg());
    uiLabel(14,155,288,"Точка доступа",uiMuted(),uiBg());
    uiLabel(14,181,288,wifiAPEnabled?WiFi.softAPIP().toString().c_str():"Выключена",uiAccent(),uiBg());
  }else if(submenuPosition==0){
    uiLabel(14,82,288,"DISTILLER PRO",uiMuted(),uiBg());
    uiLabel(14,121,288,DISTILLER_FIRMWARE_VERSION,uiAccent(),uiBg());
    uiLabel(14,161,288,"ESP32 CYD",uiText(),uiBg());
  }else{
    snprintf(text,sizeof(text),"Время работы %lu мин",millis()/60000UL);
    uiLabel(14,72,288,text,uiText(),uiBg());
    snprintf(text,sizeof(text),"Свободно RAM %u КБ",(unsigned)(ESP.getFreeHeap()/1024));
    uiLabel(14,105,288,text,uiText(),uiBg());
    snprintf(text,sizeof(text),"Найдено датчиков %u",(unsigned)detectedSensorCount);
    uiLabel(14,138,288,text,uiText(),uiBg());
    snprintf(text,sizeof(text),"Ошибок записи %lu",(unsigned long)settingsWriteFailures);
    uiLabel(14,171,288,text,uiText(),uiBg());
  }
  drawScreenFooter("Нажать: назад");
}
void drawTimerResetRow(uint8_t i){
  MenuRenderScope _menuPaint;
  int y=95+i*42;uint16_t bg=i==timerResetChoice?uiSelected():uiPanel();
  tft.fillRoundRect(18,y,284,36,7,bg);
  tft.drawRoundRect(18,y,284,36,7,i==timerResetChoice?uiAccent():uiBorder());
  uiLabel(34,y+23,252,i==0?(page==PAGE_REBOOT?"ПЕРЕЗАГРУЗИТЬ":"ДА, СБРОСИТЬ"):"ОТМЕНА",i==timerResetChoice?uiAccent():uiText(),bg);
}
void drawTimerResetConfirm(){
  MenuRenderScope _menuPaint;
  drawScreenHeader(page==PAGE_REBOOT?"ПЕРЕЗАГРУЗКА":"СБРОС ТАЙМЕРА");
  uiLabel(15,69,290,page==PAGE_REBOOT?"Перезагрузить устройство?":"Обнулить время процесса?",uiText(),uiBg());
  drawTimerResetRow(0);drawTimerResetRow(1);
  drawScreenFooter("Нажать: подтвердить выбор");
}
uint8_t channelDetailPosition=0;
void drawChannelDetailRow(uint8_t i,bool selected){
  MenuRenderScope _menuPaint;
  const char *items[4]={"ПРЕДУПРЕЖДЕНИЕ","АВАРИЯ","КАЛИБРОВКА","НАЗАД"};
  int y=47+i*38;uint16_t bg=selected?uiSelected():uiPanel();
  tft.fillRoundRect(10,y,300,34,6,bg);tft.drawRoundRect(10,y,300,34,6,selected?uiAccent():uiBorder());
  uiLabel(19,y+22,176,items[i],selected?uiAccent():uiText(),bg);
  if(i<3){char v[18];snprintf(v,sizeof(v),"%.1f C",i==0?*channelWarningPtr(alarmChannel):i==1?*channelAlarmPtr(alarmChannel):*channelOffsetPtr(alarmChannel));
    uiLabel(224,y+22,78,v,uiMuted(),bg);}
}
void drawChannelDetail(){
  MenuRenderScope _menuPaint;
  char h[36];snprintf(h,sizeof(h),"КАНАЛ %u",(unsigned)(alarmChannel+1));drawScreenHeader(h);
  queuePaint(PAINT_CHANNEL);
  drawScreenFooter("Нажать: открыть   НАЗАД — к каналам");
}
void drawValueAction(uint8_t i,bool selected){
  MenuRenderScope _menuPaint;
  const char *labels[3]={"ИЗМЕНИТЬ","СОХРАНИТЬ","НАЗАД"};
  int x=9+i*103,y=177;uint16_t bg=selected?uiSelected():uiPanel();
  tft.fillRoundRect(x,y,96,29,6,bg);
  tft.drawRoundRect(x,y,96,29,6,selected?(valueEditing?uiColor(YELLOW):uiAccent()):uiBorder());
  uiLabel(x+8,y+19,82,labels[i],selected?uiAccent():uiText(),bg);
}
void drawValueActions(){for(uint8_t i=0;i<3;i++)drawValueAction(i,i==valueFocus);}
void drawValueNumber(){
  MenuRenderScope _menuPaint;
  tft.fillRoundRect(12,77,296,86,9,uiPanel());tft.drawRoundRect(12,77,296,86,9,uiBorder());
  char num[24];snprintf(num,sizeof(num),"%+.1f",valueDraft);
  const auto scale=tftSharedScale130(strlen(num),259,64,5+(displayFontChoice==1?-1:displayFontChoice==2?1:0));
  int tw=(int)strlen(num)*6*scale.x;
  tft.setTextSize(scale.x,scale.y);tft.setTextColor(uiAccent(),uiPanel());
  tft.setCursor(20+(259-tw)/2,85+(64-8*scale.y)/2);tft.print(num);tft.setTextSize(1);
  uiLabel(267,144,35,"°C",uiMuted(),uiPanel());
}
void drawValueEditor(const char *title,float value,float step,float minVal,float maxVal){
  MenuRenderScope _menuPaint;
  (void)value;
  drawScreenHeader(title);
  char name[38];snprintf(name,sizeof(name),"КАНАЛ %u   ШАГ %.1f C",(unsigned)(alarmChannel+1),step);
  uiLabel(18,64,275,name,uiMuted(),uiBg());
  drawValueNumber();drawValueActions();
  drawScreenFooter(valueEditing?"TOUCH_EDIT":"Коснитесь строки");
}
void drawOffset(){drawValueEditor("КАЛИБРОВКА",valueDraft,0.1f,-10,10);}
void drawAlarm(){drawValueEditor(editingWarning?"ПРЕДУПРЕЖДЕНИЕ":"АВАРИЙНЫЙ ПОРОГ",valueDraft,0.5f,-55,125);}
void drawOffsetValue(){drawValueNumber();}
void drawAlarmValue(){drawValueNumber();}
void beginValueEdit(){
  tftDraftRevision=settingsRevision;
  valueFocus=0;valueEditing=false;
  valueDraft=page==PAGE_OFFSET?*channelOffsetPtr(alarmChannel):
    (editingWarning?*channelWarningPtr(alarmChannel):*channelAlarmPtr(alarmChannel));
  if(page==PAGE_OFFSET)drawOffset();else drawAlarm();
}
void saveValueEdit(){
  if(tftDraftRevision!=settingsRevision){drawScreenFooter("Изменено. Откройте заново");return;}
  const Settings oldCfg=cfg;const Sensor3Store old3=sensor3Cfg;const uint32_t failures=settingsWriteFailures;
  if(page==PAGE_OFFSET)*channelOffsetPtr(alarmChannel)=valueDraft;
  else if(editingWarning)*channelWarningPtr(alarmChannel)=valueDraft;
  else *channelAlarmPtr(alarmChannel)=valueDraft;
  if(!validChannel110(*channelWarningPtr(alarmChannel),*channelAlarmPtr(alarmChannel),*channelOffsetPtr(alarmChannel))){cfg=oldCfg;sensor3Cfg=old3;drawScreenFooter("Проверьте пороги");return;}
  if(alarmChannel==2)saveSensor3Settings();else saveSettings();
  if(settingsWriteFailures!=failures){cfg=oldCfg;sensor3Cfg=old3;if(alarmChannel==2)saveSensor3Settings();else saveSettings();addWebEvent("TFT: ошибка записи порогов",1);drawScreenFooter("Ошибка записи Flash");return;}
  cydSignals.saved();
  page=PAGE_CHANNEL_DETAIL;drawChannelDetail();
}
void updateValueDraft(int delta){
  if(page==PAGE_OFFSET){valueDraft+=delta*0.1f;
    if(valueDraft< -10)valueDraft=-10;if(valueDraft>10)valueDraft=10;}
  else {valueDraft+=delta*0.5f;
    float minV=editingWarning?-55.0f:*channelWarningPtr(alarmChannel)+0.5f;
    float maxV=editingWarning?*channelAlarmPtr(alarmChannel)-0.5f:125.0f;
    if(valueDraft<minV)valueDraft=minV;if(valueDraft>maxV)valueDraft=maxV;}
  // Не пишем EEPROM и не меняем рабочие пороги до СОХРАНИТЬ.
  drawValueNumber();
}
void drawModeAction(uint8_t i,bool selected){
  MenuRenderScope _menuPaint;
  const char *labels[3]={"ИЗМЕНИТЬ","СОХРАНИТЬ","НАЗАД"};
  int x=9+i*103,y=177;uint16_t bg=selected?uiSelected():uiPanel();
  tft.fillRoundRect(x,y,96,29,6,bg);tft.drawRoundRect(x,y,96,29,6,selected?(modeEditing?uiColor(YELLOW):uiAccent()):uiBorder());
  uiLabel(x+8,y+19,82,labels[i],selected?uiAccent():uiText(),bg);
}
void drawModeValue(){
  MenuRenderScope _menuPaint;
  tft.fillRoundRect(11,76,298,81,10,uiPanel());tft.drawRoundRect(11,76,298,81,10,uiBorder());
  uiLabel(28,123,264,processModes[modeDraft],uiAccent(),uiPanel());
}
void drawMode(){
  MenuRenderScope _menuPaint;
  drawScreenHeader("РЕЖИМ");drawModeValue();
  for(uint8_t i=0;i<3;i++)drawModeAction(i,i==modeFocus);
  drawScreenFooter(modeEditing?"TOUCH_EDIT":"Коснитесь строки");
}
void beginModeEdit(){tftDraftRevision=settingsRevision;modeDraft=cfg.processMode;modeFocus=0;modeEditing=false;drawMode();}
void finishModeEdit(bool save){
  if(save&&tftDraftRevision!=settingsRevision){drawScreenFooter("Изменено. Откройте заново");return;}
  if(save&&onlineOtaWriting&&modeDraft!=0){addWebEvent("Сначала завершите операцию OTA",1);drawScreenFooter("Завершите OTA");return;}
  if(save){const uint8_t old=cfg.processMode;const uint32_t failures=settingsWriteFailures;cfg.processMode=modeDraft;saveSettings();if(settingsWriteFailures!=failures){cfg.processMode=old;saveSettings();addWebEvent("TFT: ошибка сохранения режима",1);drawScreenFooter("Ошибка записи Flash");return;}updateProcessTimer();}
  if(save)cydSignals.saved();
  page=PAGE_SUBMENU;menuPosition=2;submenuPosition=0;submenuTop=0;drawSubmenu();
}

void drawBatteryRow(uint8_t i,bool selected){
  MenuRenderScope _menuPaint;
  const char *labels[5]={"ПОПРАВКА ADC","НИЖНИЙ ПОРОГ","ТРЕНД НАПРЯЖЕНИЯ","СОХРАНИТЬ","НАЗАД"};
  const int y=62+i*30;uint16_t bg=selected?uiSelected():uiPanel();
  tft.fillRoundRect(9,y,302,27,6,bg);
  tft.drawRoundRect(9,y,302,27,6,selected?(batteryEditing?uiColor(YELLOW):uiAccent()):uiBorder());
  uiLabel(17,y+18,204,labels[i],selected?uiAccent():uiText(),bg);
  char v[32];v[0]=0;
  if(i==0)snprintf(v,sizeof(v),"%.3f",batteryDraft.calibration);
  else if(i==1)snprintf(v,sizeof(v),"%.2f B",batteryDraft.lowVoltage);
  else if(i==2)snprintf(v,sizeof(v),"%s",batteryDraft.chargingDetection?"ВКЛ":"ВЫКЛ");
  if(v[0])uiLabel(232,y+18,70,v,selected?uiAccent():uiMuted(),bg);
}
void drawBatteryPage(){
  MenuRenderScope _menuPaint;
  drawScreenHeader("АККУМУЛЯТОР");
  char summary[64];batterySummary(summary,sizeof(summary));uiLabel(12,56,296,summary,uiText(),uiBg());
  queuePaint(PAINT_BATTERY);
  drawScreenFooter(batteryEditing?"TOUCH_EDIT":"Коснитесь строки");
}
void changeBatteryValue(int delta){
  if(batteryMenuItem==0){batteryDraft.calibration+=delta*0.005f;
    if(batteryDraft.calibration<0.70f)batteryDraft.calibration=0.70f;
    if(batteryDraft.calibration>1.30f)batteryDraft.calibration=1.30f;}
  else if(batteryMenuItem==1){batteryDraft.lowVoltage+=delta*0.01f;
    if(batteryDraft.lowVoltage<3.00f)batteryDraft.lowVoltage=3.00f;
    if(batteryDraft.lowVoltage>3.60f)batteryDraft.lowVoltage=3.60f;}
  else if(batteryMenuItem==2 && (delta%2))batteryDraft.chargingDetection=!batteryDraft.chargingDetection;
}
void beginBatteryEdit(){batteryDraft=batteryCfg;batteryMenuItem=0;batteryEditing=false;drawBatteryPage();}
void finishBatteryEdit(bool save){
  batteryEditing=false;
  if(save&&!commitBatteryPrefs(batteryDraft,batteryDraft.calibration!=batteryCfg.calibration)){
    drawBatteryPage();drawScreenFooter("Ошибка записи · повторите");return;
  }
  if(save)cydSignals.saved();
  page=PAGE_MENU;drawMenu();
}
#define DISPLAY_OPTIONS 16
#define DISPLAY_GROUP_COUNT 4
#define DISPLAY_GROUP_ROWS 5
constexpr uint8_t DISPLAY_CALIBRATE_ROW = DISPLAY_GROUP_COUNT;
constexpr uint8_t DISPLAY_TOUCH_ROW = DISPLAY_CALIBRATE_ROW + 1;
constexpr uint8_t DISPLAY_HUB_ROWS = DISPLAY_TOUCH_ROW + 1;
constexpr int DISPLAY_HUB_TOP = 39;
constexpr int DISPLAY_HUB_STEP = 28;
constexpr int DISPLAY_HUB_HEIGHT = 26;
constexpr int DISPLAY_GROUP_TOP = 44;
constexpr int DISPLAY_GROUP_STEP = 33;
constexpr int DISPLAY_GROUP_HEIGHT = 30;
constexpr int DISPLAY_CHOICE_TOP = 40;
const char *displayLabels[DISPLAY_OPTIONS]={"ТЕМА","АКЦЕНТ","ВИД КАРТОЧЕК","ЯРКОСТЬ ЦВЕТОВ",
  "АВТОЗАТЕМНЕНИЕ","ГАСИТЬ ЭКРАН","АВТОВОЗВРАТ","РАЗМЕР ЦИФР","ЧИСЛО КАРТОЧЕК",
  "ОСНОВНОЙ КАНАЛ","ПОКАЗЫВАТЬ IP","ЗНАЧОК WI-FI","АККУМУЛЯТОР","ТАЙМЕР","МИГАНИЕ АВАРИИ","АНИМАЦИИ"};
const char *displayGroups[4]={"ОФОРМЛЕНИЕ","КАРТОЧКИ","ПОВЕДЕНИЕ","ИНДИКАТОРЫ"};
const char *displayGroupHints[4]={"Тема и цвета","Вид и цифры","Сон и возврат","Wi-Fi, заряд, IP"};
// Каждая группа содержит ровно 4 настройки + очевидный НАЗАД.
const uint8_t displayGroupOptions[4][4]={
  {0,1,3,15},   // тема, акцент, яркость, анимации
  {2,7,8,9},    // вид, цифры, количество, основной канал
  {4,5,6,14},  // автозатемнение, сон, возврат, авария
  {10,11,12,13} // IP, Wi-Fi, батарея, таймер
};
const uint16_t displayIdleTimes[5]={0,30,60,120,300};
const uint16_t displayReturnTimes[5]={0,15,30,60,120};
void displayValue(uint8_t i,char *value,size_t size){
  switch(i){
  case 0:snprintf(value,size,"%s",screenCfg.theme==0?"ГРАФИТ":screenCfg.theme==1?"ЧЕРНЫЙ":screenCfg.theme==2?"КОНТРАСТ":screenCfg.theme==3?"ИЗУМРУД":screenCfg.theme==4?"ЯНТАРЬ":"ИНДУСТРИЯ");break;
  case 1:snprintf(value,size,"%s",screenCfg.accent==0?"МЯТА":screenCfg.accent==1?"СИНИЙ":"ЯНТАРЬ");break;
  case 2:snprintf(value,size,"%s",screenCfg.layout==0?"КАРТОЧКИ":screenCfg.layout==1?"СПИСОК":"КРУПНЫЙ");break;
  case 3:snprintf(value,size,"%s",screenCfg.brightness==0?"100%%":screenCfg.brightness==1?"78%%":"55%%");break;
  case 4:snprintf(value,size,"%s",screenCfg.autoDim?"ВКЛ":"ВЫКЛ");break;
  case 5:if(!screenCfg.sleepCode)snprintf(value,size,"ВЫКЛ");else snprintf(value,size,"%u С",(unsigned)displayIdleTimes[screenCfg.sleepCode]);break;
  case 6:if(!screenCfg.returnCode)snprintf(value,size,"ВЫКЛ");else snprintf(value,size,"%u С",(unsigned)displayReturnTimes[screenCfg.returnCode]);break;
  case 7:snprintf(value,size,"%s",displayFontChoice==0?"СТАНДАРТ":displayFontChoice==1?"КОМПАКТ":"КРУПНЫЙ");break;
  case 8:snprintf(value,size,"%u",(unsigned)displaySensorCount);break;
  case 9:if(!displayPrimaryChannel)snprintf(value,size,"АВТО");else snprintf(value,size,"КАНАЛ %u",(unsigned)displayPrimaryChannel);break;
  case 10:snprintf(value,size,"%s",screenCfg.showIp?"ДА":"НЕТ");break;
  case 11:snprintf(value,size,"%s",screenCfg.showWifi?"ДА":"НЕТ");break;
  case 12:snprintf(value,size,"%s",screenCfg.showBattery?"ДА":"НЕТ");break;
  case 13:snprintf(value,size,"%s",screenCfg.showTimer?"ДА":"НЕТ");break;
  case 14:snprintf(value,size,"%s",screenCfg.blinkAlarm?"ДА":"НЕТ");break;
  default:snprintf(value,size,"%s",screenCfg.animations?"ДА":"НЕТ");break;
  }
}
uint8_t displayOptionChoices(uint8_t option){
  if(option==0)return 6;
  if(option==5||option==6)return 5;
  if(option==9)return 4;
  if(option==8||option==0||option==1||option==2||option==3||option==7)return 3;
  return 2;
}
uint8_t currentDisplayOption(uint8_t option){
  switch(option){
  case 0:return screenCfg.theme;case 1:return screenCfg.accent;case 2:return screenCfg.layout;
  case 3:return screenCfg.brightness;case 4:return screenCfg.autoDim;
  case 5:return screenCfg.sleepCode;case 6:return screenCfg.returnCode;
  case 7:return displayFontChoice;case 8:return displaySensorCount-1;
  case 9:return displayPrimaryChannel;case 10:return screenCfg.showIp;
  case 11:return screenCfg.showWifi;case 12:return screenCfg.showBattery;
  case 13:return screenCfg.showTimer;case 14:return screenCfg.blinkAlarm;
  default:return screenCfg.animations;
  }
}
const char *displayChoiceLabel(uint8_t option,uint8_t value,char *buffer,size_t size){
  switch(option){
  case 0:{const char *v[]={"ГРАФИТ","ЧЕРНЫЙ","КОНТРАСТ","ИЗУМРУД","ЯНТАРЬ","ИНДУСТРИЯ"};return v[value];}
  case 1:{const char *v[]={"МЯТА","СИНИЙ","ЯНТАРЬ"};return v[value];}
  case 2:{const char *v[]={"КАРТОЧКИ","СПИСОК","КРУПНЫЙ"};return v[value];}
  case 3:{const char *v[]={"100%","78%","55%"};return v[value];}
  case 5:if(value==0)return "ВЫКЛ";snprintf(buffer,size,"%u СЕК",(unsigned)displayIdleTimes[value]);return buffer;
  case 6:if(value==0)return "ВЫКЛ";snprintf(buffer,size,"%u СЕК",(unsigned)displayReturnTimes[value]);return buffer;
  case 7:{const char *v[]={"СТАНДАРТ","КОМПАКТ","КРУПНЫЙ"};return v[value];}
  case 8:if(!value)return "1 КАРТОЧКА";snprintf(buffer,size,"%u КАРТОЧКИ",(unsigned)(value+1));return buffer;
  case 9:if(value==0)return "АВТО";snprintf(buffer,size,"КАНАЛ %u",(unsigned)value);return buffer;
  default:return value?"ВКЛЮЧЕНО":"ВЫКЛЮЧЕНО";
  }
}
void setDisplayOption(uint8_t option,uint8_t choice){
  if(choice>=displayOptionChoices(option))return;
  switch(option){
  case 0:screenCfg.theme=choice;break;case 1:screenCfg.accent=choice;break;
  case 2:screenCfg.layout=choice;break;case 3:screenCfg.brightness=choice;break;
  case 4:screenCfg.autoDim=choice;break;case 5:screenCfg.sleepCode=choice;break;
  case 6:screenCfg.returnCode=choice;break;case 7:displayFontChoice=choice;applyDisplayFont();break;
  case 8:displaySensorCount=choice+1;break;case 9:displayPrimaryChannel=choice;break;
  case 10:screenCfg.showIp=choice;break;case 11:screenCfg.showWifi=choice;break;
  case 12:screenCfg.showBattery=choice;break;case 13:screenCfg.showTimer=choice;break;
  case 14:screenCfg.blinkAlarm=choice;break;case 15:screenCfg.animations=choice;break;
  }
}
bool saveAllDisplaySettings(){eepromBatch=true;saveDisplayPrefs();saveWebPrefs();saveDisplayFontSettings();EEPROM.put(TFT_NIGHT_ADDR,tftNight);bool ok=finishEepromBatch();bumpSettingsRevision();return ok;}
// Каждое подтверждение сохраняется сразу. Для неизменённого значения flash не пишем.
bool saveOneDisplayOption(uint8_t option,uint8_t selected){
  const uint8_t old=currentDisplayOption(option);if(selected==old)return true;
  const uint32_t failures=settingsWriteFailures;setDisplayOption(option,selected);
  if(option==7)saveDisplayFontSettings();else if(option==8||option==9)saveWebPrefs();else saveDisplayPrefs();
  if(settingsWriteFailures!=failures){setDisplayOption(option,old);if(option==7)saveDisplayFontSettings();else if(option==8||option==9)saveWebPrefs();else saveDisplayPrefs();return false;}
  bumpSettingsRevision();return true;
}
void beginDisplayEdit(){displayMenuItem=0;drawDisplayPage();}
void finishDisplayEdit(){page=PAGE_MENU;drawMenu();}
void drawDisplayRow(uint8_t i,bool selected){
  MenuRenderScope _menuPaint;
  if(i>=DISPLAY_HUB_ROWS)return;
  const int y=DISPLAY_HUB_TOP+i*DISPLAY_HUB_STEP;uint16_t bg=selected?uiSelected():uiPanel();
  tft.fillRoundRect(10,y,300,DISPLAY_HUB_HEIGHT,5,bg);
  tft.drawRoundRect(10,y,300,DISPLAY_HUB_HEIGHT,5,selected?uiAccent():uiBorder());
  const bool group=i<DISPLAY_GROUP_COUNT;
  const bool calibrate=i==DISPLAY_CALIBRATE_ROW;
  const char *label=group?displayGroups[i]:calibrate?"КАЛИБРОВКА":"ТЕСТ КАСАНИЙ";
  const char *hint=group?displayGroupHints[i]:calibrate?"5 точек":"Проверка";
  uiLabel(20,y+18,155,label,selected?uiAccent():uiText(),bg);
  uiLabel(180,y+18,108,hint,uiMuted(),bg);
  uiLabel(293,y+18,13,">",uiAccent(),bg);
}
void drawDisplayPage(){
  MenuRenderScope _menuPaint;
  drawScreenHeader("ДИСПЛЕЙ");
  queuePaint(PAINT_DISPLAY);
  drawScreenFooter("Выберите раздел");
}
void moveDisplaySelection(uint8_t old){
  drawDisplayRow(old,false);drawDisplayRow(displayMenuItem,true);
}
void drawDisplayGroupRow(uint8_t i,bool selected){
  MenuRenderScope _menuPaint;
  if(i>=DISPLAY_GROUP_ROWS)return;
  int y=DISPLAY_GROUP_TOP+i*DISPLAY_GROUP_STEP;uint16_t bg=selected?uiSelected():uiPanel();
  tft.fillRoundRect(10,y,300,DISPLAY_GROUP_HEIGHT,6,bg);
  tft.drawRoundRect(10,y,300,DISPLAY_GROUP_HEIGHT,6,selected?uiAccent():uiBorder());
  if(i==4){uiLabel(22,y+20,264,"НАЗАД",selected?uiAccent():uiText(),bg);return;}
  uint8_t option=displayGroupOptions[displayGroup][i];
  uiLabel(20,y+20,203,displayLabels[option],selected?uiText():uiMuted(),bg);
  char v[24];displayValue(option,v,sizeof(v));
  uiLabel(232,y+20,70,v,selected?uiAccent():uiText(),bg);
}
void drawDisplayGroup(){
  MenuRenderScope _menuPaint;
  drawScreenHeader(displayGroups[displayGroup]);
  queuePaint(PAINT_DISPLAY_GROUP);
  drawScreenFooter("Значения сохраняются сразу");
}
static int displayChoiceStep(int count){return min(50,198/count);}
void drawDisplayChoiceRow(uint8_t i,bool selected){
  MenuRenderScope _menuPaint;
  const uint8_t n=displayOptionChoices(displayChoiceOption);
  if(i>n)return;
  const int h=displayChoiceStep(n+1)-3;int y=DISPLAY_CHOICE_TOP+i*(h+3);uint16_t bg=selected?uiSelected():uiPanel();
  tft.fillRoundRect(10,y,300,h,6,bg);
  tft.drawRoundRect(10,y,300,h,6,selected?uiAccent():uiBorder());
  if(i==n){uiLabel(35,y+h/2+5,230,"НАЗАД БЕЗ ИЗМЕНЕНИЙ",selected?uiAccent():uiText(),bg);return;}
  tft.drawCircle(24,y+h/2,6,selected?uiAccent():uiMuted());
  if(i==currentDisplayOption(displayChoiceOption))tft.fillCircle(24,y+h/2,3,uiAccent());
  char buffer[28];const char *label=displayChoiceLabel(displayChoiceOption,i,buffer,sizeof(buffer));
  uiLabel(42,y+h/2+5,displayChoiceOption==2?217:251,label,selected?uiText():uiMuted(),bg);
  // Варианты внешнего вида дополнены миниатюрным обозначением карточек.
  if(displayChoiceOption==2 && i<3){
    int bx=266,by=y+5;
    if(i==0){tft.drawRoundRect(bx,by,14,15,2,uiAccent());tft.drawRoundRect(bx+17,by,14,15,2,uiAccent());}
    else if(i==1){tft.drawRoundRect(bx,by,31,5,1,uiAccent());tft.drawRoundRect(bx,by+8,31,5,1,uiAccent());}
    else tft.drawRoundRect(bx,by,31,15,2,uiAccent());
  }
}
void drawDisplayChoice(){
  MenuRenderScope _menuPaint;
  drawScreenHeader(displayLabels[displayChoiceOption]);
  queuePaint(PAINT_DISPLAY_CHOICE);

}

void drawDisplayTouch(){
  drawScreenHeader("ТЕСТ КАСАНИЙ");
  tft.drawRoundRect(5,40,310,167,5,uiBorder());
  drawScreenFooter("Коснитесь поля");
}
void markDisplayTouch(int x,int y){
  const int mx=constrain(x,14,305),my=constrain(y,49,197);
  tft.fillRect(8,43,304,161,uiBg());
  tft.drawCircle(mx,my,5,uiAccent());
  tft.drawFastHLine(mx-6,my,13,uiAccent());
  tft.drawFastVLine(mx,my-6,13,uiAccent());
  char position[32];
  snprintf(position,sizeof position,"X %d   Y %d",x,y);
  drawScreenFooter(position);
}

// По одной строке TFT за один цикл loop: сохраняем регулярное обслуживание DS18B20, Wi-Fi и WDT.
// Смена экрана отменяет очередь; строки читают актуальное положение выделения.
void flushDeferredPaint(){
  DeferredPagePaint kind=deferredPaint;
  if(kind==PAINT_NONE)return;
  if((kind==PAINT_MENU&&page!=PAGE_MENU) || (kind==PAINT_SUBMENU&&page!=PAGE_SUBMENU) ||
     (kind==PAINT_DISPLAY&&page!=PAGE_DISPLAY) ||
     (kind==PAINT_DISPLAY_GROUP&&page!=PAGE_DISPLAY_GROUP) ||
     (kind==PAINT_DISPLAY_CHOICE&&page!=PAGE_DISPLAY_CHOICE) || (kind==PAINT_BATTERY&&page!=PAGE_BATTERY) ||
     (kind==PAINT_CHANNEL&&page!=PAGE_CHANNEL_DETAIL)){
    deferredPaint=PAINT_NONE;return;
  }
  uint8_t row=deferredRow++;
  uint8_t total=(kind==PAINT_CHANNEL?4:kind==PAINT_MENU?MENU_COUNT:kind==PAINT_SUBMENU?submenuCount():kind==PAINT_DISPLAY?DISPLAY_HUB_ROWS:
                 kind==PAINT_DISPLAY_CHOICE?(uint8_t)(displayOptionChoices(displayChoiceOption)+1):5);
  if(row>=total){deferredPaint=PAINT_NONE;return;}
  if((kind==PAINT_MENU||kind==PAINT_SUBMENU)&&(deferredDrawn117&(1U<<row))){if(deferredRow>=total)deferredPaint=PAINT_NONE;return;}
  deferredDrawn117|=1U<<row;
  switch(kind){
  case PAINT_MENU:{if(row<MENU_COUNT)drawMenuRow(tileOrder[row],false);break;}
  case PAINT_SUBMENU:{if(row<submenuCount())drawSubmenuRow(row,row==submenuPosition);break;}
  case PAINT_DISPLAY:{drawDisplayRow(row,row==displayMenuItem);break;}
  case PAINT_DISPLAY_GROUP:drawDisplayGroupRow(row,row==displayGroupItem);break;
  case PAINT_DISPLAY_CHOICE:drawDisplayChoiceRow(row,row==displayChoiceItem);break;
  case PAINT_BATTERY:drawBatteryRow(row,row==batteryMenuItem);break;
  case PAINT_CHANNEL:drawChannelDetailRow(row,row==channelDetailPosition);break;
  default:break;
  }
  if(deferredRow>=total)deferredPaint=PAINT_NONE;
  // loop() already yields; avoid an additional delay per menu row.
}
int wrapIndex(int value,int limit){if(limit<=0)return 0;int r=value%limit;return r<0?r+limit:r;}
void menuGoMain(){page=PAGE_MAIN;screenBlanked=false;drawMainStatic();updateMainDisplay();drawMainTimer();}
#include "TouchCalibration.h"

static int touchDelta;
void updateButton(){
  static bool down=false, consumed=false;
  static int x,y,origin;
  static uint32_t started, repeatAt,lastContact;
  static int firstTile;
  buttonClick=buttonHold=false;
  touchDelta=0;
  if(cydCal.active){cydCal.tick();return;}
  bool editing=(page==PAGE_BATTERY && batteryEditing)||(page==PAGE_MODE && modeEditing)||
    ((page==PAGE_OFFSET||page==PAGE_ALARM)&&valueEditing);
  if(panel.touched()){
    lastContact=millis();
    TS_Point p=panel.getPoint();
    int px,py; cydCal.project(p.x,p.y,px,py);
    px=constrain(px,0,319); py=constrain(py,0,239);
    if(!down){
      down=true; consumed=onlineOtaBusy; x=px;y=py;origin=page;
      firstTile=tileAt(x,y);
      started=millis(); repeatAt=started+500;
      if(page==PAGE_MENU&&!screenBlanked&&!consumed){
        int id=tileAt(x,y);if(id>=0){drawMenuRow(id,true);deferredDrawn117|=1U<<((y-40)/49*2+(x>=161));}
      }
    }
    if(origin==PAGE_MAIN && !screenBlanked && !consumed && millis()-started>=2500){
      consumed=true;down=false;cydCal.start();return;
    }
    if(origin!=page)consumed=true;
    if(origin==PAGE_MENU&&tileAt(px,py)!=firstTile)consumed=true;
    if(origin==PAGE_MAIN)return;
    if(abs(px-x)>24||abs(py-y)>19)consumed=true;
    if(millis()-started<85 && origin!=PAGE_MENU){x=(x+px)/2;y=(y+py)/2;}
    if(!consumed && editing && y>=210 && (x<106||x>=213) && (int32_t)(millis()-repeatAt)>=0){
      touchDelta=x<106?-1:1;repeatAt=millis()+145;
    }else if(!consumed && !editing && origin!=PAGE_DISPLAY_TOUCH && millis()-started>=850){
      buttonHold=true;consumed=true;
    }
    return;
  }
  if(!down||millis()-lastContact<32)return;
  down=false;
  if(origin==PAGE_MENU&&page==PAGE_MENU&&(consumed||tileAt(x,y)<0))drawMenu();
  if(consumed||origin!=page||onlineOtaBusy)return;
  if(screenBlanked||page==PAGE_MAIN||page==PAGE_SYSTEM_INFO){buttonClick=true;return;}
  if(page==PAGE_SIGNALS){cydSignals.tap(x,y);return;}

  if(page==PAGE_DISPLAY_TOUCH){
    if(y<37 && x>=236)buttonHold=true;
    else if(x>=5 && x<315 && y>=40 && y<207){
      lastUiActivity=millis();
      if(screenAutoDim){screenAutoDim=false;drawDisplayTouch();}
      markDisplayTouch(x,y);
    }
    return;
  }
  if(y<37){
    const bool displayPage=page==PAGE_DISPLAY||page==PAGE_DISPLAY_GROUP||page==PAGE_DISPLAY_CHOICE;
    if(!displayPage || x>=236)buttonHold=true;
    return;
  }
  if(editing){
    if(y<210)return;
    if(x>=106&&x<213)buttonClick=true;
    else if(millis()-started<500)touchDelta=x<106?-1:1;
    return;
  }
  auto rows=[&](int top,int step,int count,int current){
    if(x<8||x>311||y<top||y>=top+step*count||y>=239)return;
    touchDelta=(y-top)/step-current;buttonClick=true;
  };
  auto displayRows=[&](int top,int step,int height,int count,int current){
    if(x>=10 && x<310 && y>=top && (y-top)%step<height)rows(top,step,count,current);
  };
  switch(page){
    case PAGE_MENU:{int id=tileAt(x,y);if(id>=0){touchDelta=id-menuPosition;buttonClick=true;}break;}
    case PAGE_SUBMENU: rows(40,198/submenuCount(),submenuCount(),submenuPosition);break;
    case PAGE_CHANNEL_DETAIL: rows(47,38,4,channelDetailPosition);break;
    case PAGE_BATTERY: rows(62,30,5,batteryMenuItem);break;
    case PAGE_DISPLAY: displayRows(DISPLAY_HUB_TOP,DISPLAY_HUB_STEP,DISPLAY_HUB_HEIGHT,DISPLAY_HUB_ROWS,displayMenuItem);break;
    case PAGE_DISPLAY_GROUP: displayRows(DISPLAY_GROUP_TOP,DISPLAY_GROUP_STEP,DISPLAY_GROUP_HEIGHT,DISPLAY_GROUP_ROWS,displayGroupItem);break;
    case PAGE_DISPLAY_CHOICE:{
      int n=displayOptionChoices(displayChoiceOption);
      const int step=displayChoiceStep(n+1);
      displayRows(DISPLAY_CHOICE_TOP,step,step-3,n+1,displayChoiceItem);break;}
    case PAGE_REBOOT:case PAGE_TIMER_RESET:if(x>=18&&x<302&&y>=95&&(y-95)%42<36)rows(95,42,2,timerResetChoice);break;
    case PAGE_MODE:case PAGE_OFFSET:case PAGE_ALARM:
      if(y>=177&&y<206&&x>=9&&x<318&&(x-9)%103<96){
        touchDelta=(x-9)/103-(page==PAGE_MODE?modeFocus:valueFocus);buttonClick=true;
      }break;
    default:break;
  }
}
void handleMenu(){
  if(page==PAGE_SIGNALS){if(buttonHold)cydSignals.tap(0,0);return;}
  int delta=touchDelta;unsigned long now=millis();
  if(onlineOtaWriting){if(delta||buttonClick||buttonHold){lastUiActivity=now;if(page!=PAGE_MAIN||screenBlanked)menuGoMain();}return;}
  if(delta||buttonClick||buttonHold){lastUiActivity=now;
    if(screenBlanked){screenBlanked=false;menuGoMain();return;}
    if(screenAutoDim){screenAutoDim=false;
      if(page==PAGE_MAIN)drawMainStatic();else if(page==PAGE_MENU)drawMenu();
      else if(page==PAGE_SUBMENU)drawSubmenu();else if(page==PAGE_SIGNALS)cydSignals.draw();else if(page==PAGE_DISPLAY)drawDisplayPage();
      else if(page==PAGE_CHANNEL_DETAIL)drawChannelDetail();else if(page==PAGE_BATTERY)drawBatteryPage();
      else if(page==PAGE_DISPLAY_GROUP)drawDisplayGroup();else if(page==PAGE_DISPLAY_CHOICE)drawDisplayChoice();
      else if(page==PAGE_DISPLAY_TOUCH)drawDisplayTouch();
      else if(page==PAGE_MODE)drawMode();
      else if(page==PAGE_OFFSET)drawOffset();else if(page==PAGE_ALARM)drawAlarm();
      else if(page==PAGE_SYSTEM_INFO)drawSystemInfo();
      else if(page==PAGE_TIMER_RESET||page==PAGE_REBOOT)drawTimerResetConfirm();}
  }
  if(page==PAGE_MAIN){
    if(delta||buttonClick||buttonHold){page=PAGE_MENU;menuPosition=0;menuTop=0;drawMenu();}
    return;
  }
  if(page==PAGE_MENU){
    if(buttonHold){menuGoMain();return;}
    if(delta)menuPosition=wrapIndex(menuPosition+delta,MENU_COUNT);
    if(buttonClick){
      if(menuPosition==0)menuGoMain();
      else if(menuPosition==1||menuPosition==2||menuPosition==3||menuPosition==6){page=PAGE_SUBMENU;submenuPosition=0;submenuTop=0;drawSubmenu();}
      else if(menuPosition==7){page=PAGE_SIGNALS;cydSignals.draw();}
      else if(menuPosition==4){page=PAGE_DISPLAY;beginDisplayEdit();}
      else {page=PAGE_BATTERY;beginBatteryEdit();}
    }return;
  }
  if(page==PAGE_SUBMENU){
    if(buttonHold){page=PAGE_MENU;drawMenu();return;}
    uint8_t count=submenuCount();
    if(delta){int old=submenuPosition;submenuPosition=wrapIndex(submenuPosition+delta,count);moveSubmenuSelection(old);}
    if(buttonClick){
      if(submenuPosition==count-1){page=PAGE_MENU;drawMenu();return;}
      if(menuPosition==1){
        if(submenuPosition==3){
          if(!menuScanPending){sensorScanRequested=true;menuScanPending=true;addWebEvent("Запрошен поиск датчиков",0);drawSubmenuRow(3,true);}
          return;
        }
        alarmChannel=submenuPosition;channelDetailPosition=0;
        page=PAGE_CHANNEL_DETAIL;drawChannelDetail();
      }else if(menuPosition==2){
        if(submenuPosition==0){page=PAGE_MODE;beginModeEdit();}
        else { // Сброс таймера — с отдельным подтверждением.
          page=PAGE_TIMER_RESET;timerResetChoice=1;drawTimerResetConfirm();
        }
      }else if(menuPosition==6){
        if(submenuPosition==2){page=PAGE_REBOOT;timerResetChoice=1;drawTimerResetConfirm();}
        else{page=PAGE_SYSTEM_INFO;drawSystemInfo();}
      }else if(menuPosition==3){
        if(submenuPosition==1){
          if(wifiAPEnabled){if(homeWifiConnectedNow()&&!wifiTrial){apManual=false;apManualOff=true;stopAccessPoint();}else {addWebEvent("AP нельзя выключить без STA",1);uiLabel(12,25,224,"Сначала подключите Wi-Fi",uiText(),uiHeader());}}
          else {wifiAPEnabled=bringUpAP();
            if(wifiAPEnabled){apManual=false;apManualOff=false;apEmptyAt=0;addWebEvent("Точка доступа включена",0);}}
          drawSubmenuRow(1,true);
        }else{page=PAGE_SYSTEM_INFO;drawSystemInfo();}
      }
    }return;
  }
  if(page==PAGE_SYSTEM_INFO){
    if(buttonHold||buttonClick){page=PAGE_SUBMENU;drawSubmenu();}
    return;
  }
  if(page==PAGE_CHANNEL_DETAIL){
    if(buttonHold){page=PAGE_SUBMENU;drawSubmenu();return;}
    if(delta){int old=channelDetailPosition;channelDetailPosition=wrapIndex((int)channelDetailPosition+delta,4);
      drawChannelDetailRow(old,false);drawChannelDetailRow(channelDetailPosition,true);}
    if(buttonClick){
      if(channelDetailPosition==3){page=PAGE_SUBMENU;drawSubmenu();}
      else {page=channelDetailPosition==2?PAGE_OFFSET:PAGE_ALARM;
        editingWarning=channelDetailPosition==0;beginValueEdit();}
    }return;
  }
  if(page==PAGE_OFFSET||page==PAGE_ALARM){
    if(buttonHold){page=PAGE_CHANNEL_DETAIL;drawChannelDetail();return;}
    if(delta){
      if(valueEditing)updateValueDraft(delta);
      else {int old=valueFocus;valueFocus=wrapIndex(valueFocus+delta,3);
        drawValueAction(old,false);drawValueAction(valueFocus,true);}
    }
    if(buttonClick){
      if(valueEditing){valueEditing=false;drawValueAction(0,true);
        drawScreenFooter("Коснитесь строки");}
      else if(valueFocus==0){valueEditing=true;drawValueAction(0,true);
        drawScreenFooter("TOUCH_EDIT");}
      else if(valueFocus==1)saveValueEdit();
      else{page=PAGE_CHANNEL_DETAIL;drawChannelDetail();}
    }return;
  }
  if(page==PAGE_MODE){
    if(buttonHold){finishModeEdit(false);return;}
    if(delta){if(modeEditing){modeDraft=wrapIndex((int)modeDraft+delta,4);drawModeValue();}
      else {int old=modeFocus;modeFocus=wrapIndex(modeFocus+delta,3);
        drawModeAction(old,false);drawModeAction(modeFocus,true);}}
    if(buttonClick){
      if(modeEditing){modeEditing=false;drawModeAction(0,true);drawScreenFooter("Коснитесь строки");}
      else if(modeFocus==0){modeEditing=true;drawModeAction(0,true);drawScreenFooter("TOUCH_EDIT");}
      else finishModeEdit(modeFocus==1);
    }return;
  }
  if(page==PAGE_BATTERY){
    if(buttonHold){finishBatteryEdit(false);return;}
    if(delta){
      if(batteryEditing){changeBatteryValue(delta);drawBatteryRow(batteryMenuItem,true);}
      else {int old=batteryMenuItem;batteryMenuItem=wrapIndex((int)batteryMenuItem+delta,5);
        drawBatteryRow(old,false);drawBatteryRow(batteryMenuItem,true);}
    }
    if(buttonClick){
      if(batteryEditing){batteryEditing=false;drawBatteryRow(batteryMenuItem,true);
        drawScreenFooter("Коснитесь строки");}
      else if(batteryMenuItem<3){batteryEditing=true;drawBatteryRow(batteryMenuItem,true);
        drawScreenFooter("TOUCH_EDIT");}
      else finishBatteryEdit(batteryMenuItem==3);
    }return;
  }
  if(page==PAGE_DISPLAY){
    if(buttonHold){finishDisplayEdit();return;}
    if(delta){uint8_t old=displayMenuItem;displayMenuItem=wrapIndex((int)displayMenuItem+delta,DISPLAY_HUB_ROWS);
      moveDisplaySelection(old);}
    if(buttonClick){
      if(displayMenuItem<DISPLAY_GROUP_COUNT){displayGroup=displayMenuItem;displayGroupItem=0;
        page=PAGE_DISPLAY_GROUP;drawDisplayGroup();}
      else if(displayMenuItem==DISPLAY_CALIBRATE_ROW)cydCal.start(true);
      else {page=PAGE_DISPLAY_TOUCH;drawDisplayTouch();}
    }return;
  }
  if(page==PAGE_DISPLAY_TOUCH){
    if(buttonHold){page=PAGE_DISPLAY;drawDisplayPage();}
    return;
  }
  if(page==PAGE_DISPLAY_GROUP){
    if(buttonHold){page=PAGE_DISPLAY;drawDisplayPage();return;}
    if(delta){uint8_t old=displayGroupItem;displayGroupItem=wrapIndex((int)displayGroupItem+delta,DISPLAY_GROUP_ROWS);
      drawDisplayGroupRow(old,false);drawDisplayGroupRow(displayGroupItem,true);}
    if(buttonClick){
      if(displayGroupItem==4){page=PAGE_DISPLAY;drawDisplayPage();}
      else {displayChoiceOption=displayGroupOptions[displayGroup][displayGroupItem];
        displayChoiceItem=currentDisplayOption(displayChoiceOption);
        page=PAGE_DISPLAY_CHOICE;drawDisplayChoice();}
    }return;
  }
  if(page==PAGE_DISPLAY_CHOICE){
    if(buttonHold){page=PAGE_DISPLAY_GROUP;drawDisplayGroup();return;}
    uint8_t count=(uint8_t)(displayOptionChoices(displayChoiceOption)+1);
    if(delta){uint8_t old=displayChoiceItem;displayChoiceItem=wrapIndex((int)displayChoiceItem+delta,count);
      drawDisplayChoiceRow(old,false);drawDisplayChoiceRow(displayChoiceItem,true);}
    if(buttonClick){
      if(displayChoiceItem<count-1){
        if(!saveOneDisplayOption(displayChoiceOption,displayChoiceItem)){drawDisplayChoice();uiLabel(12,25,224,"Ошибка записи",uiText(),uiHeader());return;}
        cydSignals.saved();
        // При смене вида карточек сразу показываем результат на главной странице.
        if(displayChoiceOption==2){menuGoMain();return;}
      }
      page=PAGE_DISPLAY_GROUP;drawDisplayGroup();
    }return;
  }
  if(page==PAGE_TIMER_RESET||page==PAGE_REBOOT){
    if(buttonHold){page=PAGE_SUBMENU;drawSubmenu();return;}
    if(delta){timerResetChoice=(uint8_t)wrapIndex((int)timerResetChoice+delta,2);
      drawTimerResetRow(0);drawTimerResetRow(1);}
    if(buttonClick){
      if(timerResetChoice==0&&page==PAGE_REBOOT){
        timerResetChoice=1;
        drawTimerResetRow(0);drawTimerResetRow(1);
        if(scheduleTftRestart()){cydSignals.saved();drawScreenFooter("Перезагрузка...");}
        return;
      }
      if(timerResetChoice==0){processElapsed=0;if(processTimerRunning)processStarted=millis();
        cydSignals.saved();addWebEvent("Таймер сброшен с дисплея",0);}
      page=PAGE_SUBMENU;drawSubmenu();
    }return;
  }

}


// ============================================================
// WI-FI: локальная точка доступа и веб-экран мониторинга
// Адрес страницы: http://192.168.4.1
// ============================================================

String jsonEscape(const char *src) {
  String out;
  while (*src) {
    uint8_t c = (uint8_t)*src++;
    if (c == '"' || c == '\\') {
      out += '\\';
      out += (char)c;
    } else if (c < 0x20) {
      out += ' ';
    } else {
      out += (char)c;
    }
  }
  return out;
}

String channelState(float value, bool found, bool readOk, float warning, float alarm,
                    bool configured = true, bool reportLostConnection = false) {
  if (!configured) return "НЕ УСТАНОВЛЕН";
  if (!found) return reportLostConnection ? "НЕТ СВЯЗИ" : "НЕТ ДАТЧИКА";
  if (!readOk || !validTemperature(value)) return "ОШИБКА ЧТЕНИЯ";
  if (value >= alarm) return "АВАРИЯ";
  if (value >= warning) return "ВНИМАНИЕ";
  return "НОРМА";
}


void updateAutoStage() {
  unsigned long now = millis();
  int8_t selected = -1;
  float t = NAN;
  // Сохраняем источник между замерами: нельзя сравнивать скорость разных датчиков.
  if (sensor2Found && channelReadOk(1) && validTemperature(temp2)) { selected = 1; t = temp2; }
  else if (sensor1Found && channelReadOk(0) && validTemperature(temp1)) { selected = 0; t = temp1; }
  else if (sensor3Found && channelReadOk(2) && validTemperature(temp3)) { selected = 2; t = temp3; }

  if (selected < 0) {
    previousStageTemp = NAN; previousStageSample = 0; previousStageSensor = -1; stageRateCMin = 0.0f;
  } else if (selected != previousStageSensor || previousStageSample == 0 || !isfinite(previousStageTemp)) {
    previousStageSensor = selected; previousStageTemp = t; previousStageSample = now; stageRateCMin = 0.0f;
  } else if (now - previousStageSample >= 5000UL) {
    float dt = (now - previousStageSample) / 60000.0f;
    if (dt > 0.0f) stageRateCMin = (t - previousStageTemp) / dt;
    previousStageTemp = t; previousStageSample = now;
  }

  AutoStage next = STAGE_STANDBY;
  if (cfg.processMode == 0) next = STAGE_STANDBY;
  else if (selected < 0) next = STAGE_SENSOR_WAIT;
  else if (cfg.processMode == 1) {
    // Гистерезис убирает дрожание этапа на границе скорости.
    const float enterHeatingRate = 0.16f;
    const float keepHeatingRate = 0.07f;
    const bool wasHeating = (autoStage == STAGE_HEATING);
    next = (wasHeating ? stageRateCMin > keepHeatingRate : stageRateCMin > enterHeatingRate)
             ? STAGE_HEATING : STAGE_STABILIZING;
  }
  else if (cfg.processMode == 2) next = STAGE_COLLECTION;
  else if (cfg.processMode == 3) next = STAGE_COOLING;
  if (next != autoStage) {
    autoStage = next;
    stageChanges++;
    const char *names[] = {"Ожидание", "Нагрев", "Стабилизация", "Отбор (ручной режим)", "Охлаждение", "Нет датчиков"};
    char msg[120]; snprintf(msg, sizeof(msg), "Автоэтап: %s", names[(uint8_t)autoStage]);
    addWebEvent(msg, 0);
    lastAutoStage = autoStage;
  }
}

String buildRunCompareJson() {
  String j; j.reserve(700); j += F("{\"runs\":[");
  uint8_t emitted=0;
  for(uint8_t n=0;n<runArchiveCount && emitted<2;n++) {
    uint8_t idx=(runArchiveHead+RUN_ARCHIVE_CAPACITY-1-n)%RUN_ARCHIVE_CAPACITY;
    RunRecord &r=runArchive[idx];
    if(emitted++) j+=',';
    j+=F("{\"startUptime\":");j+=String(r.startedAt);
    j+=F(",\"duration\":");j+=String(r.duration);
    j+=F(",\"peak1\":");if(isfinite(r.peak1))j+=String(r.peak1,1);else j+=F("null");
    j+=F(",\"peak2\":");if(isfinite(r.peak2))j+=String(r.peak2,1);else j+=F("null");
    j+=F(",\"peak3\":");if(isfinite(r.peak3))j+=String(r.peak3,1);else j+=F("null");
    j+=F(",\"active\":false}");
  }
  if(runArchiveActive) {
    if(emitted)j+=',';
    j+=F("{\"startUptime\":");j+=String(runArchiveStarted);
    j+=F(",\"duration\":");j+=String(millis()/1000UL-runArchiveStarted);
    j+=F(",\"peak1\":");if(isfinite(runArchivePeak1))j+=String(runArchivePeak1,1);else j+=F("null");
    j+=F(",\"peak2\":");if(isfinite(runArchivePeak2))j+=String(runArchivePeak2,1);else j+=F("null");
    j+=F(",\"peak3\":");if(isfinite(runArchivePeak3))j+=String(runArchivePeak3,1);else j+=F("null");
    j+=F(",\"active\":true}");
  }
  j+=F("]}");return j;
}


void updateWifiHealth() {
  const unsigned long now = millis();
  const bool rawConnected = homeWifiConnectedNow();

  // Первое наблюдение — базовое состояние, а не событие переподключения.
  if (!wifiStateInitialized) {
    wifiStateInitialized = true;
    wifiWasConnected = rawConnected;
    wifiCandidateConnected = rawConnected;
    wifiCandidateSince = now;
    return;
  }

  // Любое изменение должно продержаться 3 секунды, прежде чем попадёт
  // в журнал. Короткие колебания WL_CONNECTED/WL_DISCONNECTED игнорируются.
  if (rawConnected != wifiCandidateConnected) {
    wifiCandidateConnected = rawConnected;
    wifiCandidateSince = now;
    return;
  }

  if (wifiCandidateConnected != wifiWasConnected &&
      (uint32_t)(now - wifiCandidateSince) >= WIFI_STATE_DEBOUNCE_MS) {
    wifiWasConnected = wifiCandidateConnected;
    if (wifiWasConnected) {
      wifiReconnectCount++;
      wifiLastConnectedAt = now / 1000UL;
      wifiRetryExponent = 0;
      wifiNextRetryAt = 0;
      addWebEvent("Домашний Wi-Fi подключён", 0);
    } else {
      wifiDisconnectCount++;
      wifiLastDisconnectedAt = now / 1000UL;
      addWebEvent("Потеряно соединение с домашним Wi-Fi", 1);
    }
  }
}
void updateLoopHealth() {
  unsigned long now=millis();
  if(loopLastStart) {
    uint32_t gap=(uint32_t)(now-loopLastStart);
    if(gap>loopMaxGapMs)loopMaxGapMs=gap;
    if(gap>100)++loopOver100;if(gap>500)++loopOver500;if(gap>1000)++loopOver1000;
    if (gap > 1500UL) {
      ++loopSlowCount;
      loopLastSlowGapMs = gap;
      loopLastSlowAtUs=esp_timer_get_time();
      // Берём самый длительный участок именно предыдущего прохода,
      // а не исторический максимум, который мог быть получен намного раньше.
      uint32_t top = 0;
      const char *reason = "SDK/yield";
      const uint32_t unaccounted = gap > loopPrevDurationMs ? gap-loopPrevDurationMs : 0;
      top = unaccounted;
      if (loopPrevHttpMs > top) { top=loopPrevHttpMs; reason="HTTP"; }
      if (loopPrevWifiMs > top) { top=loopPrevWifiMs; reason="WiFi"; }
      if (loopPrevSensorMs > top) { top=loopPrevSensorMs; reason="Sensors"; }
      if (loopPrevTelemetryMs > top) { top=loopPrevTelemetryMs; reason="Telemetry"; }
      if (loopPrevFlashMs > top) { top=loopPrevFlashMs; reason="Flash"; }
      if (loopPrevMenuMs > top) { top=loopPrevMenuMs; reason="Menu"; }
      if (loopPrevDisplayMs > top) { top=loopPrevDisplayMs; reason="Display"; }
      if (loopPrevTelegramMs > top) { top=loopPrevTelegramMs; reason="TELEGRAM"; }
      loopLastSlowSource = reason;
      snprintf(loopLastSlowHttpUri,sizeof(loopLastSlowHttpUri),"%s",strcmp(reason,"HTTP")==0 ? loopPrevHttpUri : "—");
      // Не допускаем лавины сообщений при чередовании длинных и быстрых циклов.
      // При этом каждая пауза продолжает учитываться в loopSlowCount.
      if (!loopStallEventWritten || (uint32_t)(now-lastLoopStallEvent) >= 60000UL) {
        char note[120];
        if(strcmp(reason,"HTTP")==0) snprintf(note,sizeof(note),"Пауза %lu мс · HTTP %s",(unsigned long)gap,loopPrevHttpUri);
        else snprintf(note,sizeof(note),"Пауза %lu мс · %s",(unsigned long)gap,reason);
        addWebEvent(note,1);
        loopStallEventWritten = true;
        lastLoopStallEvent = now;
      }
    }
  }
  loopLastStart=now; loopCurrentStart=now; loopCount++;
}

// Мониторинг 1S Li-ion через делитель на GPIO0, калиброванные милливольты ADC1.
static const float BATTERY_DIVIDER_TOP_OHM = 100000.0f;
static const float BATTERY_DIVIDER_BOTTOM_OHM = 27000.0f;
static const float BATTERY_ADC_SCALE = 0.001f *
  ((BATTERY_DIVIDER_TOP_OHM + BATTERY_DIVIDER_BOTTOM_OHM) / BATTERY_DIVIDER_BOTTOM_OHM);
static const uint32_t BATTERY_SAMPLE_INTERVAL_MS = 10000UL;
static const uint16_t BATTERY_HISTORY_SIZE = 31; // только 5-минутный тренд, без прогноза
static uint16_t batteryHistory[BATTERY_HISTORY_SIZE]; // милливольты вместо float, -362 байта RAM
static uint16_t batteryHistoryHead = 0, batteryHistoryCount = 0;
static float batteryFilteredRaw = -1.0f;
static bool batteryFilterReady = false;
static uint8_t batteryA0FaultCount = 0;
static bool batteryA0Fault = false;
static uint16_t batteryRaw = 0;
static float batteryVoltage = NAN;
static uint8_t batteryPercent = 0;
static int8_t batteryPctDirection=0;
static uint8_t batteryPctVotes=0;
static bool batterySensorOk = false;
static uint32_t batteryLastSampleMs = 0;
static uint8_t batteryChargeCandidate = 0;
static uint32_t batteryLastChargeCheckMs = 0;
static uint32_t batterySampleSeq=0;
static uint32_t batCalibrationAt271=0;
static uint16_t batMin271=0,batMax271=0;
static void recordBattery271(uint32_t now,uint16_t mv){(void)now;if(mv){if(!batMin271||mv<batMin271)batMin271=mv;if(mv>batMax271)batMax271=mv;}}
static void resetBatteryHistory271(){batMin271=batMax271=0;}
static bool batteryLowLatched=false;
static bool batteryCriticalLatched=false;
static uint8_t batteryCriticalSamples=0,batteryRecoverySamples=0;
static bool batteryCritical(){return batterySensorOk&&batteryCriticalLatched;}
static void resetBatteryCritical(){batteryCriticalLatched=false;batteryCriticalSamples=0;batteryRecoverySamples=0;}
static bool batteryLow(){return batterySensorOk&&batteryLowLatched;}
static float batteryCriticalVoltage(){return fmaxf(3.00f,batteryCfg.lowVoltage-0.10f);}
static void batterySummary(char *out,size_t size){
  if(batterySensorOk)snprintf(out,size,"%.2f В · %u%% · %s",batteryVoltage,batteryPercent,batteryCritical()?"КРИТИЧЕСКИЙ":batteryLow()?"НИЗКИЙ":"НОРМА");
  else snprintf(out,size,"НЕТ ИЗМЕРЕНИЯ");
}
// Build the reply on the main loop, not in the network worker. Only current
// monitored readings are shown; disconnected/stale values are never presented as live.
// Display-only offset: do not change the UTC epoch used by TLS, history and NTP.
static bool tgLocalStamp128(time_t epoch,const char* format,char* out,size_t cap){
 if(epoch<1700000000||!cap)return false;
 const int q=tgZoneQuarter(),minutes=abs(q)*15;
 const time_t local=(time_t)((int64_t)epoch+(int64_t)q*900);
 struct tm tmv;char base[32];
 if(!gmtime_r(&local,&tmv)||!strftime(base,sizeof(base),format,&tmv))return false;
 int n=snprintf(out,cap,"%s UTC%c%02d:%02d",base,q<0?'-':'+',minutes/60,minutes%60);
 return n>0&&(size_t)n<cap;
}
static unsigned wifiPercent122(int rssi){return rssi>=0?0U:rssi>=-50?100U:rssi<=-100?0U:(unsigned)(2*(rssi+100));}
static void tgPanelText114(uint8_t command,char* out,size_t cap){
 if(!cap)return;
 String text; text.reserve(960);
 const bool menu=command==TG_CMD_MENU, status=command==TG_CMD_STATUS;
 if(menu)text="DISTILLER PRO · Главное меню\nКонтроллер на связи.\nВыберите нужную информацию.";
 if(status){text="DISTILLER PRO · Состояние\n\nРежим: ";text+=processModes[cfg.processMode<=3?cfg.processMode:0];if(cfg.processMode!=0){unsigned long sec=(processElapsed+(processTimerRunning?millis()-processStarted:0UL))/1000UL;char t[40];snprintf(t,sizeof(t),"\nВремя процесса: %02lu:%02lu:%02lu",sec/3600,(sec/60)%60,sec%60);text+=t;}}
 bool sensorIssue=false;
 if(status||command==TG_CMD_TEMP){
  text+=status?"\n\nТемпература":"DISTILLER PRO · Температура";unsigned shown=0;
  for(uint8_t c=0;c<3;c++){if(!channelMonitored(c))continue;++shown;text+='\n';text+=channelName(c);text+=": ";uint8_t st=channelUiState(c);
   if(st>=1&&st<=3&&channelReadOk(c)&&!sensorLink112[c].stale){text+=String(channelTemperature(c),1);text+=" °C";if(st==3||st==2){sensorIssue=true;text+=st==3?" · АВАРИЯ":" · ПРЕДУПРЕЖДЕНИЕ";}}
   else {sensorIssue=true;text+=st==5?"Ожидание датчика":st==4?"Ошибка чтения":"Нет связи";}
  }
  if(!shown){sensorIssue=true;text+="\nНет активных датчиков";}
 }
 if(status){text+="\n\nАккумулятор: ";if(batterySensorOk){text+=String(batteryPercent);text+="% · ";text+=String(batteryVoltage,2);text+=" В";if(batteryCritical())text+=" · КРИТИЧЕСКИЙ";else if(batteryLow())text+=" · НИЗКИЙ";}else text+="Нет измерения";}else if(command==TG_CMD_BATTERY){char b[100];batterySummary(b,sizeof(b));text="DISTILLER PRO · Аккумулятор\n";text+=b;}
 if(status||command==TG_CMD_WIFI){text+=status?"\nWi-Fi: ":"DISTILLER PRO · Wi-Fi\n";if(homeWifiConnectedNow()){int rssi=WiFi.RSSI();if(!status){text+=WiFi.SSID();text+="\nIP: ";text+=WiFi.localIP().toString();text+="\nСигнал: ";}text+=String(wifiPercent122(rssi));text+="%";if(!status){text+=" · ";text+=String(rssi);text+=" dBm";}}else text+="Нет подключения";}
 if(status){text+="\nСистема: ";text+=sensorIssue||!batterySensorOk||batteryLow()||batteryCritical()||!homeWifiConnectedNow()?"Требует внимания":"В норме";}
 if(command==TG_CMD_EVENTS){text="DISTILLER PRO · Последние события";if(!eventCount)text+="\nЖурнал пуст";for(uint8_t n=0;n<eventCount&&n<3;n++){const EventItem& e=eventData[(eventHead+EVENT_CAPACITY-1-n)%EVENT_CAPACITY];text+="\n\n";text+=e.level==2?"Авария · ":e.level==1?"Внимание · ":"Событие · ";if(e.epoch>=1700000000UL){time_t ts=(time_t)e.epoch;char stamp[48];if(tgLocalStamp128(ts,"%d.%m %H:%M",stamp,sizeof(stamp))){text+=stamp;text+='\n';}}else {text+=e.boot==eventBoot?"После запуска\n":"До перезапуска\n";}text+=e.text;}}
 if(command==TG_CMD_INFO){text="DISTILLER PRO · Об устройстве\nПрошивка: ";text+=DISTILLER_FIRMWARE_VERSION;text+="\nПлата: ";text+=DISTILLER_DEVICE_MODEL;unsigned long sec=millis()/1000UL;char t[64];snprintf(t,sizeof(t),"\nВремя работы: %lu д %02lu:%02lu:%02lu",sec/86400,(sec/3600)%24,(sec/60)%60,sec%60);text+=t;}
 if(status||command==TG_CMD_TEMP||command==TG_CMD_BATTERY||command==TG_CMD_WIFI||command==TG_CMD_INFO||command==TG_CMD_EVENTS){time_t now=time(nullptr);char stamp[48];if(tgLocalStamp128(now,"%H:%M:%S",stamp,sizeof(stamp))){text+="\n\nОбновлено: ";text+=stamp;}}
 if(!text.length())text="DISTILLER PRO · Меню";
 text.toCharArray(out,cap);
 // No partial UTF-8 code point if the bounded output is truncated.
 if(text.length()>=cap){size_t n=cap-1;while(n&&((unsigned char)text[n]&0xc0)==0x80)--n;out[n]=0;}
}
static void clearBatteryTrend(){
  batteryHistoryHead=0;batteryHistoryCount=0;batteryChargeCandidate=0;batteryChargeState=0;
  batteryLastChargeCheckMs=0;
}
static void resetBatteryMeasurements(){
  batteryLowLatched=false;resetBatteryCritical();batteryFilterReady=false;batteryA0FaultCount=0;batteryA0Fault=false;clearBatteryTrend();batteryLastSampleMs=0;batteryTask();
}
static bool commitBatteryPrefs(const BatteryPrefsStore& next,bool calibrated){
  BatteryPrefsStore old=batteryCfg;BatteryCalDate oldDate={};EEPROM.get(BATTERY_CAL_DATE_ADDR,oldDate);
  if(calibrated||next.calibration!=old.calibration){time_t now=time(nullptr);BatteryCalDate date={BATTERY_CAL_DATE_MAGIC,(calibrated&&now>1700000000&&now<4102444800LL)?(uint32_t)now:0U};EEPROM.put(BATTERY_CAL_DATE_ADDR,date);}
  EEPROM.put(BATTERY_PREFS_ADDR,next);
  if(!persistEeprom()){EEPROM.put(BATTERY_PREFS_ADDR,old);EEPROM.put(BATTERY_CAL_DATE_ADDR,oldDate);persistEeprom();return false;}
  if(next.calibration!=old.calibration){resetBatteryHistory271();batCalibrationAt271=0;}batteryCfg=next;++batteryRevision;bumpSettingsRevision();resetBatteryMeasurements();return true;
}

uint16_t readBatteryAdcAverage() {
  uint32_t sum=0;uint16_t lo=UINT16_MAX,hi=0;
  for(uint8_t i=0;i<8;++i){uint16_t v=analogReadMilliVolts(BATTERY_ADC_PIN);sum+=v;if(v<lo)lo=v;if(v>hi)hi=v;delayMicroseconds(250);}
  // Trim one spike at either end; six samples remain. Sustained rail faults still fail.
  return (uint16_t)((sum-lo-hi+3U)/6U);
}

uint8_t estimateLiIonPercent(float v) {
  static const float volts[] = {3.00f,3.30f,3.50f,3.60f,3.70f,3.75f,3.80f,3.90f,4.00f,4.10f,4.20f};
  static const uint8_t pct[] = {0,5,15,25,40,50,60,75,85,95,100};
  if (v <= volts[0]) return 0;
  if (v >= volts[10]) return 100;
  for (uint8_t i=0; i<10; ++i) if (v <= volts[i+1]) {
    float k=(v-volts[i])/(volts[i+1]-volts[i]);
    return (uint8_t)(pct[i]+k*(pct[i+1]-pct[i])+0.5f);
  }
  return 0;
}

static void updateBatteryPercent104(uint8_t estimated,bool initial,bool critical){
  int deltaPct=(int)estimated-(int)batteryPercent;
  if(initial||critical){batteryPercent=estimated;batteryPctVotes=0;batteryPctDirection=0;}
  else if(abs(deltaPct)>=2||(deltaPct!=0&&(estimated==0||estimated==100))){int8_t dir=deltaPct>0?1:-1;if(dir!=batteryPctDirection){batteryPctDirection=dir;batteryPctVotes=0;}if(++batteryPctVotes>=batteryVotes117(deltaPct,critical)){batteryPercent=estimated;batteryPctVotes=0;}}
  else{batteryPctVotes=0;batteryPctDirection=0;}
}

void batteryTask() {
  const uint32_t now=millis();
  if (batteryLastSampleMs && (uint32_t)(now-batteryLastSampleMs)<BATTERY_SAMPLE_INTERVAL_MS) return;
  batteryLastSampleMs=now;++batterySampleSeq;
  batteryRaw=readBatteryAdcAverage();
  const bool railFault=(batteryRaw<=8U || batteryRaw>=2400U);
  if(railFault){if(batteryA0FaultCount<3U)++batteryA0FaultCount;}else batteryA0FaultCount=0;
  batteryA0Fault=batteryA0FaultCount>=3U;
  if(railFault){batteryFilterReady=false;batterySensorOk=false;batteryLowLatched=false;batteryCriticalSamples=0;batteryRecoverySamples=0;batteryVoltage=NAN;batteryPercent=0;clearBatteryTrend();recordBattery271(now,0);return;}
  if(!batteryFilterReady){batteryFilteredRaw=(float)batteryRaw;batteryFilterReady=true;}
  else batteryFilteredRaw=filterBattery116(batteryFilteredRaw,(float)batteryRaw);
  batteryVoltage=batteryFilteredRaw*BATTERY_ADC_SCALE*batteryCfg.calibration;
  batterySensorOk=isfinite(batteryVoltage)&&batteryVoltage>=2.50f&&batteryVoltage<=4.50f;
  if(!batterySensorOk){batteryLowLatched=false;batteryCriticalSamples=0;batteryRecoverySamples=0;batteryPercent=0;batteryFilterReady=false;clearBatteryTrend();recordBattery271(now,0);return;}
  if(batteryVoltage<=batteryCfg.lowVoltage)batteryLowLatched=true;else if(batteryVoltage>=batteryCfg.lowVoltage+0.08f)batteryLowLatched=false;
  if(!batteryCriticalLatched){batteryRecoverySamples=0;if(fminf(batteryVoltage,batteryRaw*BATTERY_ADC_SCALE*batteryCfg.calibration)<=batteryCriticalVoltage()){if(++batteryCriticalSamples>=2){batteryCriticalLatched=true;batteryCriticalSamples=0;if(batteryRaw<batteryFilteredRaw){batteryFilteredRaw=batteryRaw;batteryVoltage=batteryFilteredRaw*BATTERY_ADC_SCALE*batteryCfg.calibration;}batteryLowLatched=true;}}else batteryCriticalSamples=0;}
  else{batteryCriticalSamples=0;if(batteryVoltage>=batteryCfg.lowVoltage+0.10f){if(++batteryRecoverySamples>=3)resetBatteryCritical();}else batteryRecoverySamples=0;}
  updateBatteryPercent104(estimateLiIonPercent(batteryVoltage),!batteryHistoryCount,batteryCritical());recordBattery271(now,(uint16_t)lroundf(batteryVoltage*1000));
  batteryHistory[batteryHistoryHead]=(uint16_t)(batteryVoltage * 1000.0f + 0.5f);
  batteryHistoryHead=(batteryHistoryHead+1U)%BATTERY_HISTORY_SIZE;
  if(batteryHistoryCount<BATTERY_HISTORY_SIZE)++batteryHistoryCount;

  // Для зарядки сравниваем текущее напряжение с точкой около 5 минут назад.
  if(batteryCfg.chargingDetection && batteryHistoryCount>=31U &&
     (batteryLastChargeCheckMs==0 || (uint32_t)(now-batteryLastChargeCheckMs)>=60000UL)){
    batteryLastChargeCheckMs=now;
    uint16_t idx=(batteryHistoryHead+BATTERY_HISTORY_SIZE-31U)%BATTERY_HISTORY_SIZE;
    float delta=batteryVoltage-(batteryHistory[idx] / 1000.0f);
    if(delta>=0.025f){if(batteryChargeCandidate<3U)++batteryChargeCandidate;}
    else if(delta<=-0.020f){batteryChargeCandidate=0;}
    else if(batteryChargeCandidate>0U)--batteryChargeCandidate;
    if(batteryChargeCandidate>=2U)batteryChargeState=1;
    else if(delta<=-0.020f)batteryChargeState=-1;
    else if(batteryChargeCandidate==0U)batteryChargeState=0;
  } else if(!batteryCfg.chargingDetection){batteryChargeState=0;batteryChargeCandidate=0;}

}

bool updateTftBatteryLevel() {
  static int8_t previousState=-99;
  const bool changed=(batterySensorOk!=tftBatteryValid) ||
    (batterySensorOk && batteryPercent!=tftBatteryPercent) || previousState!=batteryChargeState || tftBatteryLow!=batteryLow() || tftBatteryCritical!=(batteryCritical());
  tftBatteryLow=batteryLow();tftBatteryCritical=batteryCritical();
  tftBatteryValid=batterySensorOk;
  tftBatteryPercent=batterySensorOk?batteryPercent:0;
  previousState=batteryChargeState;
  return changed;
}

static void appendBatteryJson119(String &json,bool history) {
  const char *state=!batterySensorOk?"Ошибка измерения GPIO0":
    batteryCritical()?"Критический заряд":
    batteryLow()?"Низкий заряд":
    batteryChargeState==1?"Рост напряжения":
    batteryChargeState==-1?"Снижение напряжения":"Напряжение стабильно";
  json += F("{\"ok\":true,\"sensorOk\":"); json += batterySensorOk?F("true"):F("false");
  json += F(",\"raw\":"); json += String(batteryRaw);
  json += F(",\"revision\":");json+=String(batteryRevision);
  json += F(",\"sampleSeq\":");json+=String(batterySampleSeq);
  json += F(",\"low\":");json+=batteryLow()?F("true"):F("false");
  json += F(",\"criticalVoltage\":");json+=String(batteryCriticalVoltage(),2);
  json += F(",\"voltage\":"); if(batterySensorOk)json+=String(batteryVoltage,3);else json+=F("null");
  json += F(",\"percent\":"); json += String(batteryPercent);
  json += F(",\"chargeState\":"); json += String((int)batteryChargeState);
  json += F(",\"runtimeMinutes\":null"); // compatibility
  json += F(",\"calibration\":"); json += String(batteryCfg.calibration,3);
  json += F(",\"lowVoltage\":"); json += String(batteryCfg.lowVoltage,2);
  json += F(",\"chargingDetection\":"); json += batteryCfg.chargingDetection?F("true"):F("false");
  json += F(",\"critical\":");json+=batteryCritical()?F("true"):F("false");
  if(history){json+=F(",\"minMv\":");json+=String(batMin271);json+=F(",\"maxMv\":");json+=String(batMax271);json+=F(",\"uptime\":");json+=String(millis()/1000UL);json+=F(",\"calibrationAge\":");if(batCalibrationAt271)json+=String((millis()-batCalibrationAt271)/1000UL);else json+=F("null");BatteryCalDate date={};EEPROM.get(BATTERY_CAL_DATE_ADDR,date);json+=F(",\"calibrationEpoch\":");if(date.magic==BATTERY_CAL_DATE_MAGIC&&date.epoch>1700000000UL&&date.epoch<4102444800UL)json+=String(date.epoch);else json+=F("null");}
  json += F(",\"state\":\""); json += state; json += F("\"}");
}
String buildBatteryJson(bool history) {
  String json; json.reserve(history?640:480);
  appendBatteryJson119(json,history);
  return json;
}

static float smartRate[3]={NAN,NAN,NAN};
static uint8_t smartState[3]={0,0,0};
static bool smartReady=false;
static uint8_t smartFlags107[3]={};
static uint16_t smartBad107[3]={},smartEpisodes107[3]={},smartJumps107[3]={};
static uint8_t smartMode107=0;
static bool archiveFailed256=false;static uint32_t archiveSeq256=0;
String buildStatusJson() {
  // Measure before allocating the response. A status request should not count
  // its own JSON buffer as application memory.
  const uint32_t statusHeapFree=ESP.getFreeHeap();
  const uint32_t statusHeapTotal=ESP.getHeapSize();
  unsigned long seconds = processElapsed / 1000UL;
  if (processTimerRunning) seconds += (millis() - processStarted) / 1000UL;
  char timer[20];
  snprintf(timer, sizeof(timer), "%02lu:%02lu:%02lu",
           seconds / 3600UL, (seconds / 60UL) % 60UL, seconds % 60UL);

  String json;
  json.reserve(2500);
  json += F("{\"displaySensorCount\":"); json += String(displaySensorCount);
  json += F(",\"displayPrimaryChannel\":"); json += String(displayPrimaryChannel);
  json += F(",\"uptime\":"); json += String(millis()/1000UL);
  json += F(",\"configEpoch\":"); json += String(configEpoch);
  json += F(",\"settingsRevision\":");json += String(settingsRevision);
  json += F(",\"smartReady\":"); json += smartReady?F("true"):F("false");
  json += F(",\"smartRate\":["); for(uint8_t i=0;i<3;i++){if(i)json+=',';if(isfinite(smartRate[i]))json+=String(smartRate[i],2);else json+=F("null");} json+=']';
  json += F(",\"smartState\":["); for(uint8_t i=0;i<3;i++){if(i)json+=',';json+=String(smartState[i]);} json+=']';
  json += F(",\"smartFlags\":["); for(uint8_t i=0;i<3;i++){if(i)json+=',';json+=String(smartFlags107[i]);} json+=']';
  json += F(",\"smartBad\":["); for(uint8_t i=0;i<3;i++){if(i)json+=',';json+=String(smartBad107[i]);} json+=']';
  json += F(",\"smartEpisodes\":["); for(uint8_t i=0;i<3;i++){if(i)json+=',';json+=String(smartEpisodes107[i]);} json+=']';
  json += F(",\"smartJumps\":["); for(uint8_t i=0;i<3;i++){if(i)json+=',';json+=String(smartJumps107[i]);} json+=']';
  json += F(",\"smartActive\":");json+=smartMode107?F("true"):F("false");
  const time_t clockNow125=time(nullptr);
  json += F(",\"clockSynced\":"); json+=clockNow125>1700000000?F("true"):F("false");
  json += F(",\"clockEpoch\":"); if(clockNow125>=1700000000)json+=String((unsigned long)clockNow125);else json+=F("null");
  json += F(",\"sampleAt\":"); json += String(millis());
  const int cpuHealth=healthCpuValue();
  json += F(",\"cpuLoad\":");if(cpuHealth>=0)json+=String(cpuHealth);else json+=F("null");
  json += F(",\"panelIp\":\"");json+=homeWifiConnectedNow()?WiFi.localIP().toString():wifiAPEnabled?WiFi.softAPIP().toString():String("");json+='"';
  json += F(",\"heapFree\":"); json += statusHeapFree;
  json += F(",\"heapTotal\":"); json += statusHeapTotal;
  json += F(",\"telegramBusy\":"); json += tgBusy?F("true"):F("false");
  json += F(",\"wifiRssi\":"); if(homeWifiConnectedNow()) json += String(WiFi.RSSI()); else json += F("null");
  json += F(",\"wifiApEnabled\":"); json += wifiAPEnabled?F("true"):F("false");
  json += F(",\"ramLimited117\":");json+=ram117.limited?F("true"):F("false");
  json += F(",\"otaRamActive\":"); json += (onlineOtaBusy||otaStarted||otaSeen||otaRebootAt)?F("true"):F("false");
  json += F(",\"loopGapMax\":"); json += String(loopMaxGapMs);
  json += F(",\"loopSlowRecent\":"); json += loopSlowRecent282()?F("true"):F("false");
  json += F(",\"tftBlanked\":"); json += screenBlanked?F("true"):F("false");
  json += F(",\"tftDimmed\":"); json += screenAutoDim?F("true"):F("false");
  json += F(",\"tftTheme\":"); json += String(screenCfg.theme);
  json += F(",\"sessionMax\":[");
  for(uint8_t m=0;m<3;m++){if(m)json+=',';if(isfinite(sessionMaxTemp[m]))json+=String(sessionMaxTemp[m],1);else json+=F("null");}
  json += F("],\"sensors\":[");
  for (uint8_t i = 0; i < 3; ++i) {
    if (i) json += ',';
    const char *name = channelName(i);
    float value = channelTemperature(i);
    bool found = channelFound(i);
    float warning = *channelWarningPtr(i);
    float alarm = *channelAlarmPtr(i);
    json += F("{\"channel\":");json += String(i+1);
    json += F(",\"rom\":\""); json += addressToString(i==0?cfg.address1:i==1?cfg.address2:sensor3Cfg.address);
    json += F("\",\"name\":\"");
    json += jsonEscape(name);
    json += F("\",\"installed\":");
    json += !addressEmpty(i==0?cfg.address1:i==1?cfg.address2:sensor3Cfg.address) ? F("true") : F("false");
    json += F(",\"monitored\":");json += channelMonitored(i) ? F("true") : F("false");
    json += F(",\"required\":");
    json += channelMonitored(i) ? F("true") : F("false");
    json += F(",\"found\":");
    json += found ? F("true") : F("false");
    json += F(",\"readOk\":"); json += channelReadOk(i) ? F("true") : F("false");
    json += F(",\"temperature\":");
    if (found && channelReadOk(i) && !sensorLink112[i].stale && validTemperature(value)) json += String(value, 1);
    else json += F("null");
    json += F(",\"lastTemperature\":"); if(sensorLink112[i].hasGood&&channelMonitored(i))json+=String(value,1);else json+=F("null");
    json += F(",\"stale\":");json+=(sensorLink112[i].hasGood&&(sensorLink112[i].stale||!channelReadOk(i)))?F("true"):F("false");
    json += F(",\"lastGoodAgeMs\":");if(sensorLink112[i].hasGood)json+=String(millis()-sensorLink112[i].lastGood);else json+=F("null");
    json += F(",\"warning\":");
    json += String(warning, 1);
    json += F(",\"alarm\":");
    json += String(alarm, 1);
    json += F(",\"state\":\"");
    if(!channelMonitored(i)) json += F("РЕЗЕРВ");
    else if(sensorStarting(i)&&!channelReadOk(i)) json += F("ОЖИДАНИЕ");
    else if(addressEmpty(sensorRom(i))) json += F("НЕТ ДАТЧИКА");
    else json += channelState(value, found, channelReadOk(i), warning, alarm,
                         !addressEmpty(i==0?cfg.address1:i==1?cfg.address2:sensor3Cfg.address), true);
    json += F("\"}");
  }
  json += F("],\"mode\":\"");
  json += jsonEscape(processModes[cfg.processMode]);
  json += F("\",\"timer\":\"");
  json += timer;
  const char *stageNames[]={"Ожидание","Нагрев","Стабилизация","Отбор","Охлаждение","Нет датчиков"};
  json += F("\",\"autoStage\":\""); json += stageNames[(uint8_t)autoStage];
  json += F("\",\"stageRate\":"); json += String(stageRateCMin,2);
  // Аккумулятор в том же HTTP-запросе, что и температуры: меньше конкурирующих
  // соединений к однопоточному WebServer.
  json += F(",\"battery\":"); appendBatteryJson119(json,false);
  json += F("}");
  return json;
}


void addWebEvent(const char *text, uint8_t level) {
  if (!text) return;
  static char previousText[sizeof(eventData[0].text)] = {0};
  static uint8_t previousLevel = 255;
  static unsigned long previousAt = 0;
  unsigned long now = millis();
  if (text && level == previousLevel && strcmp(text, previousText) == 0 && now - previousAt < 30000UL) return;
  if (text) { strncpy(previousText, text, sizeof(previousText)-1); previousText[sizeof(previousText)-1]='\0'; }
  previousLevel = level; previousAt = now;
  EventItem &e = eventData[eventHead];
  e.seconds = millis() / 1000UL; time_t nowEpoch=time(nullptr); e.epoch=nowEpoch>1700000000?(uint32_t)nowEpoch:0; e.boot=eventBoot; ++eventRevision;
  strncpy(e.text, text, sizeof(e.text)-1);
  e.text[sizeof(e.text)-1] = '\0';
  // Avoid ending a truncated UTF-8 message in a partial code point.
  size_t len=strlen(e.text);
  if (strlen(text)>len) { while(len && ((uint8_t)text[len]&0xC0)==0x80) --len; e.text[len]='\0'; }
  e.level = level;
  eventHead = (eventHead + 1) % EVENT_CAPACITY;
  if (eventCount < EVENT_CAPACITY) eventCount++;
}

void sampleWebTelemetry() {
  unsigned long now = millis();
  if (channelReadOk(0) && (!isfinite(sessionMaxTemp[0]) || temp1 > sessionMaxTemp[0])) sessionMaxTemp[0] = temp1;
  if (channelReadOk(1) && (!isfinite(sessionMaxTemp[1]) || temp2 > sessionMaxTemp[1])) sessionMaxTemp[1] = temp2;
  if (channelReadOk(2) && (!isfinite(sessionMaxTemp[2]) || temp3 > sessionMaxTemp[2])) sessionMaxTemp[2] = temp3;
  if (!onlineOtaWriting && !otaStarted && now - lastHistorySample >= HISTORY_INTERVAL_MS) {
    lastHistorySample = now;
    HistoryPoint &p = historyData[historyHead];
    p.seconds = historyClockSeconds();
    p.t1 = (channelReadOk(0) && !sensorLink112[0].stale && validTemperature(temp1)) ? (int16_t)lroundf(temp1 * 10.0f) : HISTORY_INVALID;
    p.t2 = (channelReadOk(1) && !sensorLink112[1].stale && validTemperature(temp2)) ? (int16_t)lroundf(temp2 * 10.0f) : HISTORY_INVALID;
    p.t3 = (channelReadOk(2) && !sensorLink112[2].stale && validTemperature(temp3)) ? (int16_t)lroundf(temp3 * 10.0f) : HISTORY_INVALID;
    historyHead = (historyHead + 1) % HISTORY_CAPACITY;
    if (historyCount < HISTORY_CAPACITY) historyCount++;
  }

  int8_t states[3];
  int8_t oldStates[3]={lastEventState1,lastEventState2,lastEventState3};
  for(uint8_t c=0;c<3;c++){
    int8_t st=channelUiState(c);if(st==5)st=-1;
    // Search/read failures belong to the same incident; do not emit a second alarm.
    if((st==0||st==4)&&(oldStates[c]==0||oldStates[c]==4))st=oldStates[c];
    states[c]=st;
    if((oldStates[c]==0||oldStates[c]==4)&&st>=1&&st<=3){char msg[128];snprintf(msg,sizeof(msg),"%s: СВЯЗЬ ВОССТАНОВЛЕНА",channelName(c));addWebEvent(msg,0);}
    if(st>=0&&st!=oldStates[c]){char msg[160];snprintf(msg,sizeof(msg),"%s: %s",channelName(c),st==3?"АВАРИЯ":st==2?"ПРЕДУПРЕЖДЕНИЕ":st==1?"НОРМА":st==4?"ОШИБКА ЧТЕНИЯ":"НЕТ СВЯЗИ");addWebEvent(msg,st==3?2:st==1?0:1);}
  }
  tgObserve(states, oldStates, now);
  static bool criticalLogged=false,criticalSent=false;
  if(batterySensorOk){if(batteryCritical()&&!criticalLogged){addWebEvent("Критический заряд аккумулятора",2);criticalLogged=true;}else if(!batteryCritical()){if(criticalLogged)addWebEvent("Критический заряд снят",0);criticalLogged=false;criticalSent=false;}}
  if(tg.mode){
    if(batteryCritical()&&!criticalSent){char msg[80];snprintf(msg,sizeof(msg),"Критический заряд: %.2f V, %u%%",batteryVoltage,batteryPercent);criticalSent=tgEnqueue(4,255,msg)!=0;}
    static uint32_t lowSince=0;static bool lowSent=false;
    if(batteryLow()){if(!lowSince)lowSince=now;if(!lowSent&&now-lowSince>=30000UL){char msg[80];snprintf(msg,sizeof(msg),"Низкий заряд: %.2f V, %u%%",batteryVoltage,batteryPercent);tgEnqueue(4,255,msg);lowSent=true;}}
    else {lowSince=0;if(batterySensorOk&&batteryVoltage>batteryCfg.lowVoltage+0.10f)lowSent=false;}
    if(lastEventMode!=255&&lastEventMode!=0&&cfg.processMode==0)tgEnqueue(6,255,"Процесс завершён: режим ожидания");
  }
  int8_t st1=states[0],st2=states[1],st3=states[2];
  if (lastEventMode != 255 && lastEventMode != cfg.processMode) {
    char msg[160]; snprintf(msg, sizeof(msg), "Режим: %s", processModes[cfg.processMode]);
    addWebEvent(msg, 0);
  }

  // Архивируем смену этапов. Все времена — секунды с момента запуска ESP32-C3.
  if (lastEventMode == 255) {
    if (cfg.processMode != 0) {
      processArchiveActive = true;
      processArchiveStarted = now / 1000UL;
      processArchivePeak1 = processArchivePeak2 = processArchivePeak3 = NAN;
    }
  } else if (lastEventMode != cfg.processMode) {
    if (processArchiveActive) {
      ProcessRecord &r = processArchive[processArchiveHead];
      r.startedAt = processArchiveStarted;
      r.duration = (now / 1000UL) - processArchiveStarted;
      r.mode = lastEventMode;
      r.peak1 = processArchivePeak1; r.peak2 = processArchivePeak2; r.peak3 = processArchivePeak3;
      processArchiveHead = (processArchiveHead + 1) % PROCESS_ARCHIVE_CAPACITY;
      if (processArchiveCount < PROCESS_ARCHIVE_CAPACITY) processArchiveCount++;
      processArchiveActive = false;
    }
    if (cfg.processMode != 0) {
      processArchiveActive = true;
      processArchiveStarted = now / 1000UL;
      processArchivePeak1 = processArchivePeak2 = processArchivePeak3 = NAN;
    }
  }
  if (processArchiveActive) {
    if (sensor1Found && channelReadOk(0) && validTemperature(temp1) && (!isfinite(processArchivePeak1) || temp1 > processArchivePeak1)) processArchivePeak1 = temp1;
    if (sensor2Found && channelReadOk(1) && validTemperature(temp2) && (!isfinite(processArchivePeak2) || temp2 > processArchivePeak2)) processArchivePeak2 = temp2;
    if (sensor3Found && channelReadOk(2) && validTemperature(temp3) && (!isfinite(processArchivePeak3) || temp3 > processArchivePeak3)) processArchivePeak3 = temp3;
  }
  // Полный запуск объединяет нагрев/отбор/охлаждение до возврата в ожидание.
  if(!runArchiveActive && cfg.processMode!=0) {
    runArchiveActive=true; runArchiveStarted=now/1000UL;
    runArchivePeak1=runArchivePeak2=runArchivePeak3=NAN;
  }
  if(runArchiveActive) {
    if(sensor1Found && channelReadOk(0) && validTemperature(temp1) && (!isfinite(runArchivePeak1)||temp1>runArchivePeak1))runArchivePeak1=temp1;
    if(sensor2Found && channelReadOk(1) && validTemperature(temp2) && (!isfinite(runArchivePeak2)||temp2>runArchivePeak2))runArchivePeak2=temp2;
    if(sensor3Found && channelReadOk(2) && validTemperature(temp3) && (!isfinite(runArchivePeak3)||temp3>runArchivePeak3))runArchivePeak3=temp3;
    if(cfg.processMode==0) {
      RunRecord &rr=runArchive[runArchiveHead];
      rr.startedAt=runArchiveStarted; rr.duration=(now/1000UL)-runArchiveStarted;
      rr.peak1=runArchivePeak1; rr.peak2=runArchivePeak2; rr.peak3=runArchivePeak3;
      runArchiveHead=(runArchiveHead+1)%RUN_ARCHIVE_CAPACITY;
      if(runArchiveCount<RUN_ARCHIVE_CAPACITY)runArchiveCount++;
      runArchiveActive=false;
    }
  }

  lastEventState1=st1; lastEventState2=st2; lastEventState3=st3; lastEventMode=cfg.processMode;
  updateAutoStage();
  updateWifiHealth();
}

void handleHistoryRequest() {
  uint16_t minutes = webServer.hasArg("minutes") ? (uint16_t)webServer.arg("minutes").toInt() : 60;
  // Short requests remain supported for dashboard mini-graphs; maximum is 60 min.
  if(minutes<1 || minutes>60) minutes=60;
  uint32_t historySampleMs=millis();
  uint32_t nowSeconds = historyClockSecondsAt(historySampleMs);
  uint32_t cutoff = nowSeconds > (uint32_t)minutes * 60UL ? nowSeconds - (uint32_t)minutes * 60UL : 0;
  const uint16_t cap=HISTORY_CAPACITY,count=historyCount;
  uint16_t start=(historyHead+cap-count)%cap;

  // Stream JSON in small chunks; avoid a large temporary String allocation.
  webServer.setContentLength(CONTENT_LENGTH_UNKNOWN);
  webServer.send(200, "application/json; charset=utf-8", "");
  char chunk[1024];
  // Offset aligns this boot's event seconds with restored history clock.
  const time_t epoch=time(nullptr);
  size_t used = (size_t)snprintf(chunk,sizeof(chunk),
    "{\"eventOffset\":%lu,\"historyNow\":%lu,\"bootStart\":%lu,\"epochNow\":%lu,\"points\":[",
    (unsigned long)(nowSeconds-historySampleMs/1000UL),(unsigned long)nowSeconds,
    (unsigned long)historyClockOffset,(unsigned long)(epoch>1700000000&&epoch<4102444800LL?epoch:0));
  bool first = true;

  for (uint16_t n = 0; n < count; ++n) {
    HistoryPoint &point = historyData[(start + n) % cap];
    if (point.seconds < cutoff) continue;
    char t1[16], t2[16], t3[16], item[160];
    if (point.t1 != HISTORY_INVALID) dtostrf(point.t1 / 10.0f, 1, 1, t1); else strcpy(t1, "null");
    if (point.t2 != HISTORY_INVALID) dtostrf(point.t2 / 10.0f, 1, 1, t2); else strcpy(t2, "null");
    if (point.t3 != HISTORY_INVALID) dtostrf(point.t3 / 10.0f, 1, 1, t3); else strcpy(t3, "null");
    int itemLen = snprintf(item, sizeof(item), "%s{\"s\":%lu,\"t1\":%s,\"t2\":%s,\"t3\":%s}",
                           first ? "" : ",", (unsigned long)point.seconds, t1, t2, t3);
    if (itemLen <= 0 || (size_t)itemLen >= sizeof(item)) continue;
    if (used + (size_t)itemLen >= sizeof(chunk)) {
      webServer.sendContent(chunk, used);
      used = 0;
    }
    memcpy(chunk + used, item, (size_t)itemLen);
    used += (size_t)itemLen;
    first = false;
  }
  if (used + 2 >= sizeof(chunk)) {
    webServer.sendContent(chunk, used);
    used = 0;
  }
  chunk[used++] = ']';
  chunk[used++] = '}';
  webServer.sendContent(chunk, used);
  webServer.sendContent("", 0);
}

void handleEventsRequest() {
  // Стримим JSON небольшими блоками. Старый buildEventsJson() удерживал
  // ~2 КБ heap и мог перераспределять String при каждом запросе журнала.
  webServer.setContentLength(CONTENT_LENGTH_UNKNOWN);
  webServer.send(200, "application/json; charset=utf-8", "");
  char prefix[64];
  size_t prefixLen=(size_t)snprintf(prefix,sizeof(prefix),"{\"uptime\":%lu,\"events\":[",
                                    (unsigned long)(millis()/1000UL));
  webServer.sendContent(prefix,prefixLen);
  char chunk[1024]; size_t used=0;
  for (uint8_t n=0; n<eventCount; ++n) {
    const uint8_t idx=(eventHead+EVENT_CAPACITY-1-n)%EVENT_CAPACITY;
    const EventItem &event=eventData[idx];
    char item[448];
    size_t length=(size_t)snprintf(item,sizeof(item),"%s{\"s\":%lu,\"epoch\":%lu,\"previousBoot\":%s,\"text\":\"",
                                  n ? "," : "", (unsigned long)event.seconds,(unsigned long)event.epoch,event.boot==eventBoot?"false":"true");
    // Сохраняем байты UTF-8, экранируем только специальные JSON-символы.
    for (const uint8_t *src=(const uint8_t *)event.text; *src && length+18<sizeof(item); ++src) {
      if(*src=='"'||*src=='\\') item[length++]='\\';
      item[length++]=(*src<0x20)?' ':*src;
    }
    length+=(size_t)snprintf(item+length,sizeof(item)-length,"\",\"level\":%u}",(unsigned)event.level);
    if(used+length>sizeof(chunk)) {webServer.sendContent(chunk,used);used=0;}
    memcpy(chunk+used,item,length);used+=length;
  }
  if(used)webServer.sendContent(chunk,used);
  webServer.sendContent("]}",2);
  webServer.sendContent("",0);
}
String buildProcessArchiveJson() {
  String j; j.reserve(1200); j += F("{\"records\":[");
  for (uint8_t n=0; n<processArchiveCount; n++) {
    uint8_t idx = (processArchiveHead + PROCESS_ARCHIVE_CAPACITY - 1 - n) % PROCESS_ARCHIVE_CAPACITY;
    ProcessRecord &r = processArchive[idx];
    if (n) j += ',';
    j += F("{\"startUptime\":"); j += String(r.startedAt);
    j += F(",\"duration\":"); j += String(r.duration);
    j += F(",\"mode\":"); j += String(r.mode);
    j += F(",\"peak1\":"); if (isfinite(r.peak1)) j += String(r.peak1,1); else j += F("null");
    j += F(",\"peak2\":"); if (isfinite(r.peak2)) j += String(r.peak2,1); else j += F("null");
    j += F(",\"peak3\":"); if (isfinite(r.peak3)) j += String(r.peak3,1); else j += F("null");
    j += '}';
  }
  if (processArchiveActive) {
    if (processArchiveCount) j += ',';
    j += F("{\"startUptime\":"); j += String(processArchiveStarted);
    j += F(",\"duration\":"); j += String(millis()/1000UL - processArchiveStarted);
    j += F(",\"mode\":"); j += String(cfg.processMode);
    j += F(",\"peak1\":"); if (isfinite(processArchivePeak1)) j += String(processArchivePeak1,1); else j += F("null");
    j += F(",\"peak2\":"); if (isfinite(processArchivePeak2)) j += String(processArchivePeak2,1); else j += F("null");
    j += F(",\"peak3\":"); if (isfinite(processArchivePeak3)) j += String(processArchivePeak3,1); else j += F("null");
    j += F(",\"active\":true}");
  }
  j += F("]}"); return j;
}

String addressToString(const uint8_t *a) {
  char out[24];
  snprintf(out,sizeof(out),"%02X-%02X-%02X-%02X-%02X-%02X-%02X-%02X",
    a[0],a[1],a[2],a[3],a[4],a[5],a[6],a[7]);
  return String(out);
}

static uint8_t haCurrentStatus();
static void appendSensorDiagnostics112(String &j,uint8_t c){
  const auto &l=sensorLink112[c];uint32_t now=millis();
  j+=F(",\"stale\":");j+=(l.hasGood&&(l.stale||!channelReadOk(c)))?F("true"):F("false");
  j+=F(",\"lastTemperature\":");if(l.hasGood)j+=String(channelTemperature(c),1);else j+=F("null");
  j+=F(",\"totalErrors\":");j+=String(l.errors);
  j+=F(",\"readRetries\":");j+=String(l.retries);
  j+=F(",\"recoveredRetries\":");j+=String(l.recoveredRetries);
  j+=F(",\"rejected85\":");j+=String(l.rejected85);
  j+=F(",\"missingScans\":");j+=String(sensorMissingScans[c]);
  j+=F(",\"totalMissingScans\":");j+=String(l.scanMisses);
  j+=F(",\"outages\":");j+=String(l.outages);
  j+=F(",\"outageAgeMs\":");j+=String(l.outageAge(now));
  j+=F(",\"lastOutageMs\":");j+=String(l.lastOutageMs);
  j+=F(",\"recoverySamples\":");j+=String(l.recovery);
}

String buildDiagnosticsJson() {
  // Snapshot before allocating the response; exclude its own temporary buffer.
  const uint32_t diagHeap119=ESP.getFreeHeap(),diagBlock119=ESP.getMaxAllocHeap();
  const esp_partition_t* appPart119=esp_ota_get_running_partition();
  String j; j.reserve(4700);
  j += F("{\"firmwareVersion\":\""); j += F(DISTILLER_FIRMWARE_VERSION);
  j += F("\",\"buildDate\":\""); j += F(__DATE__); j += F(" "); j += F(__TIME__);
  j += F("\",\"deviceModel\":\""); j += F(DISTILLER_DEVICE_MODEL); j += F("\",\"uptime\":"); j += String(millis()/1000UL);
  j += F(",\"battery\":");appendBatteryJson119(j,false);
  j += F(",\"haStatus\":");j+=String(haCurrentStatus());
  j += F(",\"telegramMode\":");j+=String(tg.mode);
  j += F(",\"telegramState\":\"");j+=jsonEscape(tgState);j+='"';
  j += F(",\"heap\":"); j += String(diagHeap119);
  j += F(",\"maxFreeBlock\":"); j += String(diagBlock119);
  j += F(",\"heapFragmentation\":"); j += String(diagHeap119?100U-(uint32_t)((uint64_t)diagBlock119*100U/diagHeap119):0);
  j += F(",\"sketchFree\":"); j += String(ESP.getFreeSketchSpace());
  j += F(",\"appCapacity119\":"); j += String(appPart119?appPart119->size:0);
  j += F(",\"chipId\":\""); j += String(chipId32(),HEX); j += '"';
  j += F(",\"cpuMHz\":"); j += String(ESP.getCpuFreqMHz());
  j += F(",\"wifiRssi\":"); j += (homeWifiConnectedNow() ? String(WiFi.RSSI()) : String(0));
  j += F(",\"wifi\":\""); j += (wifiAPEnabled ? F("AP включена") : F("AP выключена"));
  j += F("\",\"ip\":\""); j += WiFi.softAPIP().toString();
  j += F("\",\"activeIp\":\"");j += (homeWifiConnectedNow()?WiFi.localIP():WiFi.softAPIP()).toString();
  j += F("\",\"staConfigured\":"); j += wifiStaConfigured ? F("true") : F("false");
  j += F(",\"staConnected\":"); j += (homeWifiConnectedNow() ? F("true") : F("false"));
  j += F(",\"staSsid\":\""); j += jsonEscape(homeSSID.c_str());
  j += F("\",\"staIp\":\""); j += WiFi.localIP().toString();
  j += F("\",\"staGateway\":\""); j += WiFi.gatewayIP().toString();
  j += F("\",\"resetReason\":\""); j += jsonEscape(String((int)esp_reset_reason()).c_str());
  String resetInfo = String(resetText117(resetCode117))+" ("+String(resetCode117)+")";
  j += F("\",\"resetInfo\":\""); j += jsonEscape(resetInfo.c_str());
  j += F("\",\"apClients\":"); j += String(WiFi.softAPgetStationNum());
  j += F(",\"apChannel\":"); j += String(WiFi.channel());
  j += F(",\"minHeap\":"); j += String(minFreeHeap);
  j += F(",\"minHeapSdk\":");j+=String(ESP.getMinFreeHeap());
  j += F(",\"heapTotal\":"); j += String(ESP.getHeapSize());
  j += F(",\"sketchSize\":"); j += String(ESP.getSketchSize());
  j += F(",\"settingsWriteFailures\":"); j += String(settingsWriteFailures);
  nvs_stats_t nvsStats118={};const esp_err_t nvsStatus118=nvs_get_stats("nvs",&nvsStats118);
  j+=F(",\"nvsStatus118\":");j+=String((int)nvsStatus118);
  j+=F(",\"nvsFree118\":");j+=String((unsigned long)nvsStats118.free_entries);
  j+=F(",\"nvsTotal118\":");j+=String((unsigned long)nvsStats118.total_entries);
  j+=F(",\"storageError118\":\"");j+=jsonEscape(storageLastError118);j+='"';
  j+=F(",\"storageBuild119\":\"V1.1.9\",\"checkpointStage119\":\"");j+=checkpointStage119;j+=F("\",\"checkpointMs119\":");j+=String(checkpointMs119);
  j+=F(",\"historyState119\":\"");j+=historyState119;j+='"';
  j+=F(",\"eepromDirty119\":");j+=EEPROM.dirty()?F("true"):F("false");
  j+=F(",\"storageCode119\":");j+=String((int)storageLastCode119);
  j+=F(",\"eepromReadbackBlocked\":");j+=EEPROM.readbackBlocked()?F("true"):F("false");
  j+=F(",\"wifiIndependent\":");j+=wifiIndependent124?F("true"):F("false");
  j+=F(",\"wifiPrimaryPending\":");j+=(wifiPrimaryPending124&&EEPROM.dirty())?F("true"):F("false");
  j+=F(",\"flashChipBytes\":");j+=String(ESP.getFlashChipSize());
  const esp_partition_t* running124=esp_ota_get_running_partition();
  j+=F(",\"appAddress\":");j+=String(running124?running124->address:0);
  j+=F(",\"appPartitionBytes\":");j+=String(running124?running124->size:0);
  const esp_partition_t* nvs124=esp_partition_find_first(ESP_PARTITION_TYPE_DATA,ESP_PARTITION_SUBTYPE_DATA_NVS,"nvs");
  j+=F(",\"nvsAddress\":");j+=String(nvs124?nvs124->address:0);
  j+=F(",\"nvsPartitionBytes\":");j+=String(nvs124?nvs124->size:0);

  j += F(",\"configEpoch\":"); j += String(configEpoch);
  j += F(",\"longHistoryCount\":0"); // legacy API field
  j += F(",\"historyMounted\":"); j += historyMounted?F("true"):F("false");
  const esp_partition_t* historyPart115=esp_partition_find_first(ESP_PARTITION_TYPE_DATA,ESP_PARTITION_SUBTYPE_DATA_SPIFFS,"spiffs");
  j += F(",\"historyPartitionBytes\":");j+=String(historyPart115?historyPart115->size:0);
  j += F(",\"historyRestored\":"); j += historyRestored?F("true"):F("false");
  j += F(",\"historyWriteFailed\":"); j += historyWriteFailed?F("true"):F("false");
  j += F(",\"archiveCheckpoints\":"); j += String(archiveSeq256);
  j += F(",\"archiveWriteFailed\":"); j += archiveFailed256?F("true"):F("false");
  j += F(",\"historyCheckpoints\":"); j += String(historySeq);
  j += F(",\"historyWriteMs\":"); j += String(historyWriteMs);
  j += F(",\"historyLastSaveUptime\":"); j += String(historySavedAt/1000UL);
  j += F(",\"historyCapacity\":"); j += String(HISTORY_CAPACITY);
  j += F(",\"historyStepSeconds\":"); j += String(HISTORY_INTERVAL_MS/1000UL);
  j += F(",\"eventCapacity\":"); j += String(EVENT_CAPACITY);
  j += F(",\"wifiReconnects\":"); j += String(wifiReconnectCount);
  j += F(",\"wifiDisconnects\":"); j += String(wifiDisconnectCount);
  j += F(",\"wifiLastConnected\":"); j += String(wifiLastConnectedAt);
  j += F(",\"wifiLastDisconnected\":"); j += String(wifiLastDisconnectedAt);
  j += F(",\"loopCount\":"); j += String(loopCount);
  j += F(",\"loopMaxGapMs\":"); j += String(loopMaxGapMs);
  j += F(",\"loopSlowCount\":"); j += String(loopSlowCount);
  j += F(",\"loopOver100\":"); j += String(loopOver100);
  j += F(",\"loopOver500\":"); j += String(loopOver500);
  j += F(",\"loopOver1000\":"); j += String(loopOver1000);
  j += F(",\"loopLastSlowGapMs\":"); j += String(loopLastSlowGapMs);
  j += F(",\"loopSlowRecent\":"); j += loopSlowRecent282()?F("true"):F("false");
  j += F(",\"haPausedForOta\":"); j += haPause116.load()?F("true"):F("false");
  j += F(",\"haNetworkActive\":"); j += haActive116.load()?F("true"):F("false");
  j += F(",\"netOwner117\":");j+=String(network117.owner());
  j += F(",\"ramLimited117\":");j+=ram117.limited?F("true"):F("false");
  j += F(",\"ramEntries117\":");j+=String(ram117.entries);
  j += F(",\"previousBootStage117\":");j+=String(previousStage117);
  j += F(",\"rollbackState117\":");j+=String(rollbackState117);
  j+=F(",\"bootHistory117\":[");for(uint8_t i=0;i<bootHistory117.count;i++){if(i)j+=',';const BootEntry117& b=bootHistory117.items[(bootHistory117.head+8-bootHistory117.count+i)%8];j+=F("{\"reason\":");j+=String(b.reason);j+=F(",\"stage\":");j+=String(b.stage);j+='}';}j+=']';
  j += F(",\"loopLastSlowAgeSec\":"); if(loopLastSlowAtUs) j += String((unsigned long)((esp_timer_get_time()-loopLastSlowAtUs)/1000000LL)); else j += F("null");
  j += F(",\"loopLastSlowSource\":\""); j += loopLastSlowSource; j += '"';
  j += F(",\"loopLastSlowHttpUri\":\""); j += jsonEscape(loopLastSlowHttpUri); j += '"';
  j += F(",\"loopMaxDurationMs\":"); j += String(loopMaxDurationMs);
  j += F(",\"loopMaxWebMs\":"); j += String(loopMaxWebMs);
  j += F(",\"loopMaxHttpClientMs\":"); j += String(loopMaxHttpClientMs);
  j += F(",\"jsonQueued\":");j+=String(jsonQueued115);
  j += F(",\"jsonAborted\":");j+=String(jsonAborted115);
  j += F(",\"jsonBusy\":");j+=String(jsonBusy115);
  j += F(",\"jsonBuildMaxMs\":");j+=String(jsonBuildMax115);
  j += F(",\"loopMaxWifiMaintainMs\":"); j += String(loopMaxWifiMaintainMs);
  j += F(",\"loopMaxHttpUri\":\""); j += jsonEscape(loopMaxHttpUri); j += '"';
  j += F(",\"uiFullResponses\":"); j += String(uiFullResponses);
  j += F(",\"uiCachedResponses\":"); j += String(uiCachedResponses);
  j += F(",\"uiLastSendMs\":"); j += String(uiLastSendMs);
  j += F(",\"uiMaxSendMs\":"); j += String(uiMaxSendMs);
  j += F(",\"uiAbortedResponses\":"); j += String(uiAbortedResponses);
  j += F(",\"uiBusyResponses\":"); j += String(uiBusyResponses);
  j += F(",\"uiMaxPumpMs\":"); j += String(uiMaxPumpMs);
  j += F(",\"loopMaxSensorMs\":"); j += String(loopMaxSensorMs);
  j += F(",\"loopMaxTelemetryMs\":"); j += String(loopMaxTelemetryMs);
  j += F(",\"loopMaxFlashMs\":"); j += String(loopMaxFlashMs);
  j += F(",\"loopMaxMenuMs\":"); j += String(loopMaxMenuMs);
  j += F(",\"loopMaxMenuRenderMs\":"); j += String(loopMaxMenuRenderMs);
  j += F(",\"loopMaxMenuLogicMs\":"); j += String(loopMaxMenuLogicMs);
  j += F(",\"loopMaxDisplayMs\":"); j += String(loopMaxDisplayMs);
  j += F(",\"loopMaxOtherMs\":"); j += String(loopMaxOtherMs);
  j += F(",\"watchdog\":\"ESP32-C3 FreeRTOS / SDK watchdog\"");
  j += F(",\"loopSlowThresholdMs\":1500");
  j += F(",\"autoStage\":"); j += String((uint8_t)autoStage);
  j += F(",\"stageRate\":"); j += String(stageRateCMin,2);
  j += F(",\"stageChanges\":"); j += String(stageChanges);
  j += F(",\"busDevices\":"); j += String(detectedSensorCount);
  j += F(",\"sensor1\":{\"installed\":");j+=addressEmpty(cfg.address1)?F("false"):F("true");j+=F(",\"found\":"); j += sensor1Found ? F("true") : F("false");
  j += F(",\"readOk\":"); j += channelReadOk(0) ? F("true") : F("false");
  j += F(",\"monitored\":"); j += channelMonitored(0) ? F("true") : F("false");
  j += F(",\"uiState\":"); j += String(channelUiState(0));
  j += F(",\"readFailures\":"); j += String(sensorReadFailures[0]);
  j += F(",\"lastGoodAgeMs\":"); if(sensorLink112[0].hasGood) j += String(millis()-sensorLink112[0].lastGood); else j += F("null");
  appendSensorDiagnostics112(j,0);
  j += F(",\"address\":\""); j += addressToString(cfg.address1);
  j += F("\",\"temperature\":"); if (channelReadOk(0) && !sensorLink112[0].stale) j += String(temp1,1); else j += F("null");
  j += F("},\"sensor2\":{\"installed\":");j+=addressEmpty(cfg.address2)?F("false"):F("true");j+=F(",\"found\":"); j += sensor2Found ? F("true") : F("false");
  j += F(",\"readOk\":"); j += channelReadOk(1) ? F("true") : F("false");
  j += F(",\"monitored\":"); j += channelMonitored(1) ? F("true") : F("false");
  j += F(",\"uiState\":"); j += String(channelUiState(1));
  j += F(",\"readFailures\":"); j += String(sensorReadFailures[1]);
  j += F(",\"lastGoodAgeMs\":"); if(sensorLink112[1].hasGood) j += String(millis()-sensorLink112[1].lastGood); else j += F("null");
  appendSensorDiagnostics112(j,1);
  j += F(",\"address\":\""); j += addressToString(cfg.address2);
  j += F("\",\"temperature\":"); if (channelReadOk(1) && !sensorLink112[1].stale) j += String(temp2,1); else j += F("null");
  j += F("},\"sensor3\":{\"installed\":"); j += !addressEmpty(sensor3Cfg.address) ? F("true") : F("false");
  j += F(",\"found\":"); j += sensor3Found ? F("true") : F("false");
  j += F(",\"readOk\":"); j += channelReadOk(2) ? F("true") : F("false");
  j += F(",\"monitored\":"); j += channelMonitored(2) ? F("true") : F("false");
  j += F(",\"uiState\":"); j += String(channelUiState(2));
  j += F(",\"readFailures\":"); j += String(sensorReadFailures[2]);
  j += F(",\"lastGoodAgeMs\":"); if(sensorLink112[2].hasGood) j += String(millis()-sensorLink112[2].lastGood); else j += F("null");
  appendSensorDiagnostics112(j,2);
  j += F(",\"address\":\""); j += addressToString(sensor3Cfg.address);
  j += F("\",\"temperature\":"); if (channelReadOk(2) && !sensorLink112[2].stale) j += String(temp3,1); else j += F("null");
  j += F("}}"); return j;
}



String buildSettingsJson() {
  String j;
  j.reserve(420);
  j += F("{\"revision\":"); j += String(settingsRevision);
  j += F(",\"name1\":\""); j += jsonEscape(cfg.name1);
  j += F("\",\"name2\":\""); j += jsonEscape(cfg.name2);
  j += F("\",\"name3\":\""); j += jsonEscape(sensor3Cfg.name);
  j += F("\",\"warning1\":"); j += String(cfg.warning1, 1);
  j += F(",\"warning2\":"); j += String(cfg.warning2, 1);
  j += F(",\"alarm1\":"); j += String(cfg.alarm1, 1);
  j += F(",\"alarm2\":"); j += String(cfg.alarm2, 1);
  j += F(",\"offset1\":"); j += String(cfg.offset1, 1);
  j += F(",\"offset2\":"); j += String(cfg.offset2, 1);
  j += F(",\"warning3\":"); j += String(sensor3Cfg.warning,1);
  j += F(",\"alarm3\":"); j += String(sensor3Cfg.alarm,1);
  j += F(",\"offset3\":"); j += String(sensor3Cfg.offset,1);
  j += F(",\"processMode\":"); j += String(cfg.processMode);
  j += F(",\"monitorSensor3\":"); j += String(channelMonitored(2)?1:0);
  j += F(",\"updateInterval\":"); j += String(webUpdateIntervalMs);
  j += F(",\"displaySensors\":"); j += String(displaySensorCount);
  j += F(",\"displayPrimaryChannel\":"); j += String(displayPrimaryChannel);
  j += F(",\"batteryCalibration\":"); j += String(batteryCfg.calibration,3);
  j += F(",\"batteryLowVoltage\":"); j += String(batteryCfg.lowVoltage,2);
  j += F(",\"batteryChargingDetection\":"); j += String((unsigned)batteryCfg.chargingDetection);
  j += '}';
  return j;
}

bool readFloatArg(const char *key, float &out, float low, float high) {
  if (!webServer.hasArg(key) || webServer.arg(key).length() == 0) return false;
  String v = webServer.arg(key);
  char *end = nullptr;
  float n = strtof(v.c_str(), &end);
  if (end == v.c_str() || *end != '\0' || !isfinite(n) || n < low || n > high) return false;
  out = n;
  return true;
}

bool requestHasCurrentRevision() {
  if (!webServer.hasArg("revision")) return false;
  const String value = webServer.arg("revision");
  if (!value.length() || value.length() > 10) return false;
  for (size_t i=0;i<value.length();++i) if (value[i]<'0'||value[i]>'9') return false;
  return strtoul(value.c_str(), nullptr, 10) == settingsRevision;
}
// Independent battery write: no sensor thresholds, process or network settings touched.
static bool measuredBatteryCalibration(const uint16_t samples[4],float target,float& coefficient){
  uint32_t sum=0;uint16_t low=65535,high=0;
  for(uint8_t i=0;i<4;i++){uint16_t sample=samples[i];sum+=sample;if(sample<low)low=sample;if(sample>high)high=sample;}
  if(low<=8||high>=2400||high-low>15)return false;
  const float uncalibrated=(sum/4.0f)*BATTERY_ADC_SCALE;
  const float factor=target/uncalibrated;
  if(!isfinite(factor)||factor<0.70f||factor>1.30f)return false;
  coefficient=roundf(factor*1000.0f)/1000.0f;return true;
}
static bool fullBatteryCalibration(const uint16_t samples[4],float& coefficient){
  return measuredBatteryCalibration(samples,4.20f,coefficient);
}
static void handleBatteryPost(){
  if(!requireUiRequest())return;
  if(page==PAGE_BATTERY){webServer.send(409,"application/json; charset=utf-8","{\"ok\":false,\"error\":\"Закройте настройки батареи на TFT\"}");return;}
  if(webServer.arg("revision")!=String(batteryRevision)){webServer.send(409,"application/json; charset=utf-8","{\"ok\":false,\"error\":\"Настройки аккумулятора изменились. Отмените изменения и загрузите снова.\"}");return;}
  BatteryPrefsStore next=batteryCfg; const bool automatic=webServer.arg("action")=="full";
  const bool measured=webServer.arg("action")=="measured";
  if(automatic||measured){
    if(automatic&&webServer.arg("confirm")!="FULL_4_20"){webServer.send(400,"application/json","{\"ok\":false}");return;}
    // Fresh independent samples, not the filtered value or a forced percentage.
    uint16_t samples[4];for(uint8_t i=0;i<4;i++)samples[i]=readBatteryAdcAverage();
    float target=4.20f;
    if(measured&&!readFloatArg("measuredVoltage",target,2.50f,4.25f)){webServer.send(400,"application/json; charset=utf-8","{\"ok\":false,\"error\":\"Введите измеренное напряжение 2.50–4.25 В\"}");return;}
    if(!(automatic?fullBatteryCalibration(samples,next.calibration):measuredBatteryCalibration(samples,target,next.calibration))){webServer.send(422,"application/json; charset=utf-8","{\"ok\":false,\"error\":\"Напряжение нестабильно или вне диапазона калибровки. Проверьте аккумулятор и делитель GPIO0\"}");return;}
  }else if(webServer.arg("action")=="save"){
    if(!readFloatArg("batteryCalibration",next.calibration,0.70f,1.30f)||!readFloatArg("batteryLowVoltage",next.lowVoltage,3.00f,3.60f)||(webServer.arg("batteryChargingDetection")!="0"&&webServer.arg("batteryChargingDetection")!="1")){webServer.send(400,"application/json; charset=utf-8","{\"ok\":false,\"error\":\"Проверьте параметры батареи\"}");return;}
    next.chargingDetection=webServer.arg("batteryChargingDetection")=="1";
  }else{webServer.send(400,"application/json","{\"ok\":false}");return;}
  next.magic=BATTERY_PREFS_MAGIC;
  if(!commitBatteryPrefs(next,automatic||measured)){webServer.send(500,"application/json; charset=utf-8","{\"ok\":false,\"error\":\"Ошибка записи Flash. Настройки не сохранены\"}");return;}
  if(automatic||measured)batCalibrationAt271=millis()?millis():1;
  addWebEvent(automatic?"Батарея: калибровка полного заряда":measured?"Батарея: калибровка мультиметром":"Настройки батареи сохранены",0);
  webServer.send(200,"application/json; charset=utf-8",buildBatteryJson(true));
}

void handleSettingsPost() {
  if (!requireUiRequest()) return;
  if (!requestHasCurrentRevision()) {
    webServer.send(409, "application/json; charset=utf-8",
      "{\"ok\":false,\"error\":\"Настройки изменились на устройстве. Скопируйте свои значения и нажмите «Обновить настройки», затем сохраните снова.\"}");
    return;
  }
  const char *nameKeys[3] = {"name1", "name2", "name3"};
  String names[3];
  for (uint8_t i = 0; i < 3; i++) {
    if (!webServer.hasArg(nameKeys[i])) {
      webServer.send(400, "application/json", "{\"ok\":false,\"error\":\"Не заполнены названия всех каналов\"}");
      return;
    }
    names[i] = webServer.arg(nameKeys[i]);
    names[i].trim();
    if (names[i].length() == 0 || names[i].length() > 24) {
      webServer.send(400, "application/json", "{\"ok\":false,\"error\":\"Название каждого канала: 1–24 байта UTF-8\"}");
      return;
    }
  }

  float warnings[3], alarms[3], offsets[3];
  for (uint8_t i = 0; i < 3; i++) {
    char key[20];
    snprintf(key, sizeof(key), "warning%u", (unsigned)(i + 1));
    if (!readFloatArg(key, warnings[i], -55, 125)) {
      webServer.send(400, "application/json", "{\"ok\":false,\"error\":\"Проверьте числовые значения настроек\"}"); return;
    }
    snprintf(key, sizeof(key), "alarm%u", (unsigned)(i + 1));
    if (!readFloatArg(key, alarms[i], -55, 125)) {
      webServer.send(400, "application/json", "{\"ok\":false,\"error\":\"Проверьте числовые значения настроек\"}"); return;
    }
    snprintf(key, sizeof(key), "offset%u", (unsigned)(i + 1));
    if (!readFloatArg(key, offsets[i], -10, 10)) {
      webServer.send(400, "application/json", "{\"ok\":false,\"error\":\"Проверьте числовые значения настроек\"}"); return;
    }
    if (warnings[i] >= alarms[i]) {
      webServer.send(400, "application/json", "{\"ok\":false,\"error\":\"Предупреждение должно быть ниже аварийного порога на каждом канале\"}");
      return;
    }
  }

  if (!webServer.hasArg("processMode")) {
    webServer.send(400, "application/json", "{\"ok\":false,\"error\":\"Не указан режим процесса\"}"); return;
  }
  const String modeRaw=webServer.arg("processMode");
  int mode=(modeRaw.length()==1&&modeRaw[0]>='0'&&modeRaw[0]<='3')?modeRaw[0]-'0':-1;
  if (mode < 0 || mode > 3) {
    webServer.send(400, "application/json", "{\"ok\":false,\"error\":\"Некорректный режим процесса\"}"); return;
  }
  if(onlineOtaWriting&&mode!=0){webServer.send(409,"application/json","{\"ok\":false,\"error\":\"Сначала завершите операцию OTA\"}");return;}
  int ui = webUpdateIntervalMs;
  if (webServer.hasArg("updateInterval")) {
    ui = webServer.arg("updateInterval").toInt();
    if (ui != 1000 && ui != 2000 && ui != 5000 && ui != 10000) {
      webServer.send(400, "application/json", "{\"ok\":false,\"error\":\"Интервал: 1, 2, 5 или 10 секунд\"}"); return;
    }
  }
  // General settings may omit TFT parameters; older clients and backup import remain compatible.
  int visibleSensors = webServer.hasArg("displaySensors") ? webServer.arg("displaySensors").toInt() : displaySensorCount;
  if (visibleSensors < 1 || visibleSensors > 3) {
    webServer.send(400, "application/json", "{\"ok\":false,\"error\":\"Можно отображать от 1 до 3 датчиков\"}"); return;
  }

  int primary=displayPrimaryChannel;
  if(webServer.hasArg("displayPrimaryChannel")){
    String raw=webServer.arg("displayPrimaryChannel");
    if(raw.length()!=1||raw[0]<'0'||raw[0]>'3'){
      webServer.send(400,"application/json","{\"ok\":false,\"error\":\"Канал: Авто или 1–3\"}");return;
    }
    primary=raw[0]-'0';
  }
  float batteryCalibration = batteryCfg.calibration, batteryLowVoltage = batteryCfg.lowVoltage;
  if (webServer.hasArg("batteryCalibration") && !readFloatArg("batteryCalibration", batteryCalibration, 0.70f, 1.30f)) {
    webServer.send(400, "application/json", "{\"ok\":false,\"error\":\"Калибровка аккумулятора должна быть 0.70–1.30\"}"); return;
  }
  if (webServer.hasArg("batteryLowVoltage") && !readFloatArg("batteryLowVoltage", batteryLowVoltage, 3.00f, 3.60f)) {
    webServer.send(400, "application/json", "{\"ok\":false,\"error\":\"Нижний порог должен быть 3.00–3.60 В\"}"); return;
  }
  const bool changesBattery=webServer.hasArg("batteryCalibration")||webServer.hasArg("batteryLowVoltage")||webServer.hasArg("batteryChargingDetection");
  if(changesBattery&&page==PAGE_BATTERY){webServer.send(409,"application/json; charset=utf-8","{\"ok\":false,\"error\":\"Закройте настройки батареи на TFT\"}");return;}
  if(webServer.hasArg("batteryChargingDetection")&&webServer.arg("batteryChargingDetection")!="0"&&webServer.arg("batteryChargingDetection")!="1"){webServer.send(400,"application/json","{\"ok\":false}");return;}
  BatteryPrefsStore batteryOld=batteryCfg;BatteryCalDate oldDate={};EEPROM.get(BATTERY_CAL_DATE_ADDR,oldDate);const Settings oldCfg=cfg;const Sensor3Store oldSensor3=sensor3Cfg;const uint16_t oldInterval=webUpdateIntervalMs;const uint8_t oldCount=displaySensorCount,oldPrimary=displayPrimaryChannel;
  const uint32_t writeFailuresBefore=settingsWriteFailures; eepromBatch=true;
  if(changesBattery){if(webServer.hasArg("batteryChargingDetection"))batteryCfg.chargingDetection=webServer.arg("batteryChargingDetection")=="1";batteryCfg.calibration=batteryCalibration;batteryCfg.lowVoltage=batteryLowVoltage;if(batteryCfg.calibration!=batteryOld.calibration){BatteryCalDate date={BATTERY_CAL_DATE_MAGIC,0};EEPROM.put(BATTERY_CAL_DATE_ADDR,date);}saveBatteryPrefs();}

  char *namesOut[3] = {cfg.name1, cfg.name2, sensor3Cfg.name};
  for (uint8_t i = 0; i < 3; i++) {
    strncpy(namesOut[i], names[i].c_str(), 24);
    namesOut[i][24] = '\0';
    *channelWarningPtr(i) = warnings[i];
    *channelAlarmPtr(i) = alarms[i];
    *channelOffsetPtr(i) = offsets[i];
  }
  webUpdateIntervalMs = (uint16_t)ui;
  displaySensorCount = (uint8_t)visibleSensors;
  displayPrimaryChannel = (uint8_t)primary;
  saveWebPrefs();
  saveApPrefs();
  uint8_t oldMode = cfg.processMode;
  cfg.processMode = (uint8_t)mode;
  saveSettings();
  saveSensor3Settings();
  finishEepromBatch();
  if(settingsWriteFailures!=writeFailuresBefore){cfg=oldCfg;sensor3Cfg=oldSensor3;webUpdateIntervalMs=oldInterval;displaySensorCount=oldCount;displayPrimaryChannel=oldPrimary;batteryCfg=batteryOld;eepromBatch=true;saveSettings();saveSensor3Settings();saveWebPrefs();saveApPrefs();if(changesBattery){saveBatteryPrefs();EEPROM.put(BATTERY_CAL_DATE_ADDR,oldDate);}const bool rolledBack=finishEepromBatch();webServer.send(500,"application/json; charset=utf-8",rolledBack?"{\"ok\":false,\"error\":\"Ошибка записи. Прежние параметры восстановлены\"}":"{\"ok\":false,\"error\":\"Ошибка записи и отката Flash. Проверьте устройство\"}");return;}
  if(oldMode!=cfg.processMode)updateProcessTimer();
  if(changesBattery){if(batteryCfg.calibration!=batteryOld.calibration){resetBatteryHistory271();batCalibrationAt271=0;}++batteryRevision;resetBatteryMeasurements();}
  addWebEvent("Настройки датчиков и калибровка сохранены", 0);
  if(page==PAGE_MAIN && !screenBlanked){drawMainStatic();updateMainDisplay();}
  webServer.send(200, "application/json", "{\"ok\":true}");
}


// Compact dashboard controls; do not rewrite other settings from stale form values.
void handleQuickModePost(){
  if(!requireUiRequest())return;
  if(webServer.hasArg("revision")&&!requestHasCurrentRevision()){
    webServer.send(409,"application/json; charset=utf-8","{\"ok\":false,\"error\":\"Настройки изменились. Откройте заново.\"}");return;
  }
  if(!webServer.hasArg("mode") || webServer.arg("mode").length()!=1){
    webServer.send(400,"application/json","{\"ok\":false,\"error\":\"Не указан режим\"}");return;
  }
  char ch=webServer.arg("mode")[0];
  if(ch<'0'||ch>'3'){webServer.send(400,"application/json","{\"ok\":false,\"error\":\"Неверный режим\"}");return;}
  uint8_t next=(uint8_t)(ch-'0');
  if(onlineOtaWriting&&next!=0){webServer.send(409,"application/json","{\"ok\":false,\"error\":\"Сначала завершите операцию OTA\"}");return;}
  if(cfg.processMode!=next){
    const uint32_t failures=settingsWriteFailures;const uint8_t oldMode=cfg.processMode;cfg.processMode=next;saveSettings();if(settingsWriteFailures!=failures){cfg.processMode=oldMode;const uint32_t before=settingsWriteFailures;saveSettings();webServer.send(500,"application/json",before==settingsWriteFailures?"{\"ok\":false,\"error\":\"Ошибка записи. Прежний режим восстановлен\"}":"{\"ok\":false,\"error\":\"Ошибка записи и отката Flash\"}");return;}updateProcessTimer();
    addWebEvent("Режим изменён с веб-панели",0);
    if(page==PAGE_MAIN&&!screenBlanked){drawMainStatus();drawMainTimer();}
  }
  webServer.send(200,"application/json","{\"ok\":true}");
}
void handleQuickThresholdPost(){
  if(!requireUiRequest())return;
  if(webServer.hasArg("revision")&&!requestHasCurrentRevision()){
    webServer.send(409,"application/json; charset=utf-8","{\"ok\":false,\"error\":\"Настройки изменились. Откройте заново.\"}");return;
  }
  if(!webServer.hasArg("channel") || webServer.arg("channel").length()!=1){
    webServer.send(400,"application/json","{\"ok\":false,\"error\":\"Укажите канал\"}");return;
  }
  char id=webServer.arg("channel")[0];
  if(id<'1'||id>'3'){
    webServer.send(400,"application/json","{\"ok\":false,\"error\":\"Канал 1–3\"}");return;
  }
  float warning=0,alarm=0;
  if(!readFloatArg("warning",warning,-55,125)||!readFloatArg("alarm",alarm,-55,125)||warning>=alarm){
    webServer.send(400,"application/json","{\"ok\":false,\"error\":\"Предупреждение должно быть ниже аварии; диапазон −55…125 °C\"}");return;
  }
  uint8_t i=(uint8_t)(id-'1');
  String name=webServer.hasArg("name")?webServer.arg("name"):String(channelName(i));
  name.trim();
  if(name.length()==0||name.length()>24){webServer.send(400,"application/json","{\"ok\":false,\"error\":\"Название: 1–24 байта UTF-8\"}");return;}
  char *out=i==0?cfg.name1:i==1?cfg.name2:sensor3Cfg.name;
  if(name==String(out)&&*channelWarningPtr(i)==warning&&*channelAlarmPtr(i)==alarm){webServer.send(200,"application/json","{\"ok\":true}");return;}
  const Settings oldCfg=cfg;const Sensor3Store oldSensor3=sensor3Cfg;
  strncpy(out,name.c_str(),24);out[24]='\0';
  *channelWarningPtr(i)=warning;*channelAlarmPtr(i)=alarm;
  const uint32_t failures=settingsWriteFailures;if(i==2)saveSensor3Settings();else saveSettings();if(settingsWriteFailures!=failures){cfg=oldCfg;sensor3Cfg=oldSensor3;const uint32_t before=settingsWriteFailures;if(i==2)saveSensor3Settings();else saveSettings();webServer.send(500,"application/json",before==settingsWriteFailures?"{\"ok\":false,\"error\":\"Ошибка записи. Прежние пороги восстановлены\"}":"{\"ok\":false,\"error\":\"Ошибка записи и отката Flash\"}");return;}
  addWebEvent("Пороги изменены с главной панели",0);
  if(page==PAGE_MAIN&&!screenBlanked){drawMainStatic();updateMainDisplay();}
  webServer.send(200,"application/json","{\"ok\":true}");
}

// Переназначение ROM-адреса позволяет вручную сопоставить датчик и номер гнезда.
// На общей шине OneWire устройство не умеет определять физический разъём.
void handleSensorAssignPost(){
  if(!requireUiRequest())return;
  String target=webServer.arg("toChannel"), action=webServer.arg("action");
  if(target.length()!=1||target[0]<'1'||target[0]>'3'){webServer.send(400,"application/json","{\"ok\":false}");return;}
  uint8_t c=target[0]-'1', bit=1<<c;
  const uint8_t oldMask=sensorMask,oldKnown=sensorKnownMask;uint8_t oldRom[8];memcpy(oldRom,sensorRom(c),8);const uint32_t oldGrace=sensorGraceUntil[c];
  if(action=="disable"){sensorMask&=~bit;sensorKnownMask|=bit;}
  else if(action=="enable"){
    if(addressEmpty(sensorRom(c))){webServer.send(400,"application/json","{\"ok\":false,\"error\":\"Сначала выберите физический датчик\"}");return;}
    sensorMask|=bit;sensorKnownMask|=bit;sensorGraceUntil[c]=millis()+5000UL;
  }else if(action=="bind"){
    if(conversionPending){webServer.send(409,"application/json","{\"ok\":false,\"error\":\"Идёт измерение, повторите действие\"}");return;}
    String rom=webServer.arg("rom");int idx=-1;
    for(uint8_t i=0;i<busRomCount;i++)if(addressToString(busRoms[i])==rom)idx=i;
    if(idx<0){webServer.send(400,"application/json","{\"ok\":false,\"error\":\"Датчик не найден. Повторите поиск\"}");return;}
    for(uint8_t j=0;j<3;j++)if(j!=c&&sameAddress(sensorRom(j),busRoms[idx])){webServer.send(409,"application/json","{\"ok\":false,\"error\":\"Датчик уже назначен другому имени\"}");return;}
    memcpy(sensorRom(c),busRoms[idx],8);sensorMask|=bit;sensorKnownMask|=bit;
  }else{webServer.send(400,"application/json","{\"ok\":false}");return;}
  // Commit mapping + monitor mask together before resetting live measurements.
  eepromBatch=true;if(action=="bind"){if(c==2)saveSensor3Settings();else saveSettings();}saveThirdMonitorPref();
  if(!finishEepromBatch()){
    sensorMask=oldMask;sensorKnownMask=oldKnown;memcpy(sensorRom(c),oldRom,8);sensorGraceUntil[c]=oldGrace;
    eepromBatch=true;if(action=="bind"){if(c==2)saveSensor3Settings();else saveSettings();}saveThirdMonitorPref();finishEepromBatch();storageReply118();return;
  }
  if(action=="bind"){
    if(c==0){sensor1Found=false;temp1=DEVICE_DISCONNECTED_C;lastValidRead1=0;}else if(c==1){sensor2Found=false;temp2=DEVICE_DISCONNECTED_C;lastValidRead2=0;}else{sensor3Found=false;temp3=DEVICE_DISCONNECTED_C;lastValidRead3=0;}
    sensorReadOk[c]=false;sensorReadFailures[c]=0;sensorLink112[c]=SensorLink112();sensorMissingScans[c]=0;
    sensors.setResolution(sensorRom(c),12);sensorScanRequested=true;sensorGraceUntil[c]=millis()+5000UL;
  }
  addWebEvent("Контроль датчика изменён",0);
  if(page==PAGE_MAIN&&!screenBlanked){drawMainStatic();updateMainDisplay();}
  webServer.send(200,"application/json","{\"ok\":true}");
}

String buildDisplayJson(){
  String j="{\"ok\":true,\"theme\":";j+=String(screenCfg.theme);
  j+=F(",\"accent\":");j+=String(screenCfg.accent);
  j+=F(",\"layout\":");j+=String(screenCfg.layout);
  j+=F(",\"brightness\":");j+=String(screenCfg.brightness);
  j+=F(",\"autoDim\":");j+=String(screenCfg.autoDim);
  j+=F(",\"sleepCode\":");j+=String(screenCfg.sleepCode);
  j+=F(",\"returnCode\":");j+=String(screenCfg.returnCode);
  j+=F(",\"font\":");j+=String(displayFontChoice);
  j+=F(",\"showIp\":");j+=String(screenCfg.showIp);
  j+=F(",\"showWifi\":");j+=String(screenCfg.showWifi);
  j+=F(",\"showBattery\":");j+=String(screenCfg.showBattery);
  j+=F(",\"showTimer\":");j+=String(screenCfg.showTimer);
  j+=F(",\"blinkAlarm\":");j+=String(screenCfg.blinkAlarm);
  j+=F(",\"animations\":");j+=String(screenCfg.animations);
  j+=F(",\"displaySensors\":");j+=String(displaySensorCount);
  j+=F(",\"displayPrimaryChannel\":");j+=String(displayPrimaryChannel);
  j+=F(",\"revision\":");j+=String(settingsRevision);j+=F(",\"nightEnabled\":");j+=String(tftNight.enabled);j+=F(",\"nightStart\":");j+=String(tftNight.startHour);j+=F(",\"nightEnd\":");j+=String(tftNight.endHour);j+=F(",\"nightOffset\":");j+=String((int)tftNight.utcQuarter);j+=F(",\"brightnessNote\":\"software_pixels_only\"}");return j;
}
void handleDisplayPost(){
  if(!requireUiRequest())return;
  if(cydCal.active){webServer.send(409,"text/plain; charset=utf-8","Завершите калибровку на дисплее");return;}
  if(!requestHasCurrentRevision()){webServer.send(409,"application/json; charset=utf-8","{\"ok\":false,\"error\":\"Настройки изменились. Отмените черновик и загрузите снова.\"}");return;}
  struct Field {const char *key;uint8_t *target;uint8_t maxValue;};
  Field fields[]={
    {"theme",&screenCfg.theme,5},{"accent",&screenCfg.accent,2},
    {"layout",&screenCfg.layout,2},{"brightness",&screenCfg.brightness,2},
    {"autoDim",&screenCfg.autoDim,1},{"sleepCode",&screenCfg.sleepCode,4},
    {"returnCode",&screenCfg.returnCode,4},{"font",&displayFontChoice,2},
    {"showIp",&screenCfg.showIp,1},{"showWifi",&screenCfg.showWifi,1},
    {"showBattery",&screenCfg.showBattery,1},{"showTimer",&screenCfg.showTimer,1},
    {"blinkAlarm",&screenCfg.blinkAlarm,1},{"animations",&screenCfg.animations,1},
    {"displaySensors",&displaySensorCount,3},{"displayPrimaryChannel",&displayPrimaryChannel,3}
  };
  uint8_t staged[sizeof(fields)/sizeof(fields[0])];
  for(size_t i=0;i<sizeof(fields)/sizeof(fields[0]);i++){
    String v=webServer.arg(fields[i].key);if(!webServer.hasArg(fields[i].key)||v.length()!=1||v[0]<'0'||v[0]>'9'){
      webServer.send(400,"application/json","{\"ok\":false,\"error\":\"Некорректный параметр дисплея\"}");return;
    }
    int n=v[0]-'0';if(n>fields[i].maxValue || (i==14 && n==0)){
      webServer.send(400,"application/json","{\"ok\":false,\"error\":\"Значение вне диапазона\"}");return;
    }
    staged[i]=(uint8_t)n;
  }
  TftNightPrefs nextNight=tftNight;
  if(webServer.hasArg("nightEnabled")){float enabled,start,end,offset;if(!readFloatArg("nightEnabled",enabled,0,1)||!readFloatArg("nightStart",start,0,23)||!readFloatArg("nightEnd",end,0,23)||!readFloatArg("nightOffset",offset,-48,56)||floorf(enabled)!=enabled||floorf(start)!=start||floorf(end)!=end||floorf(offset)!=offset){webServer.send(400,"application/json; charset=utf-8","{\"ok\":false,\"error\":\"Проверьте ночное расписание\"}");return;}nextNight={TFT_NIGHT_MAGIC,(uint8_t)enabled,(uint8_t)start,(uint8_t)end,(int8_t)offset};if(!validTftNight(nextNight)){webServer.send(400,"application/json; charset=utf-8","{\"ok\":false,\"error\":\"Начало и конец ночного режима должны различаться\"}");return;}}
  uint8_t old[sizeof(fields)/sizeof(fields[0])];for(size_t i=0;i<sizeof(fields)/sizeof(fields[0]);i++){old[i]=*fields[i].target;*fields[i].target=staged[i];}TftNightPrefs oldNight=tftNight;tftNight=nextNight;
  if(!saveAllDisplaySettings()){for(size_t i=0;i<sizeof(fields)/sizeof(fields[0]);i++)*fields[i].target=old[i];tftNight=oldNight;const bool rollback=saveAllDisplaySettings();applyDisplayFont();webServer.send(500,"application/json; charset=utf-8",rollback?"{\"ok\":false,\"error\":\"Ошибка Flash. Прежние параметры восстановлены\"}":"{\"ok\":false,\"error\":\"Ошибка Flash и отката\"}");return;}applyDisplayFont();
  lastUiActivity=millis();screenAutoDim=false;menuGoMain();
  webServer.send(200,"application/json",buildDisplayJson());
}

// Статическая HTML-панель хранится во flash, а не в динамической RAM-строке.
// HTML веб-панели вынесен в отдельный заголовок, чтобы Arduino preprocessor
// не разбирал JavaScript как код .ino.
#include "distiller_pro_web_page.h"
#include "setup_web122.h"

static void sendSetup122(){
  webServer.sendHeader("Cache-Control","no-store, max-age=0");
  webServer.send_P(200,PSTR("text/html; charset=utf-8"),SETUP_WEB122);
}
static bool acceptsGzip122(){
  String enc=webServer.header("Accept-Encoding"); enc.toLowerCase();
  return enc.indexOf("gzip")>=0;
}

#include "ui_stream282.h"
// The two retained WiFiClient copies own the shared TCP handles after WebServer
// releases its request. Only the Arduino loop accesses these slots; API and OTA
// callbacks remain on the original thread. ESP32 PROGMEM is memory-mapped.
struct UiTransfer282 {
  WiFiClient client;
  UiStreamCursor282 cursor;
  char header[480];
  size_t headerLen=0, bodyLen=0;
  bool active=false, cached=false, json=false;
  String payload;
};
static UiTransfer282 uiTransfers282[2];
static void jsonBusyReply115(){
  ++jsonBusy115;
  static const char busy[]="HTTP/1.1 503 Service Unavailable\r\nConnection: close\r\nCache-Control: no-store\r\nRetry-After: 2\r\nContent-Length: 0\r\n\r\n";
  auto c=webServer.client();if(c.fd()>=0)lwip_send(c.fd(),busy,sizeof(busy)-1,MSG_DONTWAIT);
}
static bool jsonCanQueue115(){
  if(ESP.getFreeHeap()<20000||ESP.getMaxAllocHeap()<10000)return false;
  for(auto &t:uiTransfers282)if(!t.active)return true;return false;
}
// Retain the socket and the immutable JSON snapshot, never call a blocking writer.
static void jsonQueue115(String payload,int code){
  UiTransfer282* slot=nullptr;for(auto &t:uiTransfers282)if(!t.active){slot=&t;break;}
  if(!slot||!payload.length()||payload.length()>16384||payload[payload.length()-1]!='}'){jsonBusyReply115();return;}
  slot->client=webServer.client();if(slot->client.fd()<0)return;
  const char* reason=code==200?"OK":code==202?"Accepted":code==400?"Bad Request":code==409?"Conflict":code==503?"Service Unavailable":"Error";
  int n=snprintf(slot->header,sizeof(slot->header),"HTTP/1.1 %d %s\r\nConnection: close\r\nCache-Control: no-store\r\nContent-Type: application/json; charset=utf-8\r\nContent-Length: %lu\r\n\r\n",code,reason,(unsigned long)payload.length());
  if(n<=0||size_t(n)>=sizeof(slot->header)){slot->client=WiFiClient();return;}
  slot->payload=std::move(payload);slot->bodyLen=slot->payload.length();slot->headerLen=size_t(n);slot->json=true;slot->cached=false;slot->cursor.begin(millis());slot->active=true;++jsonQueued115;
}
static void jsonStatus115(bool diagnostics){
  if(!jsonCanQueue115()){jsonBusyReply115();return;}
  const uint32_t started=millis();String body=diagnostics?buildDiagnosticsJson():buildStatusJson();
  uint32_t elapsed=millis()-started;if(elapsed>jsonBuildMax115)jsonBuildMax115=elapsed;
  jsonQueue115(std::move(body),200);
}
static void uiBegin282(){
  if(!acceptsGzip122()){sendSetup122();return;}
  UiTransfer282* slot=nullptr;
  for(auto &t:uiTransfers282)if(!t.active){slot=&t;break;}
  if(!slot){
    ++uiBusyResponses;
    // Do not invoke the synchronous writer even for overload replies.
    static const char busy[]="HTTP/1.1 503 Service Unavailable\r\nConnection: close\r\nCache-Control: no-store\r\nRetry-After: 2\r\nContent-Length: 0\r\n\r\n";
    auto c=webServer.client();
    if(c.fd()>=0)lwip_send(c.fd(),busy,sizeof(busy)-1,MSG_DONTWAIT);
    return;
  }
  slot->client=webServer.client();
  if(slot->client.fd()<0)return;
  slot->json=false;
  slot->cached=webServer.header("If-None-Match")==DISTILLER_WEB_ETAG;
  slot->bodyLen=!slot->cached?sizeof(DISTILLER_PRO_WEB_PAGE_GZIP):0;
  int n;
  if(slot->cached){
    n=snprintf(slot->header,sizeof(slot->header),"HTTP/1.1 304 Not Modified\r\nConnection: close\r\nCache-Control: no-store, max-age=0, must-revalidate\r\nVary: Accept-Encoding\r\nETag: %s\r\nX-Web-UI-Version: V1.1.36\r\n\r\n",DISTILLER_WEB_ETAG);
  }else{
    n=snprintf(slot->header,sizeof(slot->header),"HTTP/1.1 200 OK\r\nConnection: close\r\nCache-Control: no-store, max-age=0, must-revalidate\r\nVary: Accept-Encoding\r\nETag: %s\r\nX-Web-UI-Version: V1.1.36\r\nX-Web-UI-Variant: gzip-only\r\nContent-Type: text/html; charset=utf-8\r\nContent-Encoding: gzip\r\nContent-Length: %lu\r\n\r\n",DISTILLER_WEB_ETAG,(unsigned long)slot->bodyLen);
  }
  if(n<=0||size_t(n)>=sizeof(slot->header)){slot->client=WiFiClient();return;}
  slot->headerLen=size_t(n);slot->cursor.begin(millis());slot->active=true;
}
static uint32_t uiPump282(){
  const uint32_t start=millis();
  for(auto &t:uiTransfers282){
    if(!t.active)continue;
    const int fd=t.client.fd();
    int result=fd<0?-1:t.cursor.tick(start,reinterpret_cast<const uint8_t*>(t.header),t.headerLen,t.json?reinterpret_cast<const uint8_t*>(t.payload.c_str()):DISTILLER_PRO_WEB_PAGE_GZIP,t.bodyLen,[fd](const uint8_t* data,size_t n)->int{
      const int sent=lwip_send(fd,data,n,MSG_DONTWAIT);
      if(sent<0&&(errno==EAGAIN||errno==EWOULDBLOCK||errno==EINTR||errno==ENOBUFS||errno==ENOMEM))return 0;
      return sent;
    });
    if(result==0)continue;
    if(t.json){if(result<0)++jsonAborted115;}
    else if(result<0)++uiAbortedResponses;
    else if(t.cached)++uiCachedResponses;
    else if(t.bodyLen){++uiFullResponses;uiLastSendMs=millis()-t.cursor.started;if(uiLastSendMs>uiMaxSendMs)uiMaxSendMs=uiLastSendMs;}
    // Release our copy only; the TCP stack finishes queued bytes normally.
    t.client=WiFiClient();t.payload=String();t.active=false;t.json=false;
  }
  const uint32_t elapsed=millis()-start;
  if(elapsed>uiMaxPumpMs)uiMaxPumpMs=elapsed;
  return elapsed;
}


static const char DISTILLER_PRO_MANIFEST[] PROGMEM = R"json(
{"name":"DISTILLER PRO","short_name":"DISTILLER","start_url":"/","display":"standalone","background_color":"#101a22","theme_color":"#101a22","description":"Локальный мониторинг температур ESP32-C3"}
)json";
// Переход с PWA на обычную веб-панель: выключаем старый Service Worker,
// удаляем ранее закешированные страницы. Новые клиенты SW не устанавливают.
static const char DISTILLER_PRO_SW[] PROGMEM = R"js(
self.addEventListener('install', e => e.waitUntil(self.skipWaiting()));
self.addEventListener('activate', e => e.waitUntil((async () => {
  try {
    const keys = await caches.keys();
    await Promise.all(keys.filter(k => k.startsWith('distiller-pro-')).map(k => caches.delete(k)));
  } catch (_) {}
  await self.clients.claim();
  await self.registration.unregister();
})()));
)js";

static void radioReport(const char* label);
#include "ha_mqtt.h"
#include "appearance257.h"
#include "reliability.h"
#include "smart256.h"

static bool scheduleTftRestart(){
  if(!maintenanceAllowed()||apPendingAction||eepromBatch||otaSeen||currentTopAlertState()==2||batteryCritical()){
    drawScreenFooter("Занято или есть авария");return false;
  }
  if(!persistEeprom()||!syncWifiMirrorFromEeprom()||
     (historyMounted&&((historyCount&&!historySave())||!archiveSave256()))){
    drawScreenFooter("Ошибка записи. Отмена");return false;
  }
  bootTraceStage=0;otaRebootAt=(millis()+500UL)|1UL;
  return true;
}

// Inspect the driver, not just the application AP flag. No credentials printed.
static void radioReport(const char* label){
  wifi_mode_t mode=WIFI_MODE_NULL; wifi_config_t conf={};
  uint8_t channel=0; wifi_second_chan_t secondary=WIFI_SECOND_CHAN_NONE;
  int8_t power=0;
  esp_err_t m=esp_wifi_get_mode(&mode), c=esp_wifi_get_config(WIFI_IF_AP,&conf);
  esp_err_t ch=esp_wifi_get_channel(&channel,&secondary), tx=esp_wifi_get_max_tx_power(&power);
  Serial.printf("RADIO %s: mode=%d(%d) cfg=%d SSID=%.*s hidden=%u channel=%u(%d) TX=%.2f dBm(%d) APIP=%s clients=%u STA=%d configured=%d heap=%lu\n",label,(int)mode,(int)m,(int)c,32,(const char*)conf.ap.ssid,(unsigned)conf.ap.ssid_hidden,(unsigned)channel,(int)ch,power/4.0,(int)tx,WiFi.softAPIP().toString().c_str(),(unsigned)WiFi.softAPgetStationNum(),(int)WiFi.status(),(int)wifiStaConfigured,(unsigned long)ESP.getFreeHeap());
}
static void radioPower(){
  bool ok=WiFi.setTxPower(WIFI_POWER_8_5dBm);
  Serial.printf("RADIO TX limit 8.5 dBm: %s\n",ok?"OK":"FAILED");
}
// First radio start uses the minimal sketch proven on the user's board.
static bool startBootRadio(){
  WiFi.persistent(false);
  WiFi.mode(WIFI_OFF);
  delay(200);
  if(!WiFi.mode(WIFI_AP)){Serial.println("BOOT AP mode FAILED");return false;}
  WiFi.setSleep(false);
  radioPower();
  bool ok=WiFi.softAP("THERMO-CONTROL",nullptr,1,false,4);
  const IPAddress ip(192,168,4,1),mask(255,255,255,0);
  if(ok && WiFi.softAPIP()!=ip)ok=WiFi.softAPConfig(ip,ip,mask);
  radioPower();
  radioReport("initial AP");
  Serial.printf("BOOT AP: %s; IP: %s\n",ok?"OK":"ERROR",WiFi.softAPIP().toString().c_str());
  return ok;
}

// Recovery is deliberately isolated from all normal TFT/sensor/EEPROM handlers.
// It exposes only health, app OTA and an explicit retry of normal startup.
static void startRecoveryServer(uint32_t stage){
  recoveryOnly=true; recoveryStage=stage;

  cfg.processMode=0;
  const char* headers[]={"X-OTA-Request","X-OTA-Size","X-OTA-Older","Origin","Sec-Fetch-Site"};
  webServer.collectHeaders(headers,sizeof(headers)/sizeof(headers[0]));
  webServer.on("/",HTTP_GET,[](){ snprintf(loopCurrentHttpUri,sizeof(loopCurrentHttpUri),"%s","/");
    String html=F(R"REC(<!doctype html><html lang="ru"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>DISTILLER PRO Recovery</title><style>body{background:#101820;color:#eee;font:16px system-ui;margin:24px;max-width:560px}button,input{font:inherit;margin:10px 0;max-width:100%}button{padding:12px;background:#17685e;color:white;border:0;border-radius:8px}pre{white-space:pre-wrap}progress{width:100%}</style><h2>DISTILLER PRO · Восстановление</h2><p>Обычный запуск не завершён. Датчики и управление процессом не работают. Отключите нагрев, подключите стабильное USB-питание. Для начала установки удерживайте кнопку энкодера до появления прогресса.</p><p id="status"></p><input id="file" type="file" accept=".bin"><br><button id="upload">Установить прошивку</button><progress id="progress" max="100" value="0"></progress><pre id="msg"></pre><button id="retry">Повторить обычный запуск</button><script>const $=id=>document.getElementById(id);fetch('/health').then(r=>r.text()).then(t=>$('status').textContent=t);$('upload').onclick=()=>{const f=$('file').files[0];if(!f||!confirm('Оборудование отключено? Удерживайте кнопку энкодера и начните установку.'))return;const x=new XMLHttpRequest();x.open('POST','/api/ota');x.setRequestHeader('X-OTA-Request','1');x.setRequestHeader('X-OTA-Size',String(f.size));x.setRequestHeader('X-OTA-Older','1');x.upload.onprogress=e=>{if(e.lengthComputable)$('progress').value=100*e.loaded/e.total};x.onload=()=>{$('msg').textContent=x.responseText;$('upload').disabled=false};x.onerror=()=>{$('msg').textContent='Ошибка связи';$('upload').disabled=false};const d=new FormData();d.append('firmware',f);$('upload').disabled=true;x.send(d)};$('retry').onclick=async()=>{if(confirm('Повторить обычный запуск?')){await fetch('/recovery/retry',{method:'POST',headers:{'X-OTA-Request':'1'}});$('msg').textContent='Перезапуск'}};</script></html>)REC");
    webServer.send(200,"text/html; charset=utf-8",html);
  });
  webServer.on("/health",HTTP_GET,[](){ snprintf(loopCurrentHttpUri,sizeof(loopCurrentHttpUri),"%s","/health");
    String msg="Recovery; boot stage=";msg+=String(recoveryStage);msg+="; heap=";msg+=String(ESP.getFreeHeap());
    webServer.send(200,"text/plain; charset=utf-8",msg);
  });
  webServer.on("/recovery/retry",HTTP_POST,[](){ snprintf(loopCurrentHttpUri,sizeof(loopCurrentHttpUri),"%s","/recovery/retry");
    if(!sameOrigin117()||webServer.header("X-OTA-Request")!="1"||otaStarted||otaRebootAt){webServer.send(409,"text/plain","Busy");return;}
    bootTraceStage=0;webServer.send(200,"text/plain","Restart");otaRebootAt=millis()+500;
  });

  webServer.begin();webServerStarted=true;
  recoveryRetryAt=millis();
  Serial.printf("RECOVERY: previous stage %lu; connect THERMO-CONTROL; /health\n",(unsigned long)stage);
}

// Keep a working AP even when no router or peripherals are available.
static bool bringUpAP() {
  const bool needSta=wifiStaConfigured || wifiTrial || homeWifiConnectedNow();
  bool modeOk=WiFi.mode(needSta ? WIFI_AP_STA : WIFI_AP);
  Serial.printf("AP mode: %s (%d)\n",modeOk?"OK":"FAILED",(int)WiFi.getMode());
  if(!modeOk)return false;
  WiFi.setSleep(false);
  radioPower();
  const IPAddress ip(192,168,4,1), mask(255,255,255,0);
  bool ok=WiFi.softAP(wifiApSsid,wifiApPassword[0]?wifiApPassword:nullptr,1,false,4);
  if(!ok){
    char rescue[33];snprintf(rescue,sizeof(rescue),"THERMO-RECOVERY-%04lX",(unsigned long)(chipId32()&0xffff));
    ok=WiFi.softAP(rescue,wifiApPassword[0]?wifiApPassword:nullptr,1,false,4);
  }
  if(ok){
    bool ipOk=WiFi.softAPIP()==ip || WiFi.softAPConfig(ip,ip,mask);
    Serial.printf("AP IP config: %s\n",ipOk?"OK":"FAILED");
    ok=ipOk;
  }
  radioPower();
  radioReport("AP configured");
  Serial.printf("AP start: %s; SSID: %s; IP: %s\n",ok?"OK":"FAILED",WiFi.softAPSSID().c_str(),WiFi.softAPIP().toString().c_str());
  return ok;
}

void startAccessPoint() {
  // Поднимаем SoftAP первым и не сканируем эфир до запуска HTTP-сервера.
  // При наличии сохранённых STA-параметров подключаем STA уже после старта AP.
  // The driver is already up in AP mode. Application EEPROM is the only
  // source of STA credentials. Do not enter STA solely to erase SDK settings.
  WiFi.persistent(false);
  homeNetworkFound=false;
  const bool sameBootAP=wifiAPEnabled && !wifiApPassword[0] &&
      strcmp(wifiApSsid,"THERMO-CONTROL")==0;
  if(sameBootAP){
    if(wifiStaConfigured && !WiFi.mode(WIFI_AP_STA)) Serial.println("AP+STA mode FAILED; AP retry enabled");
    wifiAPEnabled=(WiFi.getMode() & WIFI_AP) && WiFi.softAPIP()!=IPAddress(0,0,0,0);
  }else wifiAPEnabled=bringUpAP();
  if(wifiStaConfigured) WiFi.setAutoReconnect(true);
  radioPower();
  radioReport("network settings applied");
  apAttemptAt=millis();
  if (!webServerStarted) {
    // HTTP-сервер запускается независимо от результата softAP():
    // при доступном STA интерфейс также должен принимать подключения.
    WiFi.setSleep(false);
    // Только заголовки для сжатия и совместимости веб-запросов, без HTTP Basic.
    const char* headers[] = {"Accept-Encoding", "If-None-Match", "X-Requested-With", "X-Thermo-Key", "X-OTA-Request", "X-OTA-Size", "X-OTA-SHA256", "X-OTA-Version", "X-OTA-Older","Origin","Sec-Fetch-Site"};
    webServer.collectHeaders(headers,sizeof(headers)/sizeof(headers[0]));
    webServer.on("/", HTTP_GET, []() {
      snprintf(loopCurrentHttpUri,sizeof(loopCurrentHttpUri),"%s","/");
      if(!wifiStaConfigured || (wifiAPEnabled && !homeWifiConnectedNow())) {sendSetup122();return;}
      uiBegin282();
    });
    webServer.on("/setup", HTTP_GET, [](){sendSetup122();});
    webServer.on("/panel", HTTP_GET, [](){uiBegin282();});
    // Версия, одинаковая для обычной и GZIP-страницы. Можно проверить без кэша браузера.
    webServer.on("/api/web-version", HTTP_GET, []() { snprintf(loopCurrentHttpUri,sizeof(loopCurrentHttpUri),"%s","/api/web-version");
      webServer.sendHeader("Cache-Control", "no-store, max-age=0");
      webServer.send_P(200, PSTR("application/json; charset=utf-8"), DISTILLER_WEB_BUILD_INFO);
    });
    webServer.on("/api/firmware", HTTP_GET, []() { snprintf(loopCurrentHttpUri,sizeof(loopCurrentHttpUri),"%s","/api/firmware");
      String json = "{";
      json += "\"version\":\""; json += DISTILLER_FIRMWARE_VERSION; json += "\",";
      json += "\"model\":\""; json += DISTILLER_DEVICE_MODEL; json += "\",";
      json += "\"flashBytes\":"; json += String(ESP.getFlashChipSize()); json += ",";
      json += "\"sketchBytes\":"; json += String(ESP.getSketchSize()); json += ",";
      json += "\"freeSketchBytes\":"; json += String(ESP.getFreeSketchSpace());
      json += "}";
      webServer.sendHeader("Cache-Control", "no-store");
      webServer.send(200, "application/json; charset=utf-8", json);
    });
  

    webServer.on("/manifest.json", HTTP_GET, []() { snprintf(loopCurrentHttpUri,sizeof(loopCurrentHttpUri),"%s","/manifest.json");
      webServer.sendHeader("Cache-Control", "no-cache");
      webServer.send_P(200, PSTR("application/manifest+json"), DISTILLER_PRO_MANIFEST);
    });
    webServer.on("/sw.js", HTTP_GET, []() { snprintf(loopCurrentHttpUri,sizeof(loopCurrentHttpUri),"%s","/sw.js");
      webServer.sendHeader("Cache-Control", "no-cache");
      webServer.sendHeader("Service-Worker-Allowed", "/");
      webServer.send_P(200, PSTR("application/javascript; charset=utf-8"), DISTILLER_PRO_SW);
    });
    webServer.on("/health", HTTP_GET, []() { snprintf(loopCurrentHttpUri,sizeof(loopCurrentHttpUri),"%s","/health");
      webServer.sendHeader("Cache-Control","no-store");
      String body = "DISTILLER PRO OK\nAP=" + WiFi.softAPIP().toString();
      body += "\nSTA=";
      body += homeWifiConnectedNow() ? WiFi.localIP().toString() : String("DISCONNECTED");
      webServer.send(200, "text/plain; charset=utf-8", body);
    });
    haRoutes();
    reliabilityRoutes();
    appearanceRoutes257();
    webServer.on("/api/update-interval",HTTP_POST,[](){snprintf(loopCurrentHttpUri,sizeof(loopCurrentHttpUri),"%s","/api/update-interval");if(!requireUiRequest())return;String v=webServer.arg("interval");if(v!="1000"&&v!="2000"&&v!="5000"&&v!="10000"){webServer.send(400,"application/json","{\"ok\":false}");return;}uint32_t failures=settingsWriteFailures;const uint16_t old=webUpdateIntervalMs;webUpdateIntervalMs=(uint16_t)v.toInt();saveApPrefs();if(settingsWriteFailures!=failures){webUpdateIntervalMs=old;saveApPrefs();storageReply118();return;}webServer.send(200,"application/json","{\"ok\":true}");});
    webServer.on("/api/status", HTTP_GET, []() { snprintf(loopCurrentHttpUri,sizeof(loopCurrentHttpUri),"%s","/api/status"); jsonStatus115(false); });
    webServer.on("/api/battery", HTTP_GET, []() { if(onlineOtaBusy){jsonBusyReply115();return;} snprintf(loopCurrentHttpUri,sizeof(loopCurrentHttpUri),"%s","/api/battery"); webServer.sendHeader("Cache-Control", "no-store"); webServer.send(200, "application/json; charset=utf-8", buildBatteryJson(true)); });
    webServer.on("/api/battery", HTTP_POST, [](){snprintf(loopCurrentHttpUri,sizeof(loopCurrentHttpUri),"%s","/api/battery");handleBatteryPost();});
    webServer.on("/api/settings", HTTP_GET, []() { snprintf(loopCurrentHttpUri,sizeof(loopCurrentHttpUri),"%s","/api/settings"); webServer.sendHeader("Cache-Control", "no-store"); webServer.send(200, "application/json; charset=utf-8", buildSettingsJson()); });
    webServer.on("/api/display/hardware", HTTP_GET, [](){
      webServer.sendHeader("Cache-Control","no-store");
      String j="{\"ok\":true,\"model\":";j+=String(tftHardwareSaved113.model);j+=",\"tab\":";j+=String(tftHardwareSaved113.tab);j+=",\"rotation\":";j+=String(tftHardwareSaved113.rotation);j+=",\"invert\":";j+=String(tftHardwareSaved113.invert);j+=",\"activeModel\":";j+=String(tftHardwareActive113.model);j+=",\"pending\":";j+=tftHardwarePack113(tftHardwareSaved113)!=tftHardwarePack113(tftHardwareActive113)?"true":"false";j+="}";webServer.send(200,"application/json",j);
    });
    webServer.on("/api/display/hardware", HTTP_POST, [](){
      if(!requireUiRequest())return;
      if(onlineOtaBusy||otaStarted||otaSeen||otaRebootAt||cfg.processMode!=0){webServer.send(409,"application/json","{\"ok\":false,\"error\":\"Остановите процесс или OTA\"}");return;}
      TftHardware113 next;const char* keys[]={"model","tab","rotation","invert"};uint8_t* fields[]={&next.model,&next.tab,&next.rotation,&next.invert};
      for(unsigned i=0;i<4;i++){String v=webServer.arg(keys[i]);if(v.length()!=1||v[0]<'0'||v[0]>'9'){webServer.send(400,"application/json","{\"ok\":false}");return;}*fields[i]=v[0]-'0';}
      if(!tftHardwareValid113(next)){webServer.send(400,"application/json","{\"ok\":false}");return;}
      if(!tftHardwareSave113(next)){webServer.send(500,"application/json","{\"ok\":false,\"error\":\"Ошибка NVS\"}");return;}
      webServer.send(200,"application/json","{\"ok\":true}");
    });
    webServer.on("/api/display", HTTP_GET, [](){ snprintf(loopCurrentHttpUri,sizeof(loopCurrentHttpUri),"%s","/api/display");webServer.sendHeader("Cache-Control","no-store");webServer.send(200,"application/json; charset=utf-8",buildDisplayJson());});
    webServer.on("/api/display", HTTP_POST, [](){ snprintf(loopCurrentHttpUri,sizeof(loopCurrentHttpUri),"%s","/api/display"); handleDisplayPost(); });
    webServer.on("/api/display/power", HTTP_POST, [](){ snprintf(loopCurrentHttpUri,sizeof(loopCurrentHttpUri),"%s","/api/display/power");
      if(!requireUiRequest())return;
      if(cydCal.active||otaStarted||otaRebootAt){webServer.send(409,"application/json","{\"ok\":false}");return;}
      String action=webServer.arg("action");
      if(action=="wake"){lastUiActivity=millis();screenAutoDim=false;menuGoMain();}
      else if(action=="blank"){
        if(currentTopAlertState()!=0||batteryCritical()){webServer.send(409,"application/json","{\"ok\":false}");return;}
        menuGoMain();tft.fillScreen(0x0000);screenBlanked=true;
      }else{webServer.send(400,"application/json","{\"ok\":false}");return;}
      webServer.send(200,"application/json","{\"ok\":true}");
    });
    webServer.on("/api/sensors/assign", HTTP_POST, [](){ snprintf(loopCurrentHttpUri,sizeof(loopCurrentHttpUri),"%s","/api/sensors/assign"); handleSensorAssignPost(); });
    webServer.on("/api/sensors/list", HTTP_GET, [](){ snprintf(loopCurrentHttpUri,sizeof(loopCurrentHttpUri),"%s","/api/sensors/list");
      String j="{\"scanning\":";j+=sensorScanRequested?"true":"false";j+=",\"roms\":[";
      for(uint8_t i=0;i<busRomCount;i++){if(i)j+=',';j+='"';j+=addressToString(busRoms[i]);j+='"';}j+="]}";
      webServer.sendHeader("Cache-Control","no-store");webServer.send(200,"application/json",j);
    });
    webServer.on("/api/settings", HTTP_POST, [](){ snprintf(loopCurrentHttpUri,sizeof(loopCurrentHttpUri),"%s","/api/settings"); handleSettingsPost(); });
    webServer.on("/api/process/mode", HTTP_POST, [](){ snprintf(loopCurrentHttpUri,sizeof(loopCurrentHttpUri),"%s","/api/process/mode"); handleQuickModePost(); });
    webServer.on("/api/process/timer/reset", HTTP_POST, [](){
      snprintf(loopCurrentHttpUri,sizeof(loopCurrentHttpUri),"%s","/api/process/timer/reset");
      if(!requireUiRequest())return;
      if(webServer.arg("confirm")!="RESET_TIMER"){webServer.send(400,"application/json","{\"ok\":false,\"error\":\"Требуется подтверждение\"}");return;}
      processElapsed=0;if(processTimerRunning)processStarted=millis();shownTimerSecond=0xFFFFFFFFUL;
      addWebEvent("Таймер сброшен с веб-панели",0);
      if(page==PAGE_MAIN&&!screenBlanked)drawMainTimer();
      webServer.send(200,"application/json","{\"ok\":true}");
    });
    webServer.on("/api/channel/thresholds", HTTP_POST, [](){ snprintf(loopCurrentHttpUri,sizeof(loopCurrentHttpUri),"%s","/api/channel/thresholds"); handleQuickThresholdPost(); });
    webServer.on("/api/personalization",HTTP_GET,[](){ snprintf(loopCurrentHttpUri,sizeof(loopCurrentHttpUri),"%s","/api/personalization");
      String j="{\"title\":\""+jsonEscape(customTitle)+"\",\"subtitle\":\""+jsonEscape(customSubtitle)+"\",\"build\":\""+jsonEscape(customBuild)+"\",\"version\":\""+jsonEscape(customVersion)+"\",\"theme\":"+String(webTheme)+"}";
      webServer.sendHeader("Cache-Control","no-store");webServer.send(200,"application/json; charset=utf-8",j);
    });
    webServer.on("/api/personalization",HTTP_POST,[](){ snprintf(loopCurrentHttpUri,sizeof(loopCurrentHttpUri),"%s","/api/personalization");
      if(!requireUiRequest())return;
      String title=webServer.arg("title"),sub=webServer.arg("subtitle"),build=webServer.arg("build"),theme=webServer.arg("theme"),version=webServer.hasArg("version")?webServer.arg("version"):String(customVersion);
      title.trim(); sub.trim();build.trim();version.trim();
      if(!title.length()||title.length()>48||sub.length()>64||build.length()>32||version.length()>24||theme.length()!=1||theme[0]<'0'||theme[0]>'7'){webServer.send(400,"application/json","{\"ok\":false}");return;}
      const uint8_t nextTheme=(uint8_t)theme.toInt();
      if(title==customTitle&&sub==customSubtitle&&build==customBuild&&version==customVersion&&nextTheme==webTheme){webServer.send(200,"application/json","{\"ok\":true}");return;}
      nvs_handle_t handle;esp_err_t result=nvs_open("dp25-ui",NVS_READWRITE,&handle);const char* area="NVS dp25-ui/open";
      if(result==ESP_OK){
        if(title!=customTitle){area="NVS title";result=storageString118(handle,"title",title.c_str());}
        if(result==ESP_OK&&sub!=customSubtitle){area="NVS subtitle";result=storageString118(handle,"subtitle",sub.c_str());}
        if(result==ESP_OK&&build!=customBuild){area="NVS build";result=storageString118(handle,"build",build.c_str());}
        if(result==ESP_OK&&version!=customVersion){area="NVS version";result=storageString118(handle,"version",version.c_str());}
        if(result==ESP_OK&&nextTheme!=webTheme){area="NVS theme";result=storageTheme118(handle,nextTheme);}
        nvs_close(handle);
      }
      loadPersonalization();titleChanged=true;++configEpoch; // reload actual persisted values even after partial success
      if(result!=ESP_OK){storageFailure118(area,result);storageReply118();return;}
      webServer.send(200,"application/json","{\"ok\":true}");
    });
    webServer.on("/api/dashboard", HTTP_GET, [](){ snprintf(loopCurrentHttpUri,sizeof(loopCurrentHttpUri),"%s","/api/dashboard"); handleDashboardPrefsGet(); });
    webServer.on("/api/dashboard", HTTP_POST, [](){ snprintf(loopCurrentHttpUri,sizeof(loopCurrentHttpUri),"%s","/api/dashboard"); handleDashboardPrefsPost(); });
    webServer.on("/api/history", HTTP_GET, []() { if(onlineOtaBusy){jsonBusyReply115();return;} snprintf(loopCurrentHttpUri,sizeof(loopCurrentHttpUri),"%s","/api/history"); webServer.sendHeader("Cache-Control", "no-store"); handleHistoryRequest(); });
    webServer.on("/api/events/clear", HTTP_POST, [](){
      snprintf(loopCurrentHttpUri,sizeof(loopCurrentHttpUri),"%s","/api/events/clear");
      if(!requireUiRequest())return;
      if(webServer.header("X-Requested-With")!="MoonshineMonitor"||webServer.arg("confirm")!="CLEAR_EVENTS"){webServer.send(400,"application/json","{\"ok\":false}");return;}
      if(onlineOtaBusy||otaStarted||otaRebootAt||wifiTrial||webWifiScanStarted||(historyMounted&&ESP.getFreeHeap()<28000)){webServer.send(409,"application/json","{\"ok\":false,\"error\":\"Устройство занято\"}");return;}
      const uint8_t oldHead=eventHead,oldCount=eventCount;const uint32_t oldRevision=eventRevision;
      eventHead=0;eventCount=0;++eventRevision;
      if(historyMounted&&!archiveSave256()){
        eventHead=oldHead;eventCount=oldCount;eventRevision=oldRevision;
        webServer.send(500,"application/json; charset=utf-8","{\"ok\":false,\"error\":\"Не удалось сохранить очистку во Flash\"}");return;
      }
      if(historyMounted)archiveLast256=millis();
      webServer.sendHeader("Cache-Control","no-store");
      webServer.send(200,"application/json",historyMounted?"{\"ok\":true,\"persistent\":true}":"{\"ok\":true,\"persistent\":false}");
    });
    webServer.on("/api/events", HTTP_GET, []() { if(onlineOtaBusy){jsonBusyReply115();return;} snprintf(loopCurrentHttpUri,sizeof(loopCurrentHttpUri),"%s","/api/events"); webServer.sendHeader("Cache-Control", "no-store"); handleEventsRequest(); });
    webServer.on("/api/processes", HTTP_GET, []() { if(onlineOtaBusy){jsonBusyReply115();return;} snprintf(loopCurrentHttpUri,sizeof(loopCurrentHttpUri),"%s","/api/processes"); webServer.sendHeader("Cache-Control", "no-store"); webServer.send(200, "application/json; charset=utf-8", buildProcessArchiveJson()); });
    webServer.on("/api/diagnostics", HTTP_GET, []() { if(onlineOtaBusy){jsonBusyReply115();return;} snprintf(loopCurrentHttpUri,sizeof(loopCurrentHttpUri),"%s","/api/diagnostics"); jsonStatus115(true); });
    webServer.on("/api/sensors/rescan", HTTP_POST, []() { snprintf(loopCurrentHttpUri,sizeof(loopCurrentHttpUri),"%s","/api/sensors/rescan");
      if (!requireUiRequest()) return;
      // Обновление ROM-адресов произойдёт в loop() после измерения.
      sensorScanRequested = true;
      webServer.send(200, "application/json; charset=utf-8", "{\"ok\":true,\"scheduled\":true}");
    });
    webServer.on("/api/wifi", HTTP_GET, []() { snprintf(loopCurrentHttpUri,sizeof(loopCurrentHttpUri),"%s","/api/wifi"); webServer.sendHeader("Cache-Control", "no-store"); webServer.send(200, "application/json; charset=utf-8", buildWifiJson()); });
    webServer.on("/api/wifi/scan", HTTP_GET, []() { snprintf(loopCurrentHttpUri,sizeof(loopCurrentHttpUri),"%s","/api/wifi/scan");
      webServer.sendHeader("Cache-Control", "no-store");
      if(onlineOtaWriting||wifiTrial){webServer.send(409,"application/json","{\"error\":\"Идёт подключение или запись прошивки\"}");return;}
      int n=WiFi.scanComplete();
      if(webServer.arg("start")=="1" && n!=-1){WiFi.mode(wifiAPEnabled ? WIFI_AP_STA : WIFI_STA);WiFi.scanDelete();n=WiFi.scanNetworks(true,true);webWifiScanStarted=true;webWifiScanStartMs=millis();}
      if(n==-1){webServer.send(200,"application/json","{\"scanning\":true}");return;}
      if(n<0){webWifiScanStarted=false;webServer.send(503,"application/json","{\"error\":\"Поиск не запущен или завершился ошибкой\"}");return;}
      String j="{\"scanning\":false,\"networks\":[";j.reserve(2400);
      bool first=true;int count=0;
      // Выбираем до 16 самых сильных уникальных имён без большого буфера.
      int chosen[16];
      while(count<16){int best=-1;for(int i=0;i<n;i++){
        if(!WiFi.SSID(i).length())continue;bool duplicate=false;
        for(int k=0;k<count;k++)if(WiFi.SSID(chosen[k])==WiFi.SSID(i)){duplicate=true;break;}
        if(!duplicate && (best<0 || WiFi.RSSI(i)>WiFi.RSSI(best)))best=i;
      }if(best<0)break;chosen[count++]=best;
      if(!first)j+=',';first=false;
      j+="{\"ssid\":\""+jsonEscape(WiFi.SSID(best).c_str())+"\",\"rssi\":"+String(WiFi.RSSI(best))+",\"secure\":"+(WiFi.encryptionType(best)!=WIFI_AUTH_OPEN?"true":"false")+"}";
      }
      j+="]}";WiFi.scanDelete();webWifiScanStarted=false;
      webServer.send(200,"application/json; charset=utf-8",j);
    });
    webServer.on("/api/wifi/connect", HTTP_POST, [](){ snprintf(loopCurrentHttpUri,sizeof(loopCurrentHttpUri),"%s","/api/wifi/connect"); handleWifiConnect(); });
    webServer.on("/api/ap/settings", HTTP_POST, [](){ snprintf(loopCurrentHttpUri,sizeof(loopCurrentHttpUri),"%s","/api/ap/settings"); handleApSettingsPost(); });
    webServer.on("/api/ap/toggle", HTTP_POST, [](){ snprintf(loopCurrentHttpUri,sizeof(loopCurrentHttpUri),"%s","/api/ap/toggle"); handleApToggle(); });
    tgRoutes();
    webServer.on("/api/settings/reset", HTTP_POST, [](){ snprintf(loopCurrentHttpUri,sizeof(loopCurrentHttpUri),"%s","/api/settings/reset"); handleSettingsReset(); });
    webServer.on("/api/compare", HTTP_GET, []() { snprintf(loopCurrentHttpUri,sizeof(loopCurrentHttpUri),"%s","/api/compare"); webServer.sendHeader("Cache-Control","no-store"); webServer.send(200,"application/json; charset=utf-8",buildRunCompareJson()); });
    webServer.on("/api/restart", HTTP_POST, []() {
      snprintf(loopCurrentHttpUri,sizeof(loopCurrentHttpUri),"%s","/api/restart");if(!requireUiRequest())return;
      if(!maintenanceAllowed()||apPendingAction||eepromBatch||page==PAGE_BATTERY||page==PAGE_DISPLAY||page==PAGE_DISPLAY_GROUP||page==PAGE_DISPLAY_CHOICE||page==PAGE_DISPLAY_TOUCH||cydCal.active){webServer.send(409,"application/json; charset=utf-8","{\"ok\":false,\"error\":\"Остановите процесс, завершите подключение Wi-Fi и выйдите из настроек TFT\"}");return;}
      if(!persistEeprom()){webServer.send(500,"application/json; charset=utf-8","{\"ok\":false,\"error\":\"Не удалось сохранить настройки. Перезапуск отменён\"}");return;}
      // Retry the Wi-Fi mirror from the saved EEPROM record before reboot.
      if(!syncWifiMirrorFromEeprom()){++settingsWriteFailures;webServer.send(500,"application/json; charset=utf-8","{\"ok\":false,\"error\":\"Не удалось проверить резервную запись Wi-Fi. Перезапуск отменён\"}");return;}
      if(historyMounted){if(historyCount && !historySave()){webServer.send(500,"application/json; charset=utf-8","{\"ok\":false,\"error\":\"Не удалось сохранить историю. Перезапуск отменён\"}");return;}if(!archiveSave256()){webServer.send(500,"application/json; charset=utf-8","{\"ok\":false,\"error\":\"Не удалось сохранить журнал. Перезапуск отменён\"}");return;}}
      webServer.send(200,"application/json","{\"ok\":true,\"saved\":true}");bootTraceStage=0;otaRebootAt=millis()+500UL;
    });
    webServer.onNotFound([]() { snprintf(loopCurrentHttpUri,sizeof(loopCurrentHttpUri),"%s","unmatched route");
      webServer.send(404, "text/plain; charset=utf-8", "DISTILLER PRO: страница не найдена. Откройте /");
    });
    webServer.begin();
    webServerStarted = true;
    Serial.println("HTTP listening on port 80; /health /setup /panel");
  }

  // STA запускаем после webServer.begin(): даже при ошибочном пароле
  // собственная точка доступа и веб-панель остаются доступны.
  if (wifiStaConfigured && homeSSID.length() > 0 && (WiFi.getMode() & WIFI_STA)) {
    WiFi.begin(homeSSID.c_str(), homePassword.c_str());
    wifiConnectStarted = millis();
    wifiNextRetryAt = wifiConnectStarted + 5000UL;
    wifiRetryExponent = 0;
  }
}

void stopAccessPoint() {
  // Выключаем только точку доступа. HTTP-сервер остаётся доступен
  // через домашний STA-интерфейс, если устройство подключено к роутеру.
  // Выключаем только SoftAP. Не меняем общий режим Wi-Fi и не рвём STA.
  if(!homeWifiConnectedNow() || wifiTrial) return;
  if(!WiFi.mode(WIFI_STA)) return;
  wifiAPEnabled = (WiFi.getMode() & WIFI_AP) != 0;
  apEmptyAt=0;
  if(!wifiAPEnabled) addWebEvent("Точка доступа выключена", 0);
}

bool ensureBackupAP() {
  if (wifiAPEnabled) return true;
  wifiAPEnabled=bringUpAP();
  if(wifiAPEnabled) addWebEvent("Резервная точка доступа включена",0);
  return wifiAPEnabled;
}
void maintainHomeWifi() {
  const uint32_t now=millis();
  const bool connected=homeWifiConnectedNow();
  wifiAPEnabled=(WiFi.getMode() & WIFI_AP) && WiFi.softAPIP()!=IPAddress(0,0,0,0);
  if(apPendingAction && now-apChangeAt>=350UL){
    const uint8_t action=apPendingAction;apPendingAction=0;
    if(action==1) applyApSettings(true);
    if(action==2 && connected && !wifiTrial && !webWifiScanStarted && WiFi.softAPgetStationNum()==0){apManual=false;apManualOff=true;stopAccessPoint();}
  }
  // Освобождаем результаты сканирования, если браузер ушёл.
  if(webWifiScanStarted && now-webWifiScanStartMs>30000UL && WiFi.scanComplete()!=-1) {WiFi.scanDelete();webWifiScanStarted=false;}
  if(wifiTrial) {
    apEmptyAt=0;
    if(!trialStarted) {
      if(now-trialAt<350UL) return;
      if(!ensureBackupAP()) {wifiTrial=false;wifiResult="ap_failed";trialPassword="";return;}
      if(!WiFi.mode(WIFI_AP_STA)) {wifiTrial=false;wifiResult="ap_failed";trialPassword="";return;}
      WiFi.setSleep(false);
      WiFi.setAutoReconnect(false);
      WiFi.disconnect(false);
      WiFi.begin(trialSSID.c_str(),trialPassword.c_str());
      trialStarted=true;trialAt=now;trialAttemptAt=now;trialAttempt=1;trialGoodAt=0;return;
    }
    if(connected && WiFi.SSID()==trialSSID && now-trialAttemptAt>=1000UL) {
      const IPAddress ip=WiFi.localIP();
      if(!trialGoodAt || trialGoodIp!=ip) {trialGoodAt=now;trialGoodIp=ip;}
      if(now-trialGoodAt>=WIFI_TRIAL_STABLE_MS) {
        if(!saveWifiCredentials(trialSSID,trialPassword)){
          wifiTrial=false;trialPassword="";wifiResult="storage_failed";
          WiFi.disconnect(false);WiFi.setAutoReconnect(wifiStaConfigured);
          if(wifiStaConfigured)connectHomeNetwork(false);
          addWebEvent("Wi-Fi: ошибка сохранения Flash",1);return;
        }
        homeSSID=trialSSID;homePassword=trialPassword;wifiStaConfigured=true;
        wifiTrial=false;trialPassword="";wifiResult="success";
        WiFi.setAutoReconnect(true);onlineAt=now;offlineAt=0;
        addWebEvent("Новая сеть Wi-Fi подключена и сохранена",0);return;
      }
    } else trialGoodAt=0;
    const bool attemptExpired=!trialGoodAt && now-trialAttemptAt>=WIFI_TRIAL_ATTEMPT_MS;
    if(now-trialAt>=WIFI_TRIAL_TOTAL_MS || (attemptExpired && trialAttempt>=WIFI_TRIAL_MAX_ATTEMPTS)) {
      wifiTrial=false;trialPassword="";wifiResult="failed";
      WiFi.disconnect(false);WiFi.setAutoReconnect(wifiStaConfigured);
      if(wifiStaConfigured) connectHomeNetwork(false);
      addWebEvent("Новая сеть недоступна: прежние настройки сохранены",1);
    } else if(attemptExpired) {
      // Retry only STA; keep the AP, HTTP server and original saved credentials.
      WiFi.disconnect(false);
      WiFi.begin(trialSSID.c_str(),trialPassword.c_str());
      ++trialAttempt;trialAttemptAt=now;trialGoodAt=0;trialGoodIp=IPAddress(0,0,0,0);
    }
    return;
  }
  if(connected) {
    wifiStaConnected=true;offlineAt=0;if(!onlineAt)onlineAt=now;
    wifiNextRetryAt=0;wifiRetryExponent=0;wifiConnectStarted=0;
    if(!wifiAPEnabled && apAutoStart && !apManualOff && !apManual && (!apAttemptAt || now-apAttemptAt>=5000UL)) {apAttemptAt=now;ensureBackupAP();}
    if(wifiAPEnabled && !apAutoStart && !webWifiScanStarted && WiFi.softAPgetStationNum()==0){
      if(!apEmptyAt)apEmptyAt=now;
      if(now-apEmptyAt>=60000UL && now-onlineAt>=60000UL)stopAccessPoint();
    }else apEmptyAt=0;
    return;
  }
  wifiStaConnected=false;onlineAt=0;apEmptyAt=0;apManualOff=false;if(!offlineAt)offlineAt=now;
  if(!wifiAPEnabled && (!wifiStaConfigured || now-offlineAt>=10000UL) && (!apAttemptAt || now-apAttemptAt>=5000UL)) {apAttemptAt=now;ensureBackupAP();}
  if(!wifiStaConfigured || !homeSSID.length() || WiFi.scanComplete()==-1) return;
  if(!(WiFi.getMode() & WIFI_STA) && !WiFi.mode(wifiAPEnabled?WIFI_AP_STA:WIFI_STA)) return;
  if(wifiConnectStarted && now-wifiConnectStarted<20000UL)return;
  if(!wifiNextRetryAt || (int32_t)(now-wifiNextRetryAt)>=0) {
    WiFi.begin(homeSSID.c_str(),homePassword.c_str());
    uint32_t wait=20000UL << (wifiRetryExponent>1?1:wifiRetryExponent);
    if(wifiRetryExponent<2)wifiRetryExponent++;
    wifiConnectStarted=now;wifiNextRetryAt=now+wait;
  }
}

void handleWebServer() {
  // Не привязываем обслуживание HTTP к состоянию SoftAP:
  // один и тот же сервер обслуживает AP- и STA-клиентов.
  // Раздельно измеряем HTTP и обслуживание Wi-Fi, чтобы найти источник паузы.
  const uint32_t httpStarted = millis();
  loopCurrentHttpUri[0]=0;
  if (webServerStarted) webServer.handleClient();
  if(otaRebootAt)return;
  // Pump only after WebServer has released its request; no wait for TCP.
  const uint32_t routeElapsed=millis()-httpStarted;
  const uint32_t pumpElapsed=uiPump282();
  if(pumpElapsed>25UL && pumpElapsed>routeElapsed)snprintf(loopCurrentHttpUri,sizeof(loopCurrentHttpUri),"%s","/ (stream)");
  const uint32_t httpElapsed = (uint32_t)(millis() - httpStarted);
  loopCurrentHttpMs = httpElapsed;
  // Не создаём String в каждом проходе loop — при простое это лишние аллокации.
  // URI актуализируем лишь для заметно медленных HTTP-операций.
  if (!loopCurrentHttpUri[0] && httpElapsed > 25UL) {
    snprintf(loopCurrentHttpUri,sizeof(loopCurrentHttpUri),"%s","client/headers (no route)");
  }
  if (httpElapsed > loopMaxHttpClientMs) {
    loopMaxHttpClientMs = httpElapsed;
    snprintf(loopMaxHttpUri,sizeof(loopMaxHttpUri),"%s",loopCurrentHttpUri);
  }

  const uint32_t wifiStarted = millis();
  maintainHomeWifi();
  const uint32_t wifiElapsed = (uint32_t)(millis() - wifiStarted);
  loopCurrentWifiMs = wifiElapsed;
  if (wifiElapsed > loopMaxWifiMaintainMs) {
    loopMaxWifiMaintainMs = wifiElapsed;
  }
}

// ============================================================
// SETUP / LOOP
// ============================================================
void setup() {
  healthCpuBegin();
#if ARDUINO_USB_CDC_ON_BOOT
  Serial.begin(115200);
#endif
  delay(1000); // Same USB/radio settling interval as the successful AP test.
  const esp_reset_reason_t reset=esp_reset_reason();
  const bool crash=reset==ESP_RST_PANIC||reset==ESP_RST_INT_WDT||reset==ESP_RST_TASK_WDT||reset==ESP_RST_WDT;
  const uint32_t previousStage=(bootTraceMagic==BOOT_TRACE_MAGIC)?bootTraceStage:0;previousStage117=previousStage;resetCode117=(uint8_t)reset;recordBoot117(resetCode117,previousStage);
  Serial.printf("DISTILLER PRO V1.1.36 boot; reset=%d; previous stage=%lu\n",(int)reset,(unsigned long)previousStage);
  bootStage(1,"AP only");
  const bool radioOnly=reset==ESP_RST_SW && radioTestRequest==RADIO_TEST_MAGIC;
  radioTestRequest=0;
  wifiAPEnabled=startBootRadio();
  if(radioOnly){startRecoveryServer(0);Serial.println("RADIO ONLY: peripheral and EEPROM bypassed; send N to restart normally");return;}
  if(crash && previousStage){startRecoveryServer(previousStage);return;}
  bootStage(2,"EEPROM settings");
  loadSettings();
  if(!settingsStorageReady){startRecoveryServer(2);return;}
  settingsRevision ^= (esp_random() ^ micros() ^ chipId32());
  if (!settingsRevision) settingsRevision = 1;
  configEpoch=settingsRevision;
  loadPersonalization();
  haLoad();
  historyInit();
  eventBoot=esp_random(); if(!eventBoot)eventBoot=1; batteryRevision=eventBoot; archiveInit256();
  loadNetworkSettings();
  tgLoad();
  loadApPrefs();
  if(!finishEepromBatch())Serial.println("Startup settings commit failed; stored data preserved where possible");else wifiPrimaryPending124=false;
  bootStage(3,"HTTP and saved network");
  startAccessPoint();
  bootStage(4,"Telegram worker");
  // Telegram worker starts on demand, after network/time are ready.
  bootStage(5,"SPI and ADC");
  SPI.begin(TFT_SCK, 12, TFT_MOSI, TFT_CS);
  analogReadResolution(12);
  analogSetPinAttenuation(BATTERY_ADC_PIN, ADC_11db);
  bootStage(6,"TFT init");
  tftHardwareLoad113(); tftHardwareActive113.model=0; tftHardwareActive113.invert=0;
  if(tftHardwareActive113.model==1){
    const uint8_t tabs[]={INITR_BLACKTAB,INITR_REDTAB,INITR_GREENTAB};
    tftSmall113.initR(tabs[tftHardwareActive113.tab]);
    tftSmall113.setRotation(tftHardwareActive113.rotation);
    tftSmall113.invertDisplay(tftHardwareActive113.invert!=0);
    activeTft113=&tftCompact113;
    tftSmall113.setTextWrap(false);compactFont113.begin(tftSmall113);compactFont113.setFontDirection(0);
  }else{
    tftWide113.init(240,320,SPI_MODE3);
    tftWide113.setRotation(tftHardwareActive113.rotation);
    tftWide113.invertDisplay(tftHardwareActive113.invert!=0);
    tftWide113.fillScreen(0);
    activeTft113=&tftWide113;
  }
  tft.setTextWrap(false);
  tft.setTextSize(1);
  u8g2.begin(tft);
  u8g2.setFontMode(1);
  u8g2.setFontDirection(0);
  applyDisplayFont();
  bootStage(7,"OneWire init");
  pinMode(ONE_WIRE_PIN,INPUT_PULLUP);
  sensors.begin();
  sensors.setResolution(12);
  sensors.setWaitForConversion(false);
  scanSensors();
  for(uint8_t c=0;c<3;c++)sensorGraceUntil[c]=millis()+5000UL;
  addWebEvent("Контроллер запущен",0);
  tgEnqueue(5,255,"Контроллер запущен");
  bootStage(8,"Touch init");
  pinMode(21,OUTPUT); digitalWrite(21,HIGH); touchBus.begin(25,39,32,33); panel.begin(touchBus); panel.setRotation(1);
  lastUiActivity=millis();
  bootStage(9,"First TFT draw");
  drawMainStatic();
  updateMainDisplay();
  cydSignals.begin();
  cydCal.begin();
  bootStage(10,"Setup complete; web server ready");
  bootStableAt=millis();
  radioReport("setup complete");
  radioReportAt=millis();
}

void loop() {
  healthCpuSample();
  if(recoveryOnly){
    if(otaRebootAt){if((int32_t)(millis()-otaRebootAt)>=0){bootTraceStage=0;ESP.restart();}delay(1);return;}
    webServer.handleClient();
    if(!otaRebootAt && !otaStarted && !otaSeen && millis()-recoveryRetryAt>=5000UL){
      recoveryRetryAt=millis();
      if(!wifiAPEnabled || !(WiFi.getMode()&WIFI_AP)) wifiAPEnabled=startBootRadio();
    }
#if ARDUINO_USB_CDC_ON_BOOT
    if(Serial.available() && Serial.read()=='N'){bootTraceStage=0;ESP.restart();}
#endif
    delay(2);return;
  }
  if(bootTraceStage==10 && millis()-bootStableAt>=30000UL){
#if defined(CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE) && CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE
    static uint8_t verifyAttempts117=0;static uint32_t verifyAt117=0;
    if(verifyAttempts117<3&&(!verifyAt117||millis()-verifyAt117>=5000UL)){
      verifyAt117=millis();++verifyAttempts117;esp_ota_img_states_t state;
      const esp_err_t readState=esp_ota_get_state_partition(esp_ota_get_running_partition(),&state);
      if(readState==ESP_OK&&state==ESP_OTA_IMG_PENDING_VERIFY){
        rollbackState117=1;esp_err_t e=esp_ota_mark_app_valid_cancel_rollback();
        if(e==ESP_OK){rollbackState117=2;bootTraceStage=0;addWebEvent("OTA: запуск новой прошивки подтверждён",0);}
        else if(verifyAttempts117>=3){rollbackState117=3;addWebEvent("OTA: не удалось подтвердить запуск (3 попытки)",1);}
      }else if(readState==ESP_OK||readState==ESP_ERR_NOT_FOUND){rollbackState117=4;bootTraceStage=0;}
      else if(verifyAttempts117>=3){rollbackState117=3;addWebEvent("OTA: ошибка чтения статуса загрузчика",1);}
    }
#else
    bootTraceStage=0; // Bootloader rollback is not enabled; do not claim confirmation.
#endif
    if(bootTraceStage==0)Serial.println("BOOT stable");
  }
  if(otaRebootAt){if((int32_t)(millis()-otaRebootAt)>=0)ESP.restart();delay(1);return;}
  // Incomplete HTTP multipart must never leave Update running into next request.
  if(radioReportCount<3 && millis()-radioReportAt>=10000UL){radioReportAt=millis();++radioReportCount;radioReport("running");}
  updateLoopHealth();
  uint32_t sectionStarted = millis();
  uint32_t freeHeapNow = ESP.getFreeHeap();
  if (freeHeapNow < minFreeHeap) minFreeHeap = freeHeapNow;
  trackSectionMax(loopMaxOtherMs, sectionStarted);

  // Обслуживаем HTTP в начале каждого прохода loop(), до датчиков и меню.
  sectionStarted = millis();
  handleWebServer();
  if(otaRebootAt)return;
  trackSectionMax(loopMaxWebMs, sectionStarted);
  yield();

  sectionStarted = millis();
  updateButton();
  updateSensors();

  if(!onlineOtaWriting&&!otaStarted)batteryTask();
  static uint32_t lastBatteryPageSample=0;
  if(!onlineOtaBusy&&page==PAGE_BATTERY&&!screenBlanked&&lastBatteryPageSample!=batterySampleSeq){
    lastBatteryPageSample=batterySampleSeq;MenuRenderScope _menuPaint;
    tft.fillRect(10,39,300,21,uiBg());char summary[64];batterySummary(summary,sizeof(summary));uiLabel(12,56,296,summary,uiText(),uiBg());
  }
  uint32_t currentSensorMs=(uint32_t)(millis()-sectionStarted);
  trackSectionMax(loopMaxSensorMs, sectionStarted);

  sectionStarted = millis();
  sampleWebTelemetry();
  if(!onlineOtaBusy)smartTick256();
  if(!onlineOtaBusy)haPause116.store(otaStarted||otaSeen||otaRebootAt);
  ram117.tick(millis(),ESP.getFreeHeap(),ESP.getMaxAllocHeap());
  haTick();
  uint32_t currentTelemetryMs=(uint32_t)(millis()-sectionStarted);
  if(currentTelemetryMs>loopMaxTelemetryMs)loopMaxTelemetryMs=currentTelemetryMs;
  const uint32_t flashStarted=millis();
  historyTick();
  archiveTick256();
  const uint32_t currentFlashMs=millis()-flashStarted;
  if(currentFlashMs>loopMaxFlashMs)loopMaxFlashMs=currentFlashMs;

  sectionStarted = millis();
  menuRenderElapsedMs=0;measuringMenuRender=true;
  if(!onlineOtaBusy && !cydCal.active){
    if(!screenBlanked&&(buttonClick||buttonHold||touchDelta))cydSignals.press();
    handleMenu();
  }
  cydSignals.tick();
  measuringMenuRender=false;
  if (page != PAGE_MODE) updateProcessTimer();
  uint32_t currentMenuMs=(uint32_t)(millis()-sectionStarted);
  trackSectionMax(loopMaxMenuMs, sectionStarted);
  if(menuRenderElapsedMs>currentMenuMs)menuRenderElapsedMs=currentMenuMs;
  if(menuRenderElapsedMs>loopMaxMenuRenderMs)loopMaxMenuRenderMs=menuRenderElapsedMs;
  uint32_t menuLogicMs=currentMenuMs-menuRenderElapsedMs;
  if(menuLogicMs>loopMaxMenuLogicMs)loopMaxMenuLogicMs=menuLogicMs;

  sectionStarted = millis();
  static bool maintenanceDrawn121=false;
  static char maintenanceLabel121[40]={};
  if(!onlineOtaBusy && !cydCal.active){
  if(maintenanceDrawn121){maintenanceDrawn121=false;maintenanceLabel121[0]=0;if(page==PAGE_MAIN&&!screenBlanked){drawMainStatus();drawMainTimer();}}
  // Keep the channel status on the open list in sync with the alarm header.
  if(page==PAGE_SUBMENU&&menuPosition==1&&!screenBlanked&&deferredPaint==PAINT_NONE){
    static uint32_t lastMenuCheck=0;
    static uint8_t previous[3]={255,255,255};
    if(millis()-lastMenuCheck>=500UL){
      lastMenuCheck=millis();
      for(uint8_t i=0;i<3;i++){
        uint8_t state=channelUiState(i);
        if(previous[i]!=state){previous[i]=state;drawSubmenuRow(i,i==submenuPosition);}
      }
    }
  }
  if(menuScanPending&&!sensorScanRequested){
    menuScanPending=false;
    if(page==PAGE_SUBMENU&&menuPosition==1)drawSubmenuRow(3,submenuPosition==3);
  }
  if(!screenBlanked)flushDeferredPaint();
  const uint32_t idle=(uint32_t)(millis()-lastUiActivity);
  const uint32_t sleepMs=screenCfg.sleepCode?(uint32_t)displayIdleTimes[screenCfg.sleepCode]*1000UL:0;
  const uint32_t returnMs=screenCfg.returnCode?(uint32_t)displayReturnTimes[screenCfg.returnCode]*1000UL:0;
  if(returnMs && page!=PAGE_MAIN && page!=PAGE_ALARM && page!=PAGE_OFFSET &&
     page!=PAGE_MODE && page!=PAGE_BATTERY && idle>=returnMs){
    // Параметры дисплея уже сохранены при подтверждении: автовозврат ничего не откатывает.
    menuGoMain();lastUiActivity=millis();
  }
  bool shouldDim=screenCfg.autoDim && idle>=30000UL && currentTopAlertState()==0 && !batteryCritical();
  if(!screenBlanked && screenAutoDim!=shouldDim){screenAutoDim=shouldDim;
    if(page==PAGE_MAIN)drawMainStatic();
    else if(page==PAGE_MENU)drawMenu();else if(page==PAGE_SUBMENU)drawSubmenu();
    else if(page==PAGE_SIGNALS)cydSignals.draw();else if(page==PAGE_DISPLAY)drawDisplayPage();
    else if(page==PAGE_DISPLAY_GROUP)drawDisplayGroup();
    else if(page==PAGE_DISPLAY_CHOICE)drawDisplayChoice();
    else if(page==PAGE_DISPLAY_TOUCH)drawDisplayTouch();
  }
  if(!screenBlanked && sleepMs && page==PAGE_MAIN && idle>=sleepMs && currentTopAlertState()==0 && !batteryCritical()){
    tft.fillScreen(0x0000);screenBlanked=true;
  }
  if(screenBlanked && (currentTopAlertState()!=0||batteryCritical())){screenBlanked=false;lastUiActivity=millis();menuGoMain();}
  refreshMenuAlert();
  if(page==PAGE_MAIN){static uint32_t nightChecked=0;if(!nightChecked||millis()-nightChecked>=1000UL){nightChecked=millis();const bool night=isTftNight(time(nullptr),tftNight);if(night!=tftNightActive){tftNightActive=night;if(!screenBlanked){drawMainStatic();updateMainDisplay();}}}}
  if(page==PAGE_MAIN && !screenBlanked && millis()-lastDisplay>=500UL){
    lastDisplay=millis();updateMainDisplay();drawMainTimer();
  }
  }
  uint32_t currentDisplayMs=(uint32_t)(millis()-sectionStarted);
  trackSectionMax(loopMaxDisplayMs, sectionStarted);

  uint32_t tgStarted=millis();
  tgTask(!onlineOtaBusy&&!otaStarted&&!otaSeen&&!otaRebootAt);
  loopPrevTelegramMs=millis()-tgStarted;
  uint32_t loopDuration=(uint32_t)(millis()-loopCurrentStart);
  if(loopDuration>loopMaxDurationMs)loopMaxDurationMs=loopDuration;
  loopPrevHttpMs=loopCurrentHttpMs;
  loopPrevWifiMs=loopCurrentWifiMs;
  loopPrevSensorMs=currentSensorMs;
  loopPrevTelemetryMs=currentTelemetryMs;
  loopPrevFlashMs=currentFlashMs;
  loopPrevMenuMs=currentMenuMs;
  loopPrevDisplayMs=currentDisplayMs;
  loopPrevDurationMs=loopDuration;
  snprintf(loopPrevHttpUri,sizeof(loopPrevHttpUri),"%s",loopCurrentHttpUri);
  delay(1);
}








