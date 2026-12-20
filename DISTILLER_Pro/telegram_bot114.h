#pragma once
// Read-only Telegram commands. No credentials, writes, or remote process control.
#include <cJSON.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

enum TgCommand114 : uint8_t { TG_CMD_NONE, TG_CMD_MENU, TG_CMD_STATUS, TG_CMD_TEMP, TG_CMD_BATTERY, TG_CMD_WIFI, TG_CMD_EVENTS, TG_CMD_INFO };
struct TgIncoming114 { uint32_t update=0, message=0; uint8_t command=0; char callback[96]={}; };
static bool tgPrivateId114(const char* s){
 if(!s||!*s||strlen(s)>16||*s=='0')return false;
 uint64_t n=0;for(;*s;s++){if(*s<'0'||*s>'9')return false;n=n*10+(*s-'0');if(n>4503599627370495ULL)return false;}return n>0;
}
static bool tgNumber114(const cJSON* j,uint64_t max,uint64_t& n){
 if(!cJSON_IsNumber(j)||!isfinite(j->valuedouble)||j->valuedouble<1||j->valuedouble>double(max))return false;
 n=(uint64_t)j->valuedouble;return double(n)==j->valuedouble;
}
static const cJSON* tgField114(const cJSON* j,const char* key){return cJSON_GetObjectItemCaseSensitive(j,key);}
static const char* tgString114(const cJSON* j,const char* key){const cJSON* v=tgField114(j,key);return cJSON_IsString(v)?v->valuestring:nullptr;}
static bool tgOwner114(const cJSON* chat,const cJSON* from,const char* owner){
 if(!tgPrivateId114(owner)||!cJSON_IsObject(chat)||!cJSON_IsObject(from))return false;
 const char* type=tgString114(chat,"type");uint64_t chatId=0,fromId=0;
 return type&&!strcmp(type,"private")&&cJSON_IsFalse(tgField114(from,"is_bot"))&&tgNumber114(tgField114(chat,"id"),4503599627370495ULL,chatId)&&tgNumber114(tgField114(from,"id"),4503599627370495ULL,fromId)&&chatId==fromId&&chatId==strtoull(owner,nullptr,10);
}
static uint8_t tgCommand114(const char* s,bool callback){
 if(!s)return TG_CMD_NONE;
 if(!strcmp(s,callback?"dp:menu":"/start")||(!callback&&(!strcmp(s,"/menu")||!strcmp(s,"/help"))))return TG_CMD_MENU;
 if(!strcmp(s,callback?"dp:status":"/status")||(callback&&!strcmp(s,"dp:refresh")))return TG_CMD_STATUS;
 if(!strcmp(s,callback?"dp:temp":"/temp"))return TG_CMD_TEMP;
 if(!strcmp(s,callback?"dp:battery":"/battery"))return TG_CMD_BATTERY;
 if(!strcmp(s,callback?"dp:wifi":"/wifi"))return TG_CMD_WIFI;
 if(!strcmp(s,callback?"dp:events":"/events"))return TG_CMD_EVENTS;
 if(!strcmp(s,callback?"dp:info":"/info"))return TG_CMD_INFO;
 // A normal text message opens the menu. Unknown callback data is ignored.
 return callback?TG_CMD_NONE:TG_CMD_MENU;
}
// Returns true for a valid result including an empty array or unauthorized update.
// Acknowledgement offset advances for all valid updates, including rejected ones.
static bool tgParseUpdate114(const char* json,const char* owner,uint64_t now,TgIncoming114& out){
 out=TgIncoming114{};cJSON* root=cJSON_ParseWithOpts(json,nullptr,1);if(!root)return false;
 const cJSON* list=tgField114(root,"result");bool valid=cJSON_IsTrue(tgField114(root,"ok"))&&cJSON_IsArray(list);
 if(valid&&list->child){
  const cJSON* u=list->child;uint64_t id=0;valid=!u->next&&tgNumber114(tgField114(u,"update_id"),2147483646ULL,id);
  if(valid){out.update=(uint32_t)id;
   const cJSON* cb=tgField114(u,"callback_query");const cJSON* m=cb?tgField114(cb,"message"):tgField114(u,"message");const cJSON* from=tgField114(cb?cb:m,"from");
   if(tgOwner114(tgField114(m,"chat"),from,owner)){
    if(cb){
     const char* data=tgString114(cb,"data");const char* callback=tgString114(cb,"id");uint64_t mid=0;
     uint8_t cmd=tgCommand114(data,true);
     if(cmd&&callback&&*callback&&strlen(callback)<sizeof(out.callback)&&tgNumber114(tgField114(m,"message_id"),2147483647ULL,mid)){
      out.command=cmd;out.message=(uint32_t)mid;memcpy(out.callback,callback,strlen(callback)+1);
     }
    }else{
     uint64_t date=0;const char* text=tgString114(m,"text");
     if(text&&tgNumber114(tgField114(m,"date"),4294967295ULL,date)&&date<=now+60&&now<=date+600)out.command=tgCommand114(text,false);
    }
   }
  }
 }
 cJSON_Delete(root);return valid;
}
// Telegram normally starts each update with update_id. For an oversized response,
// recover only that ID from the exact envelope prefix, never execute a command.
static uint32_t tgOversizedId114(const char* p){
 auto ws=[&](){while(*p==' '||*p=='\n'||*p=='\r'||*p=='\t')++p;};
 auto take=[&](const char* s){ws();size_t n=strlen(s);if(strncmp(p,s,n))return false;p+=n;return true;};
 if(!take("{")||!take("\"ok\"")||!take(":")||!take("true")||!take(",")||!take("\"result\"")||!take(":")||!take("[")||!take("{")||!take("\"update_id\"")||!take(":"))return 0;
 ws();uint64_t n=0;unsigned digits=0;while(*p>='0'&&*p<='9'){if(++digits>10)return 0;n=n*10+(*p++-'0');}ws();return n>0&&n<=2147483646ULL&&(*p==','||*p=='}')?(uint32_t)n:0;
}
static const char TG_KEYBOARD114[] = R"JSON({"inline_keyboard":[[{"text":"📊 Состояние","callback_data":"dp:status"},{"text":"🌡 Температура","callback_data":"dp:temp"}],[{"text":"🔋 Аккумулятор","callback_data":"dp:battery"},{"text":"📶 Wi-Fi","callback_data":"dp:wifi"}],[{"text":"📋 События","callback_data":"dp:events"},{"text":"ℹ️ Об устройстве","callback_data":"dp:info"}],[{"text":"🔄 Обновить данные","callback_data":"dp:refresh"},{"text":"🏠 Меню","callback_data":"dp:menu"}]]})JSON";
// Refresh the currently open page; the menu refresh opens the summary.
static const char* tgRefreshData114(uint8_t command){
 switch(command){case TG_CMD_TEMP:return "dp:temp";case TG_CMD_BATTERY:return "dp:battery";case TG_CMD_WIFI:return "dp:wifi";case TG_CMD_EVENTS:return "dp:events";case TG_CMD_INFO:return "dp:info";default:return "dp:status";}
}
