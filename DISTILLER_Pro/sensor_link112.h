#pragma once
#include <stdint.h>
#include <math.h>
// RAM-only per-ROM health. No EEPROM/NVS schema changes.
static constexpr uint32_t SENSOR_FRESH_MS112=6000UL;
static constexpr uint8_t SENSOR_FAILURE_LIMIT112=3;
static constexpr uint8_t SENSOR_RECOVERY_LIMIT112=2;
struct SensorLink112 {
  bool hasGood=false, online=false, fault=false, pending85=false, stale=false;
  uint8_t failures=0, recovery=0;
  uint32_t lastGood=0, errors=0, retries=0, recoveredRetries=0, rejected85=0;
  uint32_t scanMisses=0, outages=0, outageSince=0, lastOutageMs=0;
  float lastRaw=NAN;
  static bool rawValid(float t){return isfinite(t)&&t>=-55.0f&&t<=125.0f;}
  static void increment(uint32_t &v){if(v!=UINT32_MAX)++v;}
  bool fresh(uint32_t now) const {return online&&hasGood&&uint32_t(now-lastGood)<=SENSOR_FRESH_MS112;}
  void lose(uint32_t now){online=false;recovery=0;stale=true;if(!fault){fault=true;outageSince=now;increment(outages);}}
  void expire(uint32_t now){if(online&&!fresh(now))lose(now);}
  // Called exactly once per conversion, not once per scratchpad retry.
  bool sample(float raw,uint32_t now){
    expire(now);
    if(!rawValid(raw)){
      increment(errors);if(failures<255)++failures;recovery=0;pending85=false;stale=true;
      if(failures>=SENSOR_FAILURE_LIMIT112)lose(now);
      return false;
    }
    // DS18B20 power-on scratchpad value. Accept a real 85 only after a
    // separate conversion when it is suspicious; never discard 85 forever.
    if(raw==85.0f&&(!hasGood||fault||fabsf(lastRaw-85.0f)>2.0f)&&!pending85){
      pending85=true;increment(rejected85);stale=true;recovery=0;return false;
    }
    failures=0;
    if(raw!=85.0f)pending85=false;
    if(fault){
      if(++recovery<SENSOR_RECOVERY_LIMIT112){stale=true;return false;}
      lastOutageMs=uint32_t(now-outageSince);fault=false;
    }
    pending85=false;recovery=0;hasGood=true;online=true;stale=false;lastRaw=raw;lastGood=now;return true;
  }
  uint32_t outageAge(uint32_t now) const {return fault?uint32_t(now-outageSince):0;}
};
