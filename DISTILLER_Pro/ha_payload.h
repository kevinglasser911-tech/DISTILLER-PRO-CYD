#pragma once
// Pure serialization, shared by firmware and native tests.
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stddef.h>
#ifndef DISTILLER_FIRMWARE_VERSION
#define DISTILLER_FIRMWARE_VERSION "V1.0.3-C3"
#endif
struct HaSample { int16_t t[3]; int16_t battery, rssi; uint32_t heap, pause, uptime, sampledAt; int16_t rate[3]; uint8_t sensorState[3],ready,mode; bool online; char names[3][25]; int16_t voltage; uint32_t processSeconds; int8_t alarm,warning,fault,batteryLow,batteryCritical,batteryTrend; bool batteryValid; uint32_t wifiReconnects; uint8_t resetReason,telegramMode; };
struct HaEntity {const char* key;const char* name;const char* unit;const char* klass;const char* stateClass;bool binary;};
static const HaEntity haEntities[]={
 {"t1","Канал 1","°C","temperature","measurement",false},{"t2","Канал 2","°C","temperature","measurement",false},{"t3","Канал 3","°C","temperature","measurement",false},
 {"battery","Заряд","%","battery","measurement",false},{"rssi","Wi-Fi","dBm","signal_strength","measurement",false},{"heap","Свободная память","B","data_size","measurement",false},{"pause","Пауза цикла","ms","duration","",false},{"uptime","Время работы","s","duration","",false},
 {"rate1","Тренд 1","°C/min","","measurement",false},{"rate2","Тренд 2","°C/min","","measurement",false},{"rate3","Тренд 3","°C/min","","measurement",false},
 {"sensor1","Состояние датчика 1","","","",false},{"sensor2","Состояние датчика 2","","","",false},{"sensor3","Состояние датчика 3","","","",false},{"ready","Готовность датчиков","","","",false},{"mode","Режим","","","",false},
 {"voltage","Напряжение аккумулятора","V","voltage","measurement",false},{"process_seconds","Длительность процесса","s","duration","",false},{"mode_text","Текущий режим","","","",false},
 {"alarm","Аварийный порог","","problem","",true},{"warning","Предупреждение температуры","","problem","",true},{"fault","Ошибка датчиков","","problem","",true},
 {"battery_low","Низкий заряд аккумулятора","","battery","",true},{"battery_critical","Критический заряд","","problem","",true},{"battery_trend","Тренд напряжения","","","",false},{"power_state","Состояние питания","","","",false},{"wifi_reconnects","Переподключения Wi-Fi","","","total_increasing",false},{"reset_reason","Причина перезагрузки (код)","","","",false},{"firmware","Версия прошивки","","","",false},{"telegram_mode","Режим Telegram","","","",false}
};
static constexpr unsigned HA_ENTITY_COUNT=sizeof(haEntities)/sizeof(haEntities[0]);
static int8_t haThresholdState(bool any,bool unknown,bool triggered){return triggered?1:(!any||unknown)?-1:0;}
static void haEscape(const char* in,char* out,size_t cap){size_t n=0;while(*in&&n+2<cap){unsigned char c=*in++;if(c=='"'||c=='\\')out[n++]='\\';out[n++]=c<32?' ':c;}out[n]=0;}
static bool haDiscovery(unsigned i,const char* id,const char* state,const char* availability,const HaSample& a,unsigned period,char* topic,size_t ts,char* payload,size_t ps){
 if(i>=HA_ENTITY_COUNT)return false;const auto& e=haEntities[i];char name[100],extra[190]={},templ[220];haEscape(i<3&&a.names[i][0]?a.names[i]:e.name,name,sizeof(name));size_t used=0;
 if(e.unit[0]){snprintf(extra+used,sizeof(extra)-used,",\"unit_of_measurement\":\"%s\"",e.unit);used=strlen(extra);}if(e.klass[0]){snprintf(extra+used,sizeof(extra)-used,",\"device_class\":\"%s\"",e.klass);used=strlen(extra);}if(e.stateClass[0]){snprintf(extra+used,sizeof(extra)-used,",\"state_class\":\"%s\"",e.stateClass);used=strlen(extra);}
 {snprintf(extra+used,sizeof(extra)-used,",\"expire_after\":%u",period*3+10);}
 if(e.binary)snprintf(templ,sizeof(templ),"{{ 'None' if value_json.%s is none else ('ON' if value_json.%s == 1 else 'OFF') }}",e.key,e.key);else snprintf(templ,sizeof(templ),"{{ value_json.%s if value_json.%s is not none else 'None' }}",e.key,e.key);
 int tn=snprintf(topic,ts,"homeassistant/%s/%s/%s/config",e.binary?"binary_sensor":"sensor",id,e.key);
 int pn=snprintf(payload,ps,"{\"name\":\"%s\",\"unique_id\":\"%s_%s\",\"state_topic\":\"%s\",\"availability_topic\":\"%s\",\"value_template\":\"%s\"%s,\"device\":{\"identifiers\":[\"%s\"],\"name\":\"DISTILLER PRO\",\"model\":\"ESP32-C3\",\"manufacturer\":\"DISTILLER PRO\",\"sw_version\":\"" DISTILLER_FIRMWARE_VERSION "\"}}",name,id,e.key,state,availability,templ,extra,id);
 return tn>0&&size_t(tn)<ts&&pn>0&&size_t(pn)<ps;
}
static void haNum(char* out,size_t cap,int value,int invalid,double divisor,int digits){if(value==invalid)snprintf(out,cap,"null");else snprintf(out,cap,"%.*f",digits,value/divisor);}
static bool haPayload(const HaSample& a,char* payload,size_t cap){
 char t[3][16],rate[3][16],bat[16],voltage[16],alarm[8],warning[8],fault[8],low[8],critical[8],trend[8];haNum(low,sizeof(low),a.batteryValid?a.batteryLow:-1,-1,1,0);haNum(critical,sizeof(critical),a.batteryValid?a.batteryCritical:-1,-1,1,0);haNum(trend,sizeof(trend),a.batteryValid?a.batteryTrend:-2,-2,1,0);for(int i=0;i<3;i++){haNum(t[i],sizeof(t[i]),a.t[i],INT16_MIN,10,1);haNum(rate[i],sizeof(rate[i]),a.rate[i],INT16_MIN,100,2);}haNum(bat,sizeof(bat),a.battery,-1,1,0);haNum(voltage,sizeof(voltage),a.voltage,-1,1000,3);haNum(alarm,sizeof(alarm),a.alarm,-1,1,0);haNum(warning,sizeof(warning),a.warning,-1,1,0);haNum(fault,sizeof(fault),a.fault,-1,1,0);
 const char* modes[]={"Ожидание","Нагрев","Отбор","Охлаждение"};
 int n=snprintf(payload,cap,"{\"t1\":%s,\"t2\":%s,\"t3\":%s,\"battery\":%s,\"rssi\":%d,\"heap\":%lu,\"pause\":%lu,\"uptime\":%lu,\"rate1\":%s,\"rate2\":%s,\"rate3\":%s,\"sensor1\":%u,\"sensor2\":%u,\"sensor3\":%u,\"ready\":%u,\"mode\":%u,\"voltage\":%s,\"process_seconds\":%lu,\"mode_text\":\"%s\",\"alarm\":%s,\"warning\":%s,\"fault\":%s,\"battery_low\":%s,\"battery_critical\":%s,\"battery_trend\":%s,\"power_state\":\"%s\",\"wifi_reconnects\":%lu,\"reset_reason\":%u,\"firmware\":\"" DISTILLER_FIRMWARE_VERSION "\",\"telegram_mode\":%u}",t[0],t[1],t[2],bat,a.rssi,(unsigned long)a.heap,(unsigned long)a.pause,(unsigned long)a.uptime,rate[0],rate[1],rate[2],(unsigned)a.sensorState[0],(unsigned)a.sensorState[1],(unsigned)a.sensorState[2],(unsigned)a.ready,(unsigned)a.mode,voltage,(unsigned long)a.processSeconds,a.mode<4?modes[a.mode]:"Неизвестно",alarm,warning,fault,low,critical,trend,!a.batteryValid?"Нет измерения":a.batteryCritical?"Критический":a.batteryLow?"Низкий":"Норма",(unsigned long)a.wifiReconnects,(unsigned)a.resetReason,(unsigned)a.telegramMode);
 return n>0&&size_t(n)<cap;
}
