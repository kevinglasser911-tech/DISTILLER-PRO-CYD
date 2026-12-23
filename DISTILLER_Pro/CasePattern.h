#pragma once
#include <stdint.h>
#include <string.h>

// Wire format: ten unsigned bytes, then 20 independent eight-byte rules.
// Times are indexes. No floats, pointers or platform padding in this format.
namespace Case20 {
enum Event : uint8_t {
  Waiting, Normal, Heat, Collect, Cool, Boot, Touch, Saved, Started, Finished,
  Offline, Online, Restored, Unstable, Low, Warning, Fault, Critical, Alarm, Updating,
  Count, None=255
};
enum : uint8_t { Custom=1, Reverse=2, Duplicate=4, Night=8 };
inline bool transient(int e){return e>=Boot && e<=Restored;}
inline bool priority(int e){return e>=Warning && e<=Alarm;}
inline uint32_t duration(uint8_t n){
  static const uint32_t ms[]={0,100,200,300,500,750,1000,1500,2000,3000,5000,10000,
                             15000,30000,60000,120000,300000,600000,1800000,3600000};
  return n<20?ms[n]:0;
}
inline uint32_t pauseMs(uint8_t n){
  static const uint16_t secs[]={0,1,3,5,10,15,30,60,120,300,600,900,1800,3600};
  return n<14?secs[n]*1000U:0;
}
struct Rule {
  uint8_t r,g,b,power,fx,speed,hold,pause;
  bool valid(int id)const{
    if(power>100 || fx>7 || speed>8 || hold>=20 || pause>=14 || !(r|g|b))return false;
    if(priority(id))return power>=50 && !hold && !pause && speed<=5 && (r>=128||g>=128||b>=128);
    if(transient(id))return hold && hold<=14 && !pause;
    return hold || !pause;
  }
  bool lit(uint32_t &age)const{
    if(!power)return false;
    if(!hold)return true;
    const uint32_t on=duration(hold);
    if(pause)age%=on+pauseMs(pause);
    return age<on;
  }
};
struct Profile {
  uint8_t version=20,mode=0,cap=15,flags=Custom,fromH=22,fromM=0,toH=7,toM=0,nightPct=15,idle=0;
  Rule rules[Count]={
    {40,115,255,40,1,6,0,0}, {0,255,100,55,0,5,0,0},
    {255,74,8,80,5,4,0,0}, {0,220,255,70,1,5,0,0}, {28,90,255,70,6,5,0,0},
    {60,245,219,75,4,2,7,0}, {0,255,230,65,0,2,1,0}, {36,255,94,80,3,1,5,0},
    {25,255,148,85,6,2,7,0}, {42,255,96,80,3,3,9,0},
    {255,130,0,75,3,3,10,0}, {50,153,255,65,4,2,7,0}, {0,255,140,80,3,2,8,0},
    {206,78,255,80,2,4,10,6}, {255,128,5,80,2,5,10,6},
    {255,160,0,100,7,3,0,0}, {222,25,255,100,3,3,0,0},
    {255,48,0,100,3,2,0,0}, {255,0,0,100,7,0,0,0}, {24,148,255,60,4,3,0,0}
  };
  bool external()const{return mode>=1 && mode<=3;}
  bool valid()const{
    if(version!=20 || mode>4 || cap<1 || cap>40 || flags>15 || fromH>23 || toH>23 ||
       fromM>59 || toM>59 || nightPct>100 || idle>=14 || (idle&&idle<5) ||
       ((flags&Night) && fromH==toH && fromM==toM))return false;
    for(int i=0;i<Count;i++)if(!rules[i].valid(i))return false;
    return true;
  }
  bool quiet(int minute)const{
    if(!(flags&Night)||minute<0)return false;
    const int a=60*fromH+fromM,b=60*toH+toM;
    return a<b?minute>=a&&minute<b:minute>=a||minute<b;
  }
  uint16_t legacy()const{return uint16_t(mode)*256+cap;}
  uint32_t checksum()const{
    uint32_t crc=~0U;
    const uint8_t *src=reinterpret_cast<const uint8_t*>(this);
    for(unsigned i=0;i<sizeof(*this);i++){
      crc^=src[i];
      for(int k=0;k<8;k++)crc=(crc>>1)^(0xedb88320U & (0U-(crc&1U)));
    }
    return ~crc;
  }
};
static_assert(sizeof(Profile)==170,"Case light wire format changed");
struct Record {
  uint32_t crc;
  Profile data;
  uint8_t pad[2];
  bool valid()const{return !pad[0] && !pad[1] && data.valid() && crc==data.checksum();}
};
static_assert(sizeof(Record)==176,"Case light record layout");

inline int zone(int pixel){return pixel<2?0:pixel<5?1:2;}
inline int distance(int i){return i>3?i-3:3-i;}
inline int intensity(uint8_t fx,uint8_t speed,uint32_t ms,int i){
  static const uint16_t period[]={400,600,800,1000,1500,2000,3000,5000,8000};
  const unsigned length=period[speed],p=(ms%length)*256U/length;
  switch(fx){
    case 1:return 25+int(p<128?127-p:p-128)*230/127;
    case 2:return p<48?255:0;
    case 3:return (p<36 || (p>=66&&p<102))?255:0;
    case 4:{int tail=(int(p*7/256)+7-i)%7;return tail==0?255:tail==1?90:tail==2?30:0;}
    case 5:{int phase=(p+distance(i)*42)&255;return 30+(phase>128?phase-128:128-phase)*225/128;}
    case 6:return int(p*4/256)==3-distance(i)?255:20;
    case 7:return p<128?255:0;
    default:return 255;
  }
}
inline uint32_t rgb(const Rule& r,int peak){
  // Normalise the largest component to the requested peak and cap each LED.
  int m=r.r>r.g?r.r:r.g;if(r.b>m)m=r.b;
  if(!m || !peak)return 0;
  return (((r.r*peak+m/2)/m)<<16)|(((r.g*peak+m/2)/m)<<8)|((r.b*peak+m/2)/m);
}
inline uint32_t pixel(const Profile& p,int e,uint32_t age,int i,int scale=100,bool wave=false){
  if(e<0||e>=Count)return 0;
  const Rule& r=p.rules[e];
  if(!r.lit(age) || !scale)return 0;
  const int level=intensity(wave?5:r.fx,r.speed,age,i);
  if(!level)return 0;
  const uint32_t peak=(uint32_t(p.cap)*r.power*scale*level)/1000000U;
  return rgb(r,peak?peak:1);
}
struct Inputs {
  uint8_t state[3]={5,5,5},mode=0,feedback=None;
  bool enabled[3]={},suspect[3]={},critical=false,low=false,updating=false,connected=false,configured=false;
  int minute=-1;
  uint32_t idleMs=0;
  uint8_t channel(int i)const{
    if(!enabled[i])return None;
    switch(state[i]){
      case 3:return Alarm;
      case 0:case 4:return Fault;
      case 2:return Warning;
      case 1:return suspect[i]?Unstable:Normal;
      default:return Waiting;
    }
  }
  bool hazard()const{
    if(critical)return true;
    for(int i=0;i<3;i++)if(priority(channel(i)))return true;
    return false;
  }
};
struct Engine {
  uint8_t lastMode=0,lastFault=0,transientId=None,current=None;
  bool begun=false,wasOnline=false,seenNetwork=false,night=false,idle=false;
  uint32_t transAt=0,since=0;
  void flash(const Profile& p,uint8_t id,uint32_t now){
    if(id==None || !p.rules[id].power)return;
    if(transientId!=None && id<=Saved && transientId>Saved)return;
    transientId=id;transAt=now;
  }
  void render(const Profile& p,const Inputs& in,uint32_t now,uint32_t out[7]){
    int channel[3];uint8_t faults=0;
    bool ok=false,unstable=false,warn=false,alarm=false;
    for(int i=0;i<3;i++){
      channel[i]=in.channel(i);
      if(channel[i]==Fault)faults|=1<<i;
      ok|=channel[i]==Normal||channel[i]==Unstable;
      unstable|=channel[i]==Unstable;
      warn|=channel[i]==Warning;alarm|=channel[i]==Alarm;
    }
    if(transientId!=None && now-transAt>=duration(p.rules[transientId].hold))transientId=None;
    if(!begun)flash(p,Boot,now);
    else {
      if(in.configured && in.connected!=wasOnline && (in.connected||seenNetwork))
        flash(p,in.connected?Online:Offline,now);
      if(in.mode!=lastMode && (!lastMode||!in.mode))flash(p,in.mode?Started:Finished,now);
      for(int i=0;i<3;i++)if((lastFault&(1<<i)) && channel[i]==Normal)flash(p,Restored,now);
    }
    flash(p,in.feedback,now);
    begun=true;lastFault=faults;lastMode=in.mode;wasOnline=in.connected;seenNetwork|=in.connected;
    const uint8_t hazard=alarm?Alarm:in.critical?Critical:faults?Fault:warn?Warning:None;
    if(hazard!=None || in.updating)transientId=None;
    uint8_t e=hazard;
    if(e==None){
      if(in.updating)e=Updating;
      else if(transientId!=None)e=transientId;
      else if(in.low&&p.rules[Low].power)e=Low;
      else if(unstable&&p.rules[Unstable].power)e=Unstable;
      else if(!ok)e=Waiting;
      else e=in.mode>=1&&in.mode<=3?uint8_t(Heat+in.mode-1):uint8_t(Normal);
    }
    if(e!=current){current=e;since=now;}
    const uint32_t age=now-(transient(e)?transAt:since);
    night=!priority(e)&&p.quiet(in.minute);
    idle=e<=Cool && p.idle && in.idleMs>=pauseMs(p.idle);
    const int scale=idle?0:night?p.nightPct:100;
    for(int i=0;i<7;i++){
      const int z=channel[zone(i)];
      int ev=e;
      if(p.mode==2){
        if(priority(e)&&e!=Critical)ev=priority(z)?z:None;
        else if(e<=Cool || e==Unstable){
          if(z==None)ev=None;
          else if(z==Waiting)ev=Waiting;
          else if(e==Unstable && z!=Unstable)ev=None;
        }
      }
      out[i]=pixel(p,ev,age,i,scale,p.mode==3 && ev<=Cool);
    }
  }
};
}
