"""Run from the root of DISTILLER-PRO-CYD with Python 3 and g++.
CYD18 host regression tests. No hardware I/O and no changes to the checkout.
"""
from pathlib import Path
import tempfile, subprocess
src = Path("DISTILLER_Pro").resolve()
ino = (src / "DISTILLER_Pro.ino").read_text()
body = ino.split("bool validTemperature(float t) {", 1)[1].split("\n// ===", 1)[0]
body = ("bool validTemperature(float t) {" + body).replace("unsigned long", "uint32_t")
stub = r'''
#include "sensor_link112.h"
#include <cassert>
#include <cstdio>
uint32_t nowMs, requestMs, lastConversion, lastScan, conversionStarted, sensorSampleSeq110;
int reads;
struct { void requestTemperatures(){nowMs+=requestMs;}
 float getTempC(uint8_t*){++reads; return 26.0f;} } sensors;
bool sensorScanRequested, conversionPending, sensor1Found=true,sensor2Found,sensor3Found;
bool sensorReadOk[3], sensorSampleValid110[3];
uint32_t lastValidRead1,lastValidRead2,lastValidRead3;
uint8_t sensorMissingScans[3], sensorReadFailures[3], addr[3]={1,0,0};
struct {float offset1,offset2;}cfg;
struct {float offset;}sensor3Cfg;
SensorLink112 sensorLink112[3];
float sensorSampleRaw110[3],temp1,temp2,temp3;
constexpr float DEVICE_DISCONNECTED_C=-127;
uint32_t millis(){return nowMs;}
bool channelMonitored(int c){return c==0;}
bool channelFound(int c){return c==0;}
void scanSensors(){}
uint8_t* sensorRom(int c){return &addr[c];}
bool addressEmpty(uint8_t* a){return !*a;}
'''
main = r'''
int main(){
 for(uint32_t start: {2000U,0xfffffffeU})for(uint32_t cost: {0U,1U,2U,3U}){
   nowMs=start;lastScan=start;lastConversion=start-1500U;conversionPending=false;
   sensorLink112[0]=SensorLink112{};reads=0;requestMs=cost;
   updateSensors();
   printf("start=%u cost=%u immediate=%d",start,cost,reads);
   assert(reads==0);
   nowMs+=799;updateSensors();assert(reads==0);
   printf(" at799=%d",reads);
   ++nowMs;updateSensors();printf(" at800=%d\n",reads);assert(reads==1);
 }
 assert(channelsReady() && channelReadOk(0));
 nowMs+=1500;
 assert(!sensorLink112[0].sample(-127,nowMs));
 assert(!channelsReady() && !channelReadOk(0) && channelAlarmSample(0));
 SensorLink112 link;
 assert(!link.sample(85,1));assert(link.sample(85,1501));
 assert(!link.sample(-127,3001));assert(link.fresh(3001)&&link.stale);
 assert(!link.sample(-127,4501));assert(!link.sample(-127,6001));assert(link.fault);
 assert(!link.sample(63,7501));assert(link.sample(63,9001));assert(!link.stale);
 link.expire(15002);assert(!link.online);
}
'''
def run(code):
    with tempfile.TemporaryDirectory() as d:
        test = Path(d)/"test.cpp"
        test.write_text("#include <initializer_list>\n"+code)
        exe = test.with_suffix("")
        subprocess.run(["g++","-std=c++17","-I",src,test,"-o",exe],check=True)
        subprocess.run([exe],check=True)

helpers = ino[ino.index("static bool channelAlarmSample"):ino.index("static bool channelsReady")]
helpers += "static bool channelsReady" + ino.split("static bool channelsReady")[1].split("\n}")[0] + "\n}\n"
run(stub + body + "\nuint8_t sensorMask=1;float channelTemperature(int){return temp1;}\n" + helpers + main)
recovery = ino.split("static void startRecoveryServer(uint32_t stage){")[1].split("webServer.begin();")[0]
assert "/api/ota" not in recovery and "otaRoutes();" not in recovery
assert "fetch('/recovery/retry'" in recovery and 'webServer.on("/recovery/retry"' in recovery
ota = (src/'ota_update.h').read_text()
boot = ota[ota.index('static void otaBootStart'):ota.index('static OtaMarkerScan')]
run(r'''
#include <cassert>
#include <stdint.h>
#include <math.h>
uint32_t t,bootStableAt,bootTraceStage=10;
unsigned rollbackState117, marks;
bool settingsStorageReady=true, eepromBatch=false, settingsWriteFailures=false;
bool webServerStarted=true,wifiAPEnabled=true;
bool otaAutoRollbackSupported116(){return true;}
bool homeWifiConnectedNow(){return false;}
uint32_t millis(){return t;}
using esp_ota_img_states_t=int;
using esp_err_t=int;
constexpr int ESP_OK=0,ESP_ERR_NOT_FOUND=1,ESP_OTA_IMG_PENDING_VERIFY=2;
int state=2,err=0;
int esp_ota_get_running_partition(){return 1;}
int esp_ota_get_state_partition(int,int* p){*p=state;return err;}
int esp_ota_mark_app_valid_cancel_rollback(){++marks;return 0;}
void addWebEvent(const char*,int){}
bool enabled=true,critical=false;
bool batteryEnabled(){return enabled;}
bool batteryCritical(){return critical;}
float voltage=4;
float readBatteryAdcAverage(){assert(enabled);return voltage;}
float batteryCriticalVoltage(){return 3.2f;}
constexpr float BATTERY_ADC_SCALE=1;
struct {float calibration=1;} batteryCfg;
''' + boot + r'''
int main(){
 t=bootStableAt=0xfffff000U;
 otaBootStart();assert(rollbackState117==1);
 for(int i=0;i<10;i++){t+=1000;otaBootTick();}
 t+=6000;otaBootTick(); // restart window after stall
 for(int i=0;i<29;i++){t+=1000;otaBootTick();}
 assert(!marks);
 wifiAPEnabled=false;t+=1000;otaBootTick();assert(!marks);
 wifiAPEnabled=true;
 err=-1;
 for(int i=0;i<30;i++){t+=1000;otaBootTick();}
 assert(!marks && rollbackState117==0);
 err=0;
 for(int i=0;i<5;i++){t+=1000;otaBootTick();}
 assert(marks==1 && rollbackState117==2 && !bootTraceStage);
 state=0;otaBootStart();assert(rollbackState117==4);
 assert(otaPower()==1);voltage=3.1;assert(otaPower()==0);
 voltage=NAN;assert(otaPower()==-1);critical=true;assert(otaPower()==0);
 enabled=false;assert(otaPower()==-1);
}
''')
print('Timing, stale readings, recovery, OTA health window and ADC checks OK')

