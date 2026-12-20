#pragma once
// Notifications and read-only interactive bot. Legacy EEPROM offsets remain unchanged.
#include "telegram_bot114.h"
struct TgSettings { uint32_t magic; uint8_t mode, mask; char token[96], chat[24], key[65], relayHost[128]; uint8_t zoneTag; };
// The last byte was alignment padding in V1.1.17. Keep EEPROM and backup layout.
static_assert(sizeof(TgSettings)==320,"Telegram settings layout changed");
static TgSettings tg;
// Tagged quarter-hour offset; zero/legacy padding defaults to Moscow (UTC+03:00).
static int tgZoneQuarter(){return tg.zoneTag>=128&&tg.zoneTag<=232?int(tg.zoneTag)-176:12;}
static const uint32_t TG_MAGIC=0x2357A601;
static const int TG_ADDR=512;
static_assert(TG_ADDR+sizeof(TgSettings)<=RESET_SCHEMA_ADDR,"Telegram EEPROM overflow");
struct TgEvent { uint32_t id, at; uint8_t kind, channel, attempts; char text[120]; };
static TgEvent tgQueue[8];
static uint8_t tgCount=0;
static uint32_t tgSeq=0,tgSent=0,tgDropped=0,tgFailed=0,tgNext=0,tgMaxMs=0;
static const char* tgState="off";
static bool tgClockStarted=false;
static uint32_t tgClockAttempt=0,tgTestId=0,tgRetryWorkerAt=0;
static int tgLastTls=0,tgTestCode=0,tgTestTls=0;
// Probe results: 0 not run, 1 DNS failed, 2 TCP failed, 3 TCP reachable.
static uint8_t tgLastProbe=0,tgTestProbe=0;
static char tgLastIp[16]={},tgTestIp[16]={};
static const char* tgTestState="idle";
// Test channels are independent of real event masks and never change sensor state.
static constexpr uint8_t TG_TEST_MENU126=254, TG_TEST_PLAIN126=255;
static uint8_t tgTestChannel126=TG_TEST_PLAIN126;
static const char* const tgTestTexts126[]={"ТЕСТ · Предупреждение: температура выше порога (пример)","ТЕСТ · Аварийная температура (пример)","ТЕСТ · Потеря связи с датчиком (пример)","ТЕСТ · Возвращение в норму (пример)","ТЕСТ · Низкий заряд аккумулятора (пример)","ТЕСТ · Запуск контроллера (пример)","ТЕСТ · Завершение процесса (пример)"};
static const uint32_t TG_MIN_HEAP=65000,TG_MIN_BLOCK=28000,TG_START_HEAP=TG_MIN_HEAP+10240UL;
static const int TG_RAM_WAIT117=-1001;
static uint32_t tgGeneration=0;
static int tgLastCode=0;
static uint32_t tgHeapAtSend=0;
static bool tgBusy=false;
static std::atomic<bool> tgDone117{false},tgWants117{false};
enum TgOp114 : uint8_t { TG_NOTIFY114, TG_POLL114, TG_PANEL114, TG_ACK114 };
struct TgJob { uint32_t generation,id,offset,message; uint8_t mode,op,command; bool menu; char token[96],chat[24],text[1024],key[65],relayHost[128],callback[96]; };
struct TgResult { uint32_t generation,id,duration,message; int code,tls; uint8_t probe,op,command; bool pollReused; char ip[16]; TgIncoming114 incoming; };
static uint32_t tgBotGeneration114=UINT32_MAX,tgBotOffset114=0,tgBotNext114=0,tgFloodUntil114=0,tgBotActionAt114=0;
static int tgBotCode114=0,tgBotTls128=0;
static uint32_t tgBotLastMs128=0,tgBotMaxMs128=0;
static uint8_t tgBotErrors128=0,tgBotLastOp128=TG_POLL114;
static uint8_t tgBotBurst127=0;
static uint32_t tgLastUpdate127=0;
// Updated in loop() only. The worker reports one completed request via TgResult.
static uint32_t tgPollOk=0,tgPollReused=0;
static uint32_t tgSessionUntil=0,tgActiveUntil=0,tgStageMs[4]={};
static uint32_t tgBotBackoff128(int code){
 if(code==200){tgBotErrors128=0;return tgActiveUntil?500UL:2000UL;}
 if(code==429)return 120000UL;
 if(code==401||code==403||code==404||code==409)return 60000UL;
 if(code==TG_RAM_WAIT117)return 2000UL;
 if(tgBotErrors128<4)++tgBotErrors128;
 return tgBotErrors128==1?5000UL:tgBotErrors128==2?10000UL:tgBotErrors128==3?20000UL:30000UL;
}
// Bit 7 was unused in the persisted mask. Older configurations remain notifications-only.
static constexpr uint8_t TG_BOT_MASK127=128;
static bool tgBotEnabled127(){return tg.mode==1&&(tg.mask&TG_BOT_MASK127)&&tgPrivateId114(tg.chat);}
static uint8_t tgPanelRetries125=0;
static uint32_t tgRamRetry125=0;
static uint8_t tgActiveOp114=TG_NOTIFY114;
static TgIncoming114 tgPending114;
static void tgPanelText114(uint8_t command,char* out,size_t cap);
static QueueHandle_t tgJobs=nullptr,tgResults=nullptr;

