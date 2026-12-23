#pragma once
#include <stdint.h>
#include <math.h>

// DS18B20 readings are exact multiples of 1/16 °C. These are RAM-only
// statistics, independent of calibration, alarm thresholds and Flash records.
struct Smart107Sample {
  int16_t lo=INT16_MAX, hi=INT16_MIN;
  uint8_t bad=0, good=0, jumps=0, episodes=0;
};
struct SmartWindow {
  uint16_t bad=0, good=0, jumps=0, episodes=0;
  bool moving=false;
};

// Three consecutive non-overlapping intervals. Always use measured elapsed
// time; never extrapolate from a single pair, a gap or a previous boot.
struct SmartTrend {
  // 60,000 ms per minute divided by 16 sensor counts per degree.
  static constexpr float scale=3750.0f;
  struct Interval { int16_t delta; uint16_t ms; };
  Interval intervals[3]={};
  uint32_t baseAt=0;
  int16_t base=0;
  uint8_t count=0;
  void restart(uint32_t now, int16_t q){
    baseAt=now; base=q; count=0;
  }
  void update(uint32_t now, int16_t q){
    const uint32_t elapsed=now-baseAt;
    if(elapsed<20000U)return;
    if(elapsed>24000U){restart(now,q);return;}
    intervals[0]=intervals[1]; intervals[1]=intervals[2];
    intervals[2]={int16_t(q-base),uint16_t(elapsed)};
    if(count<3)++count;
    base=q; baseAt=now;
  }
  float rate(bool& steady) const {
    steady=false;
    if(count<3)return NAN;
    int total=0; uint32_t elapsed=0;
    float low=INFINITY, high=-INFINITY;
    for(const auto& part:intervals){
      const float speed=part.delta*scale/part.ms;
      if(speed<low)low=speed;
      if(speed>high)high=speed;
      total+=part.delta; elapsed+=part.ms;
    }
    const float avg=total*scale/elapsed;
    steady=avg>=0.2f && low>0 && high<=2*low+0.02f;
    return avg;
  }
};

struct Smart107Channel {
  Smart107Sample buckets[10];
  SmartTrend trend;
  uint32_t at=0, sampledAt=0, unchangedMs=0, jumpAt=0;
  int16_t last=INT16_MIN, peak=INT16_MIN;
  uint8_t head=0;
  bool started=false, wasBad=false, recentJump=false;

  void reset(){*this=Smart107Channel{};}
  void tick(uint32_t now, bool valid, float raw){
    const uint32_t dt=now-sampledAt;
    if(started && dt>3000U)reset();
    if(!started){started=true;at=now;}
    if(now-at>=30000U){
      head=(head+1)%10;
      buckets[head]=Smart107Sample{};
      at+=30000U;
    }
    sampledAt=now;
    if(recentJump && now-jumpAt>=30000U)recentJump=false;
    auto& b=buckets[head];
    if(!valid || !isfinite(raw) || raw< -55 || raw>125){
      if(b.bad<255)++b.bad;
      if(!wasBad && b.episodes<255)++b.episodes;
      wasBad=true; last=INT16_MIN; unchangedMs=0; trend.count=0;
      return;
    }
    const int16_t q=int16_t(lroundf(raw*16));
    const bool first=last==INT16_MIN;
    const bool step=!first && (q-last>48 || last-q>48);
    const bool jump=step && dt<=2200U;
    const bool leftPlateau=q!=last && unchangedMs>=15000U;
    if(jump){
      if(b.jumps<255)++b.jumps;
      jumpAt=now; recentJump=true;
    }
    if(q!=last)unchangedMs=0;
    else if(unchangedMs<600000U)unchangedMs+=dt;
    // Ignore one step of quantisation noise. A real reversal or a sudden
    // step must accumulate a new rising trend before giving an ETA.
    if(first || step || leftPlateau){trend.restart(now,q);peak=q;}
    else {
      if(q>peak)peak=q;
      if(peak-q>=2){
        // Keep the signed speed visible on cooling; refuse an ETA until
        // all three intervals are rising again.
        if(peak>trend.base || (trend.count && trend.intervals[2].delta>0))trend.restart(now,q);
        peak=q;
      }
      trend.update(now,q);
      if(trend.baseAt==now)peak=q; // The next interval has its own high.
    }
    wasBad=false;last=q;
    if(b.good<255)++b.good;
    if(q<b.lo)b.lo=q;
    if(q>b.hi)b.hi=q;
  }
  SmartWindow window() const {
    SmartWindow result;
    int16_t lo=INT16_MAX,hi=INT16_MIN;
    for(const auto& b:buckets){
      result.bad+=b.bad; result.good+=b.good;
      result.jumps+=b.jumps; result.episodes+=b.episodes;
      if(b.lo<lo)lo=b.lo;
      if(b.hi>hi)hi=b.hi;
    }
    result.moving=result.good>=150 && !result.bad && !result.jumps && hi-lo>=32;
    return result;
  }
  uint8_t flags(const SmartWindow& w, bool active, bool peerMoving) const {
    uint8_t f=w.episodes>=3 ? 1 : 0;
    if(recentJump || w.jumps>=2)f|=2;
    if(active && (unchangedMs>=600000U || (peerMoving && unchangedMs>=300000U)))f|=4;
    return f;
  }
  // 0 means no estimate. The next threshold is warning, then alarm.
  uint8_t forecast(float value,float warning,float alarm,uint8_t flags,float& rate) const {
    bool steady;
    rate=trend.rate(steady);
    if(!steady || flags || unchangedMs>=15000U || !isfinite(value) ||
       !isfinite(warning) || !isfinite(alarm) || warning>=alarm || value>=alarm)return 0;
    // Reject acceleration before the next 20 s interval closes, even
    // below the jump threshold. Allow two counts of rounding/noise.
    const float expected=rate*(sampledAt-trend.baseAt)/SmartTrend::scale;
    if(last-trend.base>2*expected+2)return 0;
    const float minutes=((value<warning?warning:alarm)-value)/rate;
    return minutes>0 && minutes<=120 ? uint8_t(ceilf(minutes)) : 0;
  }
};
static_assert(sizeof(Smart107Sample)==8, "Unexpected sensor statistics layout");
