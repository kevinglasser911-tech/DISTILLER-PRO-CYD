#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdio.h>
// ESP32 app header: magic, segment count, chip ID 0, esp_app_desc magic.
static bool otaAppHeader(const uint8_t* b,size_t n){return n>=36&&b[0]==0xe9&&b[1]>0&&b[1]<=16&&b[12]==0&&b[13]==0&&b[32]==0x32&&b[33]==0x54&&b[34]==0xcd&&b[35]==0xab;}
static bool otaVersionNumber(const char*& p,unsigned& v){
 if(*p<'0'||*p>'9')return false;v=0;do{v=v*10U+unsigned(*p++-'0');if(v>=1000)return false;}while(*p>='0'&&*p<='9');return true;
}
static bool otaParseVersion(const char* s,unsigned& major,unsigned& minor,unsigned& patch,unsigned& revision){
  if(!s || *s++!='V' || !otaVersionNumber(s,major) || *s++!='.' ||
     !otaVersionNumber(s,minor) || *s++!='.' || !otaVersionNumber(s,patch))return false;
  if(strncmp(s,"-CYD",4)!=0)return false;
  s+=4;
  return otaVersionNumber(s,revision) && revision>0 && !*s;
}
static int otaCompareVersion(const char* selected,const char* current){
  unsigned a[4],b[4];
  if(!otaParseVersion(selected,a[0],a[1],a[2],a[3]) ||
     !otaParseVersion(current,b[0],b[1],b[2],b[3]))return -2;
  for(int i=0;i<4;i++)if(a[i]!=b[i])return a[i]<b[i]?-1:1;
  return 0;
}
struct OtaMarkerScan {
 char version[32]={};char candidate[32]={};size_t match=0,used=0;bool capture=false,ambiguous=false;
 void feed(const uint8_t* data,size_t n){static const char prefix[]="DISTILLER_FW_VERSION:";while(n--){const char c=(char)*data++;if(capture){if(c==0){candidate[used]=0;unsigned a,b,d,r;if(otaParseVersion(candidate,a,b,d,r)){if(version[0]&&strcmp(version,candidate)!=0)ambiguous=true;else strcpy(version,candidate);}capture=false;used=0;}else if(used<sizeof(candidate)-1)candidate[used++]=c;else{capture=false;used=0;}continue;}if(c==prefix[match]){if(++match==sizeof(prefix)-1){capture=true;used=0;match=0;}}else match=(c==prefix[0])?1:0;}}
 const char* result()const{return ambiguous?"":version;}
};