# Exercise the exact CYD extension with fake NVS, including a foreign device
# whose lower 32 bits match the source (the legacy full255 device ID).
storage=(src/'reliability.h').read_text()
cal=(src/'TouchCalibration.h').read_text()
signals=(src/'CydSignals.h').read_text()
def section(text, start, end):
    return text[text.index(start):text.index(end,text.index(start))]
run(r'''
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <cmath>
#include <string>
#include <map>
struct String : std::string {
  bool reserve(size_t n){std::string::reserve(n);return true;}
  using std::string::operator+=;
};
uint64_t chip=0x203040506070ULL;
struct {uint64_t getEfuseMac(){return chip;}} ESP;
std::map<std::string,std::string> nvs;
struct Preferences {
 bool begin(const char*,bool){return true;}
 bool isKey(const char* k){return nvs.count(k);}
 bool remove(const char* k){return nvs.erase(k);}
 void end(){}
};
using esp_err_t=int;
using nvs_handle_t=int;
enum {ESP_OK=0,ESP_ERR_NVS_NOT_FOUND=1,NVS_READONLY=2};
int nvs_open(const char*,int,int* h){*h=1;return 0;}
void nvs_close(int){}
int nvs_get_blob(int,const char* key,void* out,size_t* n){
 if(!nvs.count(key))return ESP_ERR_NVS_NOT_FOUND;
 if(nvs[key].size()!=*n)return -1;
 memcpy(out,nvs[key].data(),*n);return 0;
}
bool storageBlob119(const char*,const char* key,const void* bytes,size_t size){
 nvs[key]=std::string((const char*)bytes,size);return true;
}
''' + section(storage,'static uint32_t crc255','struct HistoryCheckpoint')
    + section(storage,'static int hex255','static bool validateBackup255')
    + section(cal,'struct CydCalibration','  void project') + '};\n'
    + 'struct CydSignals {\n'
    + section(signals,'  struct Stored','  uint32_t lastAlert')
    + section(signals,'  static uint16_t soundAt','  void apply')
    + section(signals,'  static bool validOptions','  bool store')
    + r'''
 uint64_t config(){return 1ULL<<50;}
 uint32_t options=256;
} cydSignals;
#include "CydBackup.h"
int main(){
 CydBackup blank,orig,b;
 assert(blank.read() && !blank.mask);
 CydCalibration::Matrix m{2000,2100,3000,30,20,-2600};
 storageBlob119("cyd-touch","land3",&m,sizeof(m));
 assert(orig.read() && orig.mask==2);
 String raw=orig.encode();
 assert(raw.length()==160 && b.decode(raw,uint32_t(chip)));
 assert(b.localTouchMask()==2 && b.options==256);
 assert(!b.decode(raw,17));
 raw[5]=raw[5]=='0'?'1':'0';
 assert(!b.decode(raw,uint32_t(chip)));
 assert(b.decode(orig.encode(),uint32_t(chip)));
 nvs.clear();
 chip^=1ULL<<40;
 assert(b.localTouchMask()==0 && b.write(b.localTouchMask()));
 assert(!nvs.count("land3") && nvs.count("signals16"));
 chip^=1ULL<<40;
 assert(b.write(b.localTouchMask()) && nvs.count("land3"));
 assert(blank.write(b.localTouchMask()) && !nvs.count("land3"));
 b.touch[1].vx=NAN;b.crc=b.checksum();assert(!b.valid());
 b=orig;b.options=UINT32_MAX;b.crc=b.checksum();assert(!b.valid());
}
''')
print('CYD settings round trip, CRC, device binding, rollback and validation OK')
