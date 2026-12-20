#pragma once
#include <nvs.h>
#include <esp_err.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <memory>
#include <new>

// Arduino ESP32 EEPROM-compatible NVS blob: namespace and key both "eeprom".
// Never erase or truncate an existing record. Only commit modified bytes.
template<size_t Capacity> class VerifiedEeprom119 {
 uint8_t data_[Capacity];
 bool ready_=false, dirty_=false, readbackBlocked_=false;
 esp_err_t error_=ESP_OK;
 const char* stage_="idle";
 bool fail(const char* stage,esp_err_t e){stage_=stage;error_=e;return false;}
 bool bounds(int at,size_t len)const{return ready_&&at>=0&&(size_t)at<=Capacity&&len<=Capacity-(size_t)at;}
 public:
 bool begin(size_t size){
  ready_=false;dirty_=false;readbackBlocked_=false;error_=ESP_OK;stage_="open";
  if(size!=Capacity)return fail("size",ESP_ERR_INVALID_SIZE);
  memset(data_,0xff,Capacity);
  nvs_handle_t h;esp_err_t e=nvs_open("eeprom",NVS_READONLY,&h);
  if(e==ESP_ERR_NVS_NOT_FOUND){ready_=true;dirty_=true;return true;}
  if(e!=ESP_OK)return fail("open",e);
  size_t len=0;e=nvs_get_blob(h,"eeprom",nullptr,&len);
  if(e==ESP_ERR_NVS_NOT_FOUND){nvs_close(h);ready_=true;dirty_=true;return true;}
  if(e!=ESP_OK){nvs_close(h);return fail("length",e);}
  if(!len||len>Capacity){nvs_close(h);return fail("length",ESP_ERR_INVALID_SIZE);}
  size_t actual=len;e=nvs_get_blob(h,"eeprom",data_,&actual);nvs_close(h);
  if(e!=ESP_OK||actual!=len)return fail("read",e==ESP_OK?ESP_ERR_INVALID_SIZE:e);
  // Legacy smaller images retain their prefix; only extend on a later save.
  ready_=true;dirty_=len!=Capacity;stage_="ready";return true;
 }
 bool commit(){
  if(!ready_)return fail("not ready",ESP_ERR_INVALID_STATE);
  if(readbackBlocked_)return fail("readback blocked until reboot",ESP_ERR_NVS_NOT_FOUND);
  if(!dirty_){error_=ESP_OK;stage_="unchanged";return true;}
  // Allocate before changing persistent data; failure cannot leave a half-checked write.
  std::unique_ptr<uint8_t[]> verify(new(std::nothrow) uint8_t[Capacity]);
  if(!verify)return fail("verify RAM",ESP_ERR_NO_MEM);
  nvs_handle_t h;esp_err_t e=nvs_open("eeprom",NVS_READWRITE,&h);
  if(e!=ESP_OK)return fail("open RW",e);
  size_t n=Capacity;e=nvs_get_blob(h,"eeprom",verify.get(),&n);
  bool same=e==ESP_OK&&n==Capacity&&!memcmp(data_,verify.get(),Capacity);
  if(e!=ESP_OK&&e!=ESP_ERR_NVS_NOT_FOUND&&e!=ESP_ERR_NVS_INVALID_LENGTH){nvs_close(h);return fail("read before write",e);}
  // Refuse to overwrite an unexpected larger image, including a concurrent migration.
  if(e==ESP_ERR_NVS_INVALID_LENGTH){nvs_close(h);return fail("unexpected length",e);}
  if(!same){e=nvs_set_blob(h,"eeprom",data_,Capacity);if(e!=ESP_OK){nvs_close(h);return fail("set blob",e);}}
  e=nvs_commit(h);nvs_close(h);if(e!=ESP_OK)return fail("commit",e);
  e=nvs_open("eeprom",NVS_READONLY,&h);if(e!=ESP_OK)return fail("reopen",e);
  n=Capacity;e=nvs_get_blob(h,"eeprom",verify.get(),&n);nvs_close(h);
  if(e!=ESP_OK){if(e==ESP_ERR_NVS_NOT_FOUND)readbackBlocked_=true;return fail("readback",e);}
  if(n!=Capacity||memcmp(data_,verify.get(),Capacity))return fail("verify",ESP_FAIL);
  dirty_=false;error_=ESP_OK;stage_="verified";return true;
 }
 uint8_t read(int at)const{return bounds(at,1)?data_[at]:0xff;}
 void write(int at,uint8_t v){if(bounds(at,1)&&data_[at]!=v){data_[at]=v;dirty_=true;}}
 template<class T> T& get(int at,T& v){if(bounds(at,sizeof(T)))memcpy(&v,data_+at,sizeof(T));return v;}
 template<class T> const T& put(int at,const T& v){if(bounds(at,sizeof(T))&&memcmp(data_+at,&v,sizeof(T))){memcpy(data_+at,&v,sizeof(T));dirty_=true;}return v;}
 esp_err_t error()const{return error_;}
 const char* stage()const{return stage_;}
 bool dirty()const{return dirty_;}
 bool readbackBlocked()const{return readbackBlocked_;}
};