static uint8_t tgPriority(uint8_t kind){return kind==1||kind==2?2:kind==0||kind==4||kind==7?1:0;}
static void tgRemove(uint8_t i){if(i>=tgCount)return;if(tgQueue[i].id==tgTestId&&strcmp(tgTestState,"pending")==0)tgTestState="dropped";for(uint8_t j=i+1;j<tgCount;j++)tgQueue[j-1]=tgQueue[j];--tgCount;}
static void tgReset(){memset(&tg,0,sizeof(tg));tg.magic=TG_MAGIC;tg.mask=23;EEPROM.put(TG_ADDR,tg);persistEeprom();tgCount=0;++tgGeneration;tgLastProbe=0;tgLastIp[0]=0;tgTestId=0;tgTestCode=0;tgTestTls=0;tgTestProbe=0;tgTestIp[0]=0;tgTestState="idle";tgState="off";}
static bool tgHostValid(const char* h){
 size_t n=strlen(h); if(n<3||n>=128)return false;
 bool dot=false,letter=false; size_t label=0;
 for(size_t i=0;i<n;i++){unsigned char c=h[i]; if(c=='.'){if(!label||h[i-1]=='-')return false;dot=true;label=0;continue;} if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='-')||(!label&&c=='-')||++label>63)return false;if((c>='a'&&c<='z')||(c>='A'&&c<='Z'))letter=true;}
 return dot&&letter&&label&&h[n-1]!='-';
}
static uint8_t tgPreferred122=1;
static void tgPreferredLoad122(){Preferences p;uint8_t v=1;if(p.begin("dp-tg122",true)){v=p.getUChar("method",1);p.end();}tgPreferred122=tg.mode?tg.mode:(v>=1&&v<=3?v:1);}
static bool tgPreferredSave122(uint8_t method){if(method<1||method>3)return false;Preferences p;if(!p.begin("dp-tg122",false))return false;bool ok=p.getUChar("method",0)==method||p.putUChar("method",method)==1;p.end();if(ok)tgPreferred122=method;return ok;}
static bool tgRecord281(const TgSettings& t){return t.magic==TG_MAGIC&&t.mode<=3&&t.token[95]==0&&t.chat[23]==0&&t.key[64]==0&&t.relayHost[127]==0&&(t.mode!=1||(t.token[0]&&t.chat[0]))&&(t.mode!=2||t.key[0])&&(t.mode!=3||(tgHostValid(t.relayHost)&&strlen(t.key)>=16));}
static void tgLoad(){EEPROM.get(TG_ADDR,tg);bool hadRecord=tgRecord281(tg);if(!hadRecord){TgSettings mirror={};if(safeRead281("tg",&mirror,sizeof(mirror))&&tgRecord281(mirror)){tg=mirror;hadRecord=true;EEPROM.put(TG_ADDR,tg);if(eepromBatch)Serial.println("Telegram mirror loaded; primary write pending");else if(persistEeprom())Serial.println("Telegram restored from mirror");}else{memset(&tg,0,sizeof(tg));tg.magic=TG_MAGIC;tg.mask=23;}}tg.token[95]=0;tg.chat[23]=0;tg.key[64]=0;tg.relayHost[127]=0;if(!tgHostValid(tg.relayHost))memset(tg.relayHost,0,sizeof(tg.relayHost));if(tg.mode==3&&(!tg.relayHost[0]||strlen(tg.key)<16))tg.mode=0;if(hadRecord&&!safeWrite281("tg",&tg,sizeof(tg)))++settingsWriteFailures;tgPreferredLoad122();tgSeq=esp_random()^chipId32();tgState=tg.mode?"ready":"off";}
static uint32_t tgEnqueue(uint8_t kind,uint8_t channel,const char* text){
 if(!tg.mode||(kind<7&&!(tg.mask&(1U<<kind))))return 0;
 for(uint8_t i=0;i<tgCount;i++)if(tgQueue[i].kind==kind&&tgQueue[i].channel==channel&&strcmp(tgQueue[i].text,text)==0)return tgQueue[i].id;
 if(tgCount==8){
  // Manual menu never displaces a real notification. Real notifications may evict a queued menu.
  if(kind==7&&channel==TG_TEST_MENU126){++tgDropped;return 0;}
  uint8_t low=0;bool menuFound=false;
  for(uint8_t i=0;i<tgCount;i++)if(tgQueue[i].kind==7&&tgQueue[i].channel==TG_TEST_MENU126){low=i;menuFound=true;break;}
  if(!menuFound){for(uint8_t i=1;i<tgCount;i++)if(tgPriority(tgQueue[i].kind)<tgPriority(tgQueue[low].kind))low=i;if(tgPriority(tgQueue[low].kind)>tgPriority(kind)){++tgDropped;return 0;}}
  tgRemove(low);++tgDropped;
 }
 TgEvent &e=tgQueue[tgCount++];e.id=++tgSeq;if(!e.id)e.id=++tgSeq;e.at=millis();e.kind=kind;e.channel=channel;e.attempts=0;snprintf(e.text,sizeof(e.text),"%s",text);return e.id;
}
static uint8_t tgPick(){uint8_t best=0;for(uint8_t i=1;i<tgCount;i++){const bool a=tgQueue[i].kind==7&&tgQueue[i].channel==TG_TEST_MENU126,b=tgQueue[best].kind==7&&tgQueue[best].channel==TG_TEST_MENU126;if(a!=b){if(!a)best=i;continue;}if(tgPriority(tgQueue[i].kind)>tgPriority(tgQueue[best].kind)||(tgPriority(tgQueue[i].kind)==tgPriority(tgQueue[best].kind)&&tgQueue[i].kind==7&&tgQueue[i].channel!=TG_TEST_MENU126))best=i;}return best;}
// Confirm transitions for three seconds; no startup-normal or disabled-channel alerts.
static void tgObserve(const int8_t* states,const int8_t* oldStates,uint32_t now){
 (void)oldStates;if(!tg.mode)return;
 static int8_t candidate[3]={-1,-1,-1}, stable[3]={-1,-1,-1};static uint32_t since[3]={0,0,0};
 for(uint8_t c=0;c<3;c++){int8_t st=states[c];if(st<0){candidate[c]=stable[c]=-1;continue;}if(candidate[c]!=st){candidate[c]=st;since[c]=now;continue;}if(st==stable[c]||now-since[c]<3000UL)continue;int8_t prev=stable[c];stable[c]=st;if(st==1&&prev<0)continue;if((prev==0||prev==4)&&(st==2||st==3)){char restored[120];snprintf(restored,sizeof(restored),"%s: СВЯЗЬ ВОССТАНОВЛЕНА",channelName(c));tgEnqueue(3,c,restored);}uint8_t kind=st==3?1:st==2?0:(st==0||st==4)?2:3;char msg[120];if(st>=1&&st<=3)snprintf(msg,sizeof(msg),"%s: %s, %.1f C",channelName(c),st==3?"АВАРИЯ":st==2?"ПРЕДУПРЕЖДЕНИЕ":(prev==0||prev==4)?"СВЯЗЬ ВОССТАНОВЛЕНА":"НОРМА",channelTemperature(c));else snprintf(msg,sizeof(msg),"%s: %s",channelName(c),st==4?"ОШИБКА ЧТЕНИЯ":"НЕТ СВЯЗИ");tgEnqueue(kind,c,msg);}
}
static bool tgValid(const String& v,size_t max,bool token){if(!v.length()||v.length()>=max)return false;for(unsigned i=0;i<v.length();i++){char c=v[i];if(token?!(isalnum((unsigned char)c)||c==':'||c=='_'||c=='-'):!(isalnum((unsigned char)c)||c=='_'||c=='-'))return false;}return true;}
static void tgRoutes(){
 webServer.on("/api/telegram",HTTP_GET,[](){ snprintf(loopCurrentHttpUri,sizeof(loopCurrentHttpUri),"%s","/api/telegram");String j="{\"mode\":"+String(tg.mode)+",\"preferredMode\":"+String(tg.mode?tg.mode:tgPreferred122)+",\"botConfigured\":"+((tg.mask&TG_BOT_MASK127)?"true":"false")+",\"mask\":"+String(tg.mask&127)+",\"tokenSet\":"+(tg.token[0]?"true":"false")+",\"keySet\":"+(tg.key[0]?"true":"false")+",\"chat\":\""+jsonEscape(tg.chat)+"\",\"relayHost\":\""+jsonEscape(tg.relayHost)+"\",\"queued\":"+String(tgCount)+",\"sent\":"+String(tgSent)+",\"failed\":"+String(tgFailed)+",\"dropped\":"+String(tgDropped)+",\"maxMs\":"+String(tgMaxMs)+",\"lastCode\":"+String(tgLastCode)+",\"tlsCode\":"+String(tgLastTls)+",\"testId\":"+String(tgTestId)+",\"testChannel\":"+String(tgTestChannel126)+",\"testCode\":"+String(tgTestCode)+",\"testTls\":"+String(tgTestTls)+",\"probe\":"+String(tgLastProbe)+",\"testProbe\":"+String(tgTestProbe)+",\"resolvedIp\":\""+tgLastIp+"\",\"testIp\":\""+tgTestIp+"\",\"testState\":\""+tgTestState+"\",\"minHeap\":"+String(TG_START_HEAP)+",\"minBlock\":"+String(TG_MIN_BLOCK)+",\"freeHeap\":"+String(ESP.getFreeHeap())+",\"largestBlock\":"+String(ESP.getMaxAllocHeap())+",\"state\":\""+tgState+"\",\"botEnabled\":"+(tgBotEnabled127()?"true":"false")+",\"botCode\":"+String(tgBotCode114)+",\"utcQuarter\":"+String(tgZoneQuarter())+",\"botTls\":"+String(tgBotTls128)+",\"pollOk\":"+String(tgPollOk)+",\"pollReused\":"+String(tgPollReused)+",\"botLastMs\":"+String(tgBotLastMs128)+",\"pollMs\":"+String(tgStageMs[TG_POLL114])+",\"ackMs\":"+String(tgStageMs[TG_ACK114])+",\"panelMs\":"+String(tgStageMs[TG_PANEL114])+",\"botMaxMs\":"+String(tgBotMaxMs128)+",\"botOp\":"+String((tgBusy&&tgActiveOp114!=TG_NOTIFY114?tgActiveOp114:tgBotLastOp128))+",\"botBusy\":"+((tgBusy&&tgActiveOp114!=TG_NOTIFY114)?"true":"false")+"}";webServer.sendHeader("Cache-Control","no-store");webServer.send(200,"application/json",j);});
 webServer.on("/api/telegram",HTTP_POST,[](){ snprintf(loopCurrentHttpUri,sizeof(loopCurrentHttpUri),"%s","/api/telegram");if(!requireUiRequest())return;if(!webServer.hasArg("mode")||!webServer.hasArg("mask")){webServer.send(400,"application/json","{\"ok\":false,\"error\":\"Неполная форма\"}");return;}String mode=webServer.arg("mode"),mask=webServer.arg("mask"),token=webServer.arg("token"),chat=webServer.arg("chat"),key=webServer.arg("key"),host=webServer.arg("relayHost");token.trim();chat.trim();key.trim();host.trim();TgSettings next=tg;next.mode=mode.toInt();next.mask=(mask.toInt()&127)|(tg.mask&TG_BOT_MASK127);if(webServer.hasArg("bot")){if(webServer.arg("bot")=="1")next.mask|=TG_BOT_MASK127;else next.mask&=127;}
 if(webServer.hasArg("utcQuarter")){String zone=webServer.arg("utcQuarter");int q=zone.toInt();if(zone!=String(q)||q< -48||q>56){webServer.send(400,"application/json","{\"ok\":false,\"error\":\"Некорректный часовой пояс\"}");return;}next.zoneTag=(uint8_t)(q+176);}
 if((mode!="0"&&mode!="1"&&mode!="2"&&mode!="3")||(host.length()&&!tgHostValid(host.c_str()))||(token.length()&&!tgValid(token,sizeof(next.token),true))||(key.length()&&(!tgValid(key,sizeof(next.key),false)||key.length()<16))||(chat.length()&&!tgValid(chat,sizeof(next.chat),false))){webServer.send(400,"application/json","{\"ok\":false,\"error\":\"Некорректные данные\"}");return;}
 if(token.length())token.toCharArray(next.token,sizeof(next.token));if(chat.length())chat.toCharArray(next.chat,sizeof(next.chat));if(key.length())key.toCharArray(next.key,sizeof(next.key));if(host.length())host.toCharArray(next.relayHost,sizeof(next.relayHost));if((next.mode==1&&(!next.token[0]||!next.chat[0]))||(next.mode==2&&!next.key[0])||(next.mode==3&&(!tgHostValid(next.relayHost)||strlen(next.key)<16))){webServer.send(400,"application/json","{\"ok\":false,\"error\":\"Заполните данные подключения\"}");return;}
 uint8_t preferred=next.mode?next.mode:(tg.mode?tg.mode:tgPreferred122);
 if(webServer.hasArg("preferredMode")){String v=webServer.arg("preferredMode");if(v!="1"&&v!="2"&&v!="3"){webServer.send(400,"application/json","{\"ok\":false,\"error\":\"Некорректный способ доставки\"}");return;}if(!next.mode)preferred=v.toInt();}
 if((preferred!=tgPreferred122||next.mode!=tg.mode)&&!tgPreferredSave122(preferred)){webServer.send(500,"application/json","{\"ok\":false,\"error\":\"Ошибка сохранения способа доставки\"}");return;}
 if(memcmp(&next,&tg,sizeof(tg))!=0){EEPROM.put(TG_ADDR,next);if(!persistEeprom()){EEPROM.put(TG_ADDR,tg);persistEeprom();webServer.send(500,"application/json","{\"ok\":false,\"error\":\"Ошибка EEPROM\"}");return;}tg=next;tgCount=0;++tgGeneration;tgNext=0;tgLastCode=0;tgLastTls=0;tgLastProbe=0;tgLastIp[0]=0;tgTestId=0;tgTestCode=0;tgTestTls=0;tgTestProbe=0;tgTestIp[0]=0;tgTestState="idle";}tgState=tg.mode?"ready":"off";if(!safeWrite281("tg",&tg,sizeof(tg))){++settingsWriteFailures;webServer.send(500,"application/json","{\"ok\":false,\"error\":\"Настройки записаны, но страховочная копия не сохранена. Повторите сохранение\"}");return;}webServer.send(200,"application/json","{\"ok\":true}");});
 webServer.on("/api/telegram/test",HTTP_POST,[](){ snprintf(loopCurrentHttpUri,sizeof(loopCurrentHttpUri),"%s","/api/telegram/test");if(!requireUiRequest())return;if(!tg.mode){webServer.send(409,"application/json","{\"ok\":false,\"error\":\"Telegram выключен\"}");return;}if(!strcmp(tgTestState,"pending")){webServer.send(409,"application/json","{\"ok\":false,\"error\":\"Дождитесь результата предыдущей проверки\"}");return;}String action=webServer.arg("action");uint8_t channel=TG_TEST_PLAIN126;const char* msg="DISTILLER PRO: тестовое сообщение";if(action=="menu"){if(!tgBotEnabled127()){webServer.send(409,"application/json","{\"ok\":false,\"error\":\"Включите ответы бота и сохраните настройки личного чата\"}");return;}channel=TG_TEST_MENU126;msg="DISTILLER PRO: меню";}else if(action.length()&&action!="message"){if(action.length()!=1||action[0]<'0'||action[0]>'6'){webServer.send(400,"application/json","{\"ok\":false,\"error\":\"Неизвестный тип проверки\"}");return;}channel=action[0]-'0';msg=tgTestTexts126[channel];}uint32_t id=tgEnqueue(7,channel,msg);if(!id){webServer.send(503,"application/json","{\"ok\":false,\"error\":\"Очередь занята аварийными уведомлениями\"}");return;}tgTestId=id;tgTestChannel126=channel;tgTestCode=0;tgTestTls=0;tgTestProbe=0;tgTestIp[0]=0;tgTestState="pending";if(tgLastCode!=429&&!tgBusy)tgNext=0;webServer.send(200,"application/json",String("{\"ok\":true,\"id\":")+String(id)+"}");});
 webServer.on("/api/telegram/next",HTTP_GET,[](){ snprintf(loopCurrentHttpUri,sizeof(loopCurrentHttpUri),"%s","/api/telegram/next");if(tg.mode!=2||!tg.key[0]||webServer.header("X-Thermo-Key")!=tg.key){webServer.send(403,"text/plain","Forbidden");return;}webServer.sendHeader("Cache-Control","no-store");if(!tgCount){webServer.send(200,"application/json","{}");return;}const TgEvent &e=tgQueue[tgPick()];String j="{\"id\":"+String(e.id)+",\"text\":\""+jsonEscape(e.text)+"\"}";webServer.send(200,"application/json",j);});
 webServer.on("/api/telegram/ack",HTTP_POST,[](){ snprintf(loopCurrentHttpUri,sizeof(loopCurrentHttpUri),"%s","/api/telegram/ack");if(tg.mode!=2||!tg.key[0]||webServer.header("X-Thermo-Key")!=tg.key){webServer.send(403,"text/plain","Forbidden");return;}String id=webServer.arg("id");for(uint8_t i=0;i<tgCount;i++)if(id==String(tgQueue[i].id)){if(tgQueue[i].id==tgTestId)tgTestState="sent";tgRemove(i);++tgSent;break;}webServer.send(200,"application/json","{\"ok\":true}");});
}

