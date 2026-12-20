#pragma once
#include <math.h>
// Keep legacy EEPROM layout; repair only invalid values in RAM.
static inline void normalizeChannel110(float& warning,float& alarm,float& offset,float defaultWarning,float defaultAlarm){
 if(!isfinite(alarm)||alarm<=-55.0f||alarm>125.0f)alarm=defaultAlarm;
 if(!isfinite(warning)||warning< -55.0f||warning>=alarm)warning=defaultWarning<alarm?defaultWarning:fmaxf(-55.0f,alarm-5.0f);
 if(!isfinite(offset)||offset< -10.0f||offset>10.0f)offset=0;
}
static inline bool validChannel110(float warning,float alarm,float offset){return isfinite(warning)&&isfinite(alarm)&&isfinite(offset)&&warning>=-55.0f&&alarm<=125.0f&&warning<alarm&&fabsf(offset)<=10.0f;}
