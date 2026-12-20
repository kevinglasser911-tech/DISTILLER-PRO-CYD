#pragma once
#include <stdint.h>
#include <time.h>
static const uint32_t TFT_NIGHT_MAGIC=0x4E544632UL;
struct TftNightPrefs {uint32_t magic;uint8_t enabled,startHour,endHour;int8_t utcQuarter;};
static bool validTftNight(const TftNightPrefs& n){return n.magic==TFT_NIGHT_MAGIC&&n.enabled<=1&&n.startHour<24&&n.endHour<24&&n.startHour!=n.endHour&&n.utcQuarter>=-48&&n.utcQuarter<=56;}
static bool isTftNight(time_t epoch,const TftNightPrefs& n){if(epoch<1700000000||!n.enabled||!validTftNight(n))return false;int hour=(int)(((int64_t)epoch+(int64_t)n.utcQuarter*900)%86400/3600);return n.startHour<n.endHour?(hour>=n.startHour&&hour<n.endHour):(hour>=n.startHour||hour<n.endHour);}
