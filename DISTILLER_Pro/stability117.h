#pragma once
#include <atomic>
#include <stdint.h>
#include <cmath>
// A single owner for outbound networking and local firmware writes.
enum NetOwner117 : uint8_t { NET_NONE117, NET_HA117, NET_TG117, NET_OTA117, NET_LOCAL117 };
class NetGate117 {
 std::atomic<uint32_t> owner_{NET_NONE117};
public:
 bool acquire(NetOwner117 who){uint32_t expected=NET_NONE117;return who!=NET_NONE117&&owner_.compare_exchange_strong(expected,who);}
 void release(NetOwner117 who){uint32_t expected=who;owner_.compare_exchange_strong(expected,NET_NONE117);}
 uint8_t owner()const{return (uint8_t)owner_.load();}
};
struct NetLease117 {NetGate117& gate;NetOwner117 who;bool held;NetLease117(NetGate117& g,NetOwner117 w):gate(g),who(w),held(g.acquire(w)){} void release(){if(held){gate.release(who);held=false;}}~NetLease117(){release();}NetLease117(const NetLease117&)=delete;};
struct RamPolicy117 {bool limited=false;uint32_t recoveredAt=0;uint32_t entries=0;void tick(uint32_t now,uint32_t free,uint32_t block){if(free<45000||block<16000){if(!limited)++entries;limited=true;recoveredAt=0;}else if(limited){if(free>=60000&&block>=24000){if(!recoveredAt)recoveredAt=now?now:1;if(uint32_t(now-recoveredAt)>=15000&&now!=0){limited=false;recoveredAt=0;}}else recoveredAt=0;}}};
// Confirm large upward jumps, but do not delay critical battery readings.
static uint8_t batteryVotes117(int delta,bool critical){if(critical)return 1;if(delta<=-5)return 2;if(delta>=5)return 3;return 2;}