static const char tgRoot[] PROGMEM = R"CERT(
-----BEGIN CERTIFICATE-----
MIIDxTCCAq2gAwIBAgIBADANBgkqhkiG9w0BAQsFADCBgzELMAkGA1UEBhMCVVMx
EDAOBgNVBAgTB0FyaXpvbmExEzARBgNVBAcTClNjb3R0c2RhbGUxGjAYBgNVBAoT
EUdvRGFkZHkuY29tLCBJbmMuMTEwLwYDVQQDEyhHbyBEYWRkeSBSb290IENlcnRp
ZmljYXRlIEF1dGhvcml0eSAtIEcyMB4XDTA5MDkwMTAwMDAwMFoXDTM3MTIzMTIz
NTk1OVowgYMxCzAJBgNVBAYTAlVTMRAwDgYDVQQIEwdBcml6b25hMRMwEQYDVQQH
EwpTY290dHNkYWxlMRowGAYDVQQKExFHb0RhZGR5LmNvbSwgSW5jLjExMC8GA1UE
AxMoR28gRGFkZHkgUm9vdCBDZXJ0aWZpY2F0ZSBBdXRob3JpdHkgLSBHMjCCASIw
DQYJKoZIhvcNAQEBBQADggEPADCCAQoCggEBAL9xYgjx+lk09xvJGKP3gElY6SKD
E6bFIEMBO4Tx5oVJnyfq9oQbTqC023CYxzIBsQU+B07u9PpPL1kwIuerGVZr4oAH
/PMWdYA5UXvl+TW2dE6pjYIT5LY/qQOD+qK+ihVqf94Lw7YZFAXK6sOoBJQ7Rnwy
DfMAZiLIjWltNowRGLfTshxgtDj6AozO091GB94KPutdfMh8+7ArU6SSYmlRJQVh
GkSBjCypQ5Yj36w6gZoOKcUcqeldHraenjAKOc7xiID7S13MMuyFYkMlNAJWJwGR
tDtwKj9useiciAF9n9T521NtYJ2/LOdYq7hfRvzOxBsDPAnrSTFcaUaz4EcCAwEA
AaNCMEAwDwYDVR0TAQH/BAUwAwEB/zAOBgNVHQ8BAf8EBAMCAQYwHQYDVR0OBBYE
FDqahQcQZyi27/a9BUFuIMGU2g/eMA0GCSqGSIb3DQEBCwUAA4IBAQCZ21151fmX
WWcDYfF+OwYxdS2hII5PZYe096acvNjpL9DbWu7PdIxztDhC2gV7+AJ1uP2lsdeu
9tfeE8tTEH6KRtGX+rcuKxGrkLAngPnon1rpN5+r5N9ss4UXnT3ZJE95kTXWXwTr
gIOrmgIttRD02JDHBHNA7XIloKmf7J6raBKZV8aPEjoJpL1E/QYVN8Gb5DKj7Tjo
2GTzLH4U/ALqn83/B2gX2yKQOC16jdFU8WnjXzPKej17CuPKf1855eJ1usV2GDPO
LPAvTK33sefOT6jEm0pUBsV/fdUID+Ic/n4XuKxe9tQWskMJDE32p2u0mYRlynqI
4uJEvlz36hz1
-----END CERTIFICATE-----
)CERT";
static const char tgRelayRoot[] PROGMEM = R"CERT(
-----BEGIN CERTIFICATE-----
MIIFazCCA1OgAwIBAgIRAIIQz7DSQONZRGPgu2OCiwAwDQYJKoZIhvcNAQELBQAw
TzELMAkGA1UEBhMCVVMxKTAnBgNVBAoTIEludGVybmV0IFNlY3VyaXR5IFJlc2Vh
cmNoIEdyb3VwMRUwEwYDVQQDEwxJU1JHIFJvb3QgWDEwHhcNMTUwNjA0MTEwNDM4
WhcNMzUwNjA0MTEwNDM4WjBPMQswCQYDVQQGEwJVUzEpMCcGA1UEChMgSW50ZXJu
ZXQgU2VjdXJpdHkgUmVzZWFyY2ggR3JvdXAxFTATBgNVBAMTDElTUkcgUm9vdCBY
MTCCAiIwDQYJKoZIhvcNAQEBBQADggIPADCCAgoCggIBAK3oJHP0FDfzm54rVygc
h77ct984kIxuPOZXoHj3dcKi/vVqbvYATyjb3miGbESTtrFj/RQSa78f0uoxmyF+
0TM8ukj13Xnfs7j/EvEhmkvBioZxaUpmZmyPfjxwv60pIgbz5MDmgK7iS4+3mX6U
A5/TR5d8mUgjU+g4rk8Kb4Mu0UlXjIB0ttov0DiNewNwIRt18jA8+o+u3dpjq+sW
T8KOEUt+zwvo/7V3LvSye0rgTBIlDHCNAymg4VMk7BPZ7hm/ELNKjD+Jo2FR3qyH
B5T0Y3HsLuJvW5iB4YlcNHlsdu87kGJ55tukmi8mxdAQ4Q7e2RCOFvu396j3x+UC
B5iPNgiV5+I3lg02dZ77DnKxHZu8A/lJBdiB3QW0KtZB6awBdpUKD9jf1b0SHzUv
KBds0pjBqAlkd25HN7rOrFleaJ1/ctaJxQZBKT5ZPt0m9STJEadao0xAH0ahmbWn
OlFuhjuefXKnEgV4We0+UXgVCwOPjdAvBbI+e0ocS3MFEvzG6uBQE3xDk3SzynTn
jh8BCNAw1FtxNrQHusEwMFxIt4I7mKZ9YIqioymCzLq9gwQbooMDQaHWBfEbwrbw
qHyGO0aoSCqI3Haadr8faqU9GY/rOPNk3sgrDQoo//fb4hVC1CLQJ13hef4Y53CI
rU7m2Ys6xt0nUW7/vGT1M0NPAgMBAAGjQjBAMA4GA1UdDwEB/wQEAwIBBjAPBgNV
HRMBAf8EBTADAQH/MB0GA1UdDgQWBBR5tFnme7bl5AFzgAiIyBpY9umbbjANBgkq
hkiG9w0BAQsFAAOCAgEAVR9YqbyyqFDQDLHYGmkgJykIrGF1XIpu+ILlaS/V9lZL
ubhzEFnTIZd+50xx+7LSYK05qAvqFyFWhfFQDlnrzuBZ6brJFe+GnY+EgPbk6ZGQ
3BebYhtF8GaV0nxvwuo77x/Py9auJ/GpsMiu/X1+mvoiBOv/2X/qkSsisRcOj/KK
NFtY2PwByVS5uCbMiogziUwthDyC3+6WVwW6LLv3xLfHTjuCvjHIInNzktHCgKQ5
ORAzI4JMPJ+GslWYHb4phowim57iaztXOoJwTdwJx4nLCgdNbOhdjsnvzqvHu7Ur
TkXWStAmzOVyyghqpZXjFaH3pO3JLF+l+/+sKAIuvtd7u+Nxe5AW0wdeRlN8NwdC
jNPElpzVmbUq4JUagEiuTDkHzsxHpFKVK7q4+63SM1N95R1NbdWhscdCb+ZAJzVc
oyi3B43njTOQ5yOf+1CceWxG1bQVs5ZufpsMljq4Ui0/1lvh+wjChP4kqKOJ2qxq
4RgqsahDYVvTH9w7jXbyLeiNdd8XM2w9U/t7y0Ff/9yi0GE44Za4rF2LN9d11TPA
mRGunUHBcnWEvgJBQl9nJEiU0Zsnvgc/ubhPgXRR4Xq37Z0j4r7g1SgEEzwxA57d
emyPxgcYxn/eR44/KJ4EBs+lVDR3veyJm+kXQ99b21/+jh5Xos1AnX5iItreGCc=
-----END CERTIFICATE-----
)CERT";
// Limit incoming JSON without trusting Content-Length; HTTPClient decodes chunked bodies.
class TgBody114 : public Stream {
 static constexpr size_t CAP=8192;
 // Empty getUpdates results fit here, including when the server uses chunks.
 char small_[65]={};
 std::unique_ptr<char[]> data_;
 size_t used_=0;
public:
 bool overflow=false,noMemory=false;
 const char* text()const{return data_?data_.get():small_;}
 int available() override{return 0;}int read() override{return -1;}int peek() override{return -1;}void flush() override{}
 size_t write(uint8_t b) override{return write(&b,1);}
 size_t write(const uint8_t* b,size_t n) override{
  if(noMemory||!n)return 0;
  const size_t take=n<CAP-used_?n:CAP-used_;
  if(!data_&&used_+take>=sizeof(small_)){
   if(ESP.getFreeHeap()>=CAP+4096&&ESP.getMaxAllocHeap()>=CAP+1)
    data_.reset(new(std::nothrow) char[CAP+1]);
   if(!data_){noMemory=true;return 0;}
   memcpy(data_.get(),small_,used_);
  }
  char* dst=data_?data_.get():small_;
  memcpy(dst+used_,b,take);used_+=take;dst[used_]=0;
  if(take!=n)overflow=true;
  return take;
 }
};
// Single owner: worker until tgDone117, then loop until the next dispatch.
// Destroy HTTPClient first so its client pointer remains valid during teardown.
struct TgSession {
 WiFiClientSecure client;
 HTTPClient http;
 uint8_t emptyPolls=0;
};
static std::unique_ptr<TgSession> tgSession;
static void tgCloseSession(){tgSession.reset();}
static int tgBotHttp114(const TgJob& job,const char* method,const String& body,TgBody114* reply,int& tls,bool* reused=nullptr){
 if(ESP.getFreeHeap()<TG_MIN_HEAP||ESP.getMaxAllocHeap()<TG_MIN_BLOCK)return TG_RAM_WAIT117;
 if(tgSession&&!tgSession->http.connected())tgCloseSession();
 const bool reuse=bool(tgSession);
 if(reused)*reused=reuse;
 if(!reuse)tgSession.reset(new(std::nothrow) TgSession);
 if(!tgSession)return TG_RAM_WAIT117;
 auto& client=tgSession->client;
 auto& http=tgSession->http;
 String path=String("/bot")+job.token+"/"+method;
 if(reuse){
  if(!http.setURL(path)){tgCloseSession();return -1;}
 }else{
  client.setCACert(tgRoot);client.setHandshakeTimeout(15);
  http.setConnectTimeout(8000);http.setTimeout(12000);http.setReuse(true);
  if(!http.begin(client,String("https://api.telegram.org")+path)){tgCloseSession();return -1;}
 }
 http.addHeader("Content-Type","application/json");int code=http.POST(body);
 if(code<0){char err[96]={};tls=client.lastError(err,sizeof(err));Serial.printf("Telegram HTTPS: HTTP %d, TLS %d (%s)\n",code,tls,err);}
 if(reply&&(code==200||code==400)){
  const int bytes=http.writeToStream(reply);
  if(reply->noMemory)code=TG_RAM_WAIT117;
  else if(bytes<0&&!reply->overflow)code=-2;
 }
 // Keep only fully consumed responses. Never replay a failed POST here.
 if(code!=200||!reply||reply->overflow||job.op==TG_PANEL114)tgCloseSession();
 return code;
}
static int tgAckHttp114(const TgJob& job,int& tls){
 String body=String("{\"callback_query_id\":\"")+jsonEscape(job.callback)+"\"}";
 TgBody114 reply;
 return tgBotHttp114(job,"answerCallbackQuery",body,&reply,tls);
}
static int tgPanelHttp114(const TgJob& job,int& tls){
 String keyboard=TG_KEYBOARD114;keyboard.replace("dp:refresh",tgRefreshData114(job.command));
 String base=String("{\"chat_id\":\"")+jsonEscape(job.chat)+"\",\"text\":\""+jsonEscape(job.text)+"\",\"reply_markup\":"+keyboard;
 if(!job.message)return tgBotHttp114(job,"sendMessage",base+"}",nullptr,tls);
 TgBody114 reply;
 int code=tgBotHttp114(job,"editMessageText",base+",\"message_id\":"+String(job.message)+"}",&reply,tls);
 if(code==400&&strstr(reply.text(),"message is not modified"))return 200;
 // Callback edits never create a second message. /menu creates a new menu explicitly.
 return code;
}
static void tgFinishBotHttp(const TgJob& job,int code,const TgIncoming114& incoming){
  // Only fully consumed, valid empty polls may share an idle connection.
  // Bound its lifetime even if Telegram allows indefinite keep-alive.
  const bool emptyPoll=code==200&&job.op==TG_POLL114&&!incoming.update;
  const bool keepPoll=emptyPoll&&tgSession&&++tgSession->emptyPolls<15;
  const bool callback=job.op==TG_POLL114&&incoming.command&&incoming.callback[0];
  if(code!=200||(!keepPoll&&!callback&&job.op!=TG_ACK114))tgCloseSession();
}

// Worker owns only a copied job. All queue/settings mutations remain in loop().
static void tgWorker(void*) {
 TgJob job;
 {
  if(xQueueReceive(tgJobs,&job,0)!=pdTRUE){network117.release(NET_TG117);vTaskDelete(nullptr);return;}
  uint32_t started=millis(); int code=-1,tls=0; uint8_t probe=0; char ipText[16]={}; TgIncoming114 incoming; bool pollReused=false;
  if(ESP.getFreeHeap()<TG_MIN_HEAP||ESP.getMaxAllocHeap()<TG_MIN_BLOCK)code=TG_RAM_WAIT117;
  else if(job.op==TG_POLL114){
   TgBody114 reply;
   String body=String("{\"offset\":")+String(job.offset)+",\"limit\":1,\"timeout\":0,\"allowed_updates\":[\"message\",\"callback_query\"]}";
   code=tgBotHttp114(job,"getUpdates",body,&reply,tls,&pollReused);
   if(code==200){if(reply.overflow){incoming.update=tgOversizedId114(reply.text());if(!incoming.update)code=-2;}else if(!tgParseUpdate114(reply.text(),job.chat,(uint64_t)time(nullptr),incoming))code=-2;}
  }else if(job.op==TG_ACK114)code=tgAckHttp114(job,tls);
  else if(job.op==TG_PANEL114||job.menu)code=tgPanelHttp114(job,tls);
  else{
   WiFiClientSecure client; if(job.mode==3)client.setCACert(tgRelayRoot);else client.setCACert(tgRoot); client.setHandshakeTimeout(job.mode==3?30:15);
   HTTPClient http; http.setConnectTimeout(job.mode==3?15000:8000); http.setTimeout(job.mode==3?25000:12000);
   String url=job.mode==3?String("https://")+job.relayHost+"/send":String("https://api.telegram.org/bot")+job.token+"/sendMessage";
   if(http.begin(client,url)) {
    http.addHeader("Content-Type","application/json");
    if(job.mode==3)http.addHeader("X-Relay-Key",job.key);
    String body=job.mode==3?String("{\"text\":\"")+jsonEscape(job.text)+"\"}":String("{\"chat_id\":\"")+jsonEscape(job.chat)+"\",\"text\":\""+jsonEscape(job.text)+"\"}";
    code=http.POST(body); if(code<0){char err[96]={};tls=client.lastError(err,sizeof(err));Serial.printf("Telegram HTTPS: HTTP %d, TLS %d (%s)\n",code,tls,err);} http.end();
   }
  }
  // Only after a connection failure, with TLS resources released, probe DNS and TCP.
  // No credentials or application bytes are sent on the plain TCP probe.
  if(code==-1&&job.op==TG_NOTIFY114){
   IPAddress ip;
   if(WiFi.hostByName(job.mode==3?job.relayHost:"api.telegram.org",ip)!=1 || ip==IPAddress(0,0,0,0)) probe=1;
   else {
    snprintf(ipText,sizeof(ipText),"%u.%u.%u.%u",(unsigned)ip[0],(unsigned)ip[1],(unsigned)ip[2],(unsigned)ip[3]);
    WiFiClient tcp; probe=tcp.connect(ip,443,1500)?3:2; tcp.stop();
   }
  }
  tgFinishBotHttp(job,code,incoming);
  TgResult result={};result.pollReused=pollReused;result.generation=job.generation;result.id=job.id;result.duration=millis()-started;result.code=code;result.tls=tls;result.probe=probe;result.op=job.op;result.message=job.message;result.command=job.command;result.incoming=incoming;
  memcpy(result.ip,ipText,sizeof(result.ip));
  memset(&job,0,sizeof(job));
  network117.release(NET_TG117);
  xQueueSend(tgResults,&result,portMAX_DELAY);
  tgDone117.store(true);
 }
 vTaskDelete(nullptr);
}
static void tgWorkerInit(){
 if(tgJobs&&tgResults)return;
 tgJobs=xQueueCreate(1,sizeof(TgJob)); tgResults=xQueueCreate(1,sizeof(TgResult));
 if(!tgJobs||!tgResults){
  if(tgJobs)vQueueDelete(tgJobs); if(tgResults)vQueueDelete(tgResults);
  tgJobs=tgResults=nullptr;
 }
}
static void tgTask(bool allowStart=true){
 tgWants117.store(false);
 // Retire expired deadlines while idle to avoid signed wraparound stalls.
 const uint32_t now127=millis();
 uint32_t* deadlines[]={&tgSessionUntil,&tgActiveUntil,&tgNext,&tgBotNext114,&tgFloodUntil114,&tgBotActionAt114,&tgRamRetry125,&tgRetryWorkerAt};
 for(auto deadline:deadlines)if(*deadline&&(int32_t)(now127-*deadline)>=0)*deadline=0;
 if(!tgBusy&&tgBotGeneration114!=tgGeneration)tgCloseSession();
 if(tgBotGeneration114!=tgGeneration){tgPollOk=tgPollReused=0;tgActiveUntil=0;memset(tgStageMs,0,sizeof(tgStageMs));tgBotGeneration114=tgGeneration;tgBotOffset114=0;tgBotBurst127=0;tgLastUpdate127=millis();tgBotNext114=millis()+1000UL;tgBotCode114=0;tgBotErrors128=0;tgBotTls128=0;tgBotLastMs128=0;tgBotMaxMs128=0;tgBotLastOp128=TG_POLL114;tgFloodUntil114=0;tgBotActionAt114=0;tgPanelRetries125=0;tgRamRetry125=0;tgPending114=TgIncoming114{};}
 static uint32_t lastSessionCheck=0;
 bool justFinished=false;
 TgResult r;
 if(tgDone117.load()&&tgResults&&xQueueReceive(tgResults,&r,0)==pdTRUE){
  tgBusy=false;tgDone117.store(false);justFinished=true;
  if(r.generation!=tgGeneration)tgCloseSession();
  const bool emptyPoll=r.op==TG_POLL114&&r.code==200&&!r.incoming.update;
  tgSessionUntil=millis()+(emptyPoll?3000UL:1000UL);
  vQueueDelete(tgJobs);vQueueDelete(tgResults);tgJobs=tgResults=nullptr;
  if(r.generation==tgGeneration){if(r.op==TG_NOTIFY114)tgBotBurst127=0;else if(tgBotBurst127<255)++tgBotBurst127;}
  if(r.generation==tgGeneration&&r.code==429)tgFloodUntil114=millis()+120000UL;
  if(r.generation==tgGeneration&&r.op!=TG_NOTIFY114){
   tgBotCode114=r.code;tgBotTls128=r.tls;tgBotLastMs128=r.duration;tgBotLastOp128=r.op;if(r.duration>tgBotMaxMs128)tgBotMaxMs128=r.duration;
   tgStageMs[r.op]=r.duration;
   if(r.op==TG_POLL114&&r.code==200&&r.incoming.command)tgActiveUntil=millis()+15000UL;
   tgBotNext114=millis()+tgBotBackoff128(r.code);
   if(r.op==TG_POLL114&&r.code==200){
    ++tgPollOk;
    if(r.pollReused)++tgPollReused;
    if(r.incoming.update){tgBotOffset114=r.incoming.update+1;tgLastUpdate127=millis();}tgPending114=r.incoming;tgPanelRetries125=0;if(r.incoming.update&&!r.incoming.command)tgBotNext114=millis()+250UL;}
   if(r.op==TG_ACK114&&(r.code==401||r.code==403))tgPending114=TgIncoming114{};
   // Retry edits (idempotent) on transient transport errors, and any panel request
   // rejected before delivery (RAM guard / HTTP 429). Never retry ambiguous new sends.
   const bool retryPanel=r.op==TG_PANEL114&&r.command&&(r.code==TG_RAM_WAIT117||r.code==429||(r.message&&(r.code<0||r.code>=500)));
   if(retryPanel&&tgPanelRetries125<2){++tgPanelRetries125;tgPending114=TgIncoming114{};tgPending114.command=r.command;tgPending114.message=r.message;}
   else if(r.op==TG_PANEL114)tgPanelRetries125=0;
   // Give other network jobs a scheduling window between getUpdates, callback acknowledgement and edit.
   tgBotActionAt114=millis()+(retryPanel?(tgPanelRetries125<=1?2000UL:5000UL):30UL);
  }
  else if(r.generation==tgGeneration&&r.code==TG_RAM_WAIT117){tgState="low_ram";tgNext=millis()+15000UL;}
  else if(r.generation==tgGeneration){
   tgLastCode=r.code;tgLastTls=r.tls;tgLastProbe=r.probe;memcpy(tgLastIp,r.ip,sizeof(tgLastIp));if(r.id==tgTestId){tgTestCode=r.code;tgTestTls=r.tls;tgTestProbe=r.probe;memcpy(tgTestIp,r.ip,sizeof(tgTestIp));}if(r.duration>tgMaxMs)tgMaxMs=r.duration;
   const bool permanent=r.code==400||r.code==401||r.code==403||r.code==404||r.code==407;
   const bool menu=r.command==TG_CMD_MENU;
   // Explicit menu failures cannot delay real notifications or consume repeated attempts.
   if(!menu||r.code==429)tgNext=millis()+(r.code==200?1000UL:r.code==429?120000UL:5000UL);
   if(r.code==200){++tgSent;tgState="sent";}else{++tgFailed;tgState="send_failed";}
   if(menu){tgBotCode114=r.code;tgBotTls128=r.tls;tgBotLastMs128=r.duration;tgBotLastOp128=TG_PANEL114;if(r.duration>tgBotMaxMs128)tgBotMaxMs128=r.duration;}
   for(uint8_t i=0;i<tgCount;i++)if(tgQueue[i].id==r.id){
    if(r.code==200){if(r.id==tgTestId)tgTestState="sent";tgRemove(i);}else if(permanent||menu||(tgQueue[i].kind==7?(r.code!=-1||++tgQueue[i].attempts>=2):++tgQueue[i].attempts>=3)){if(r.id==tgTestId)tgTestState="failed";tgRemove(i);++tgDropped;}break;
   }
  }
 }
 // Keep sufficient headroom for the next worker. Never hold an idle TLS
 // session at the expense of an alert, OTA, or a different network owner.
 if(!tgBusy&&tgSession){
  if(!allowStart||!tgSessionUntil||!tgBotEnabled127()||ram117.limited||
     tgCount||network117.owner()!=NET_NONE117||
     WiFi.status()!=WL_CONNECTED||wifiTrial||webWifiScanStarted)tgCloseSession();
  else if(justFinished||uint32_t(now127-lastSessionCheck)>=250U){
   // Avoid an extra heap walk on every iteration of loop().
   lastSessionCheck=now127;
   if(ESP.getFreeHeap()<TG_START_HEAP+4096UL||ESP.getMaxAllocHeap()<TG_MIN_BLOCK)tgCloseSession();
  }
 }
 // Always consume a finished worker, even while OTA reserves the network.
 if(!allowStart){if(!tgBusy&&tgJobs&&tgResults){vQueueDelete(tgJobs);vQueueDelete(tgResults);tgJobs=tgResults=nullptr;}return;}
 if(!tgBusy&&(!tg.mode||tg.mode==2||(!tgCount&&!tgBotEnabled127()))&&tgJobs&&tgResults){vQueueDelete(tgJobs);vQueueDelete(tgResults);tgJobs=tgResults=nullptr;}
 if(!tg.mode){tgState="off";return;}
 if(tgBusy){if(tgActiveOp114==TG_NOTIFY114)tgState="sending";return;}
 for(uint8_t i=0;i<tgCount;){if(millis()-tgQueue[i].at>(tgQueue[i].kind==7?180000UL:1800000UL)){tgRemove(i);++tgDropped;}else ++i;}
 if(tg.mode==2){tgState="gateway";return;}
 const bool bot=tgBotEnabled127();
 // Telegram may choose a new update ID after a week without updates.
 if(bot&&tgBotOffset114&&millis()-tgLastUpdate127>=6UL*24*60*60*1000){tgBotOffset114=0;tgLastUpdate127=millis();}
 const bool pending=bot&&tgPending114.command&&(!tgBotActionAt114||(int32_t)(millis()-tgBotActionAt114)>=0);
 const bool polling=bot&&!tgPending114.command&&(!tgBotNext114||(int32_t)(millis()-tgBotNext114)>=0);
 const bool notifyDue=tgCount&&(!tgNext||(int32_t)(millis()-tgNext)>=0);
 if(!notifyDue&&!pending&&!polling){if(tgCount)tgState="retry_wait";return;}
 if(tgFloodUntil114&&(int32_t)(millis()-tgFloodUntil114)<0){tgState="retry_wait";return;}
 if(WiFi.status()!=WL_CONNECTED||wifiTrial||webWifiScanStarted){tgState="offline";return;}
 if(time(nullptr)<1700000000){if(!tgClockStarted||millis()-tgClockAttempt>=60000UL){configTime(0,0,"pool.ntp.org","time.google.com","time.cloudflare.com");tgClockStarted=true;tgClockAttempt=millis();}tgState="clock";return;}
 if(tgRamRetry125&&(int32_t)(millis()-tgRamRetry125)<0)return;
 tgRamRetry125=0;
 if(ram117.limited){tgRamRetry125=millis()+2000UL;if(tgJobs&&tgResults){vQueueDelete(tgJobs);vQueueDelete(tgResults);tgJobs=tgResults=nullptr;}tgState="low_ram";return;}
 if(ESP.getFreeHeap()<TG_START_HEAP||ESP.getMaxAllocHeap()<TG_MIN_BLOCK){tgRamRetry125=millis()+2000UL;if(tgJobs&&tgResults){vQueueDelete(tgJobs);vQueueDelete(tgResults);tgJobs=tgResults=nullptr;}tgState="low_ram";return;}
 if(!tgJobs||!tgResults){if(!tgRetryWorkerAt||(int32_t)(millis()-tgRetryWorkerAt)>=0){tgWorkerInit();tgRetryWorkerAt=tgJobs?0:millis()+30000UL;}if(!tgJobs||!tgResults){tgState="worker_error";return;}}
 if(ESP.getFreeHeap()<TG_START_HEAP||ESP.getMaxAllocHeap()<TG_MIN_BLOCK){tgRamRetry125=millis()+2000UL;if(tgJobs&&tgResults){vQueueDelete(tgJobs);vQueueDelete(tgResults);tgJobs=tgResults=nullptr;}tgState="low_ram";return;}
 TgJob job={};job.generation=tgGeneration;job.mode=tg.mode;
 memcpy(job.key,tg.key,sizeof(job.key));memcpy(job.relayHost,tg.relayHost,sizeof(job.relayHost));
 memcpy(job.token,tg.token,sizeof(job.token));memcpy(job.chat,tg.chat,sizeof(job.chat));
 const uint8_t selected=notifyDue?tgPick():0;
 // A real alarm takes precedence; a pending interactive reply is not blocked by ordinary notification retries.
 const bool urgent=notifyDue&&tgPriority(tgQueue[selected].kind)==2;
 // A delayed callback must not block an ordinary test or notification.
 if(notifyDue&&(urgent||(!pending&&(!polling||tgBotBurst127>=2)))){uint8_t i=selected;job.id=tgQueue[i].id;job.op=TG_NOTIFY114;job.menu=bot&&tgQueue[i].kind==7&&tgQueue[i].channel==TG_TEST_MENU126;
  if(job.menu){job.command=TG_CMD_MENU;tgPanelText114(TG_CMD_MENU,job.text,sizeof(job.text));}else memcpy(job.text,tgQueue[i].text,sizeof(tgQueue[i].text));
 }else if(pending){job.command=tgPending114.command;job.message=tgPending114.message;
  if(tgPending114.callback[0]){job.op=TG_ACK114;memcpy(job.callback,tgPending114.callback,sizeof(job.callback));}
  else{job.op=TG_PANEL114;tgPanelText114(job.command,job.text,sizeof(job.text));}
 }
 else{job.op=TG_POLL114;job.offset=tgBotOffset114;}

 if(job.op==TG_NOTIFY114)tgCloseSession();
 tgHeapAtSend=ESP.getFreeHeap();
 tgWants117.store(true);
 if(network117.acquire(NET_TG117)){
  tgWants117.store(false);tgDone117.store(false);
  if(xQueueSend(tgJobs,&job,0)==pdTRUE&&xTaskCreate(tgWorker,"telegram",8192,nullptr,1,nullptr)==pdPASS){tgBusy=true;tgActiveOp114=job.op;if(job.op==TG_PANEL114)tgPending114=TgIncoming114{};else if(job.op==TG_ACK114)tgPending114.callback[0]=0;if(job.op==TG_NOTIFY114)tgState="sending";}
  else{xQueueReset(tgJobs);network117.release(NET_TG117);tgState="worker_error";tgRamRetry125=millis()+2000UL;}
 }
 memset(&job,0,sizeof(job));
}
