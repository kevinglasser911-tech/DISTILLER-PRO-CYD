#pragma once
#include <atomic>
#include <memory>
#include <utility>
#include <ctype.h>
#include <strings.h>
#include <esp_http_client.h>
#include <esp_tls.h>
#include <sdkconfig.h>
#include <mbedtls/x509.h>
#if defined(CONFIG_MBEDTLS_CERTIFICATE_BUNDLE) && CONFIG_MBEDTLS_CERTIFICATE_BUNDLE
#include <esp_crt_bundle.h>
#endif
#include <cJSON.h>
#include <mbedtls/md.h>
#include "online_ca.h"
#include "online_array107.h"
#include "online_repo111.h"

// Only the Arduino loop manages job lifecycle, settings and boot selection.
// A short-lived worker performs HTTPS and writes the inactive application slot.
static char onlineRepo[onlineRepoCapacity]="kevinglasser911-tech/DISTILLER-PRO";
static char onlineReleaseUrl[200]="https://api.github.com/repos/kevinglasser911-tech/DISTILLER-PRO/releases?per_page=8";
static constexpr unsigned onlineListLimit=12, onlinePageLimit=8;
static constexpr size_t onlineNoteLimit=1024,onlineNotesBudget=2048;
static char onlineAssetPrefix[200]="https://github.com/kevinglasser911-tech/DISTILLER-PRO/releases/download/";
struct OnlineAsset { char version[32],tag[32],sha[65]; uint32_t size; bool available,prerelease; };
struct OnlineRelease : OnlineAsset { std::unique_ptr<char[]> notes; bool notesTruncated=false; };
struct OnlineCatalog { OnlineRelease items[onlineListLimit]; unsigned count=0,scanned=0,skipped=0; bool partial=false,limited=false,complete=false; char skipReason[160]={}; char fallbackReason[128]={}; };
struct OnlineResult { OnlineCatalog catalog; const esp_partition_t* partition; char message[192]; bool ok; };
static OnlineAsset onlineJobRelease={};
static bool onlineCatalogStale=false;
static void onlineClearCatalog(OnlineCatalog& c){for(unsigned i=0;i<onlineListLimit;++i)c.items[i]=OnlineRelease{};c.count=c.scanned=c.skipped=0;c.partial=c.limited=c.complete=false;c.skipReason[0]=0;c.fallbackReason[0]=0;}
static void onlineClearResult(OnlineResult& r){onlineClearCatalog(r.catalog);r.partition=nullptr;r.message[0]=0;r.ok=false;}
static std::atomic<unsigned> onlinePhase{0},onlineScanned{0};
static OnlineCatalog onlineCatalog={};
static OnlineResult onlineResult={};
static std::atomic<bool> onlineDone{false},onlineCancel{false};
static std::atomic<uint32_t> onlineBytes{0},onlineTotal{0};
static bool onlineInstall=false,onlineInitialized=false;
static bool onlinePreparing118=false;static uint32_t onlinePrepareAt118=0;
static uint32_t onlineNext=0,onlineManualNext=0,onlineLastCheckMs=0;
static int onlineLastHttpCode=0,onlineLastJobHttp115=0,onlineLastTls115=0,onlineLastFlags115=0,onlineLastTlsEsp115=0;
static char onlineLastHost115[64]="",onlineLastTrust115[16]="",onlineLastOperation115[12]="";
static uint32_t onlineLastHeapStart115=0,onlineLastHeapSample115=0,onlineLastBlockSample115=0;
// Worker-owned diagnostics are copied only after onlineDone synchronizes the task.
static int onlineJobTls115=0,onlineJobFlags115=0,onlineJobTlsEsp115=0;
static char onlineJobHost115[64]="",onlineJobTrust115[16]="";
static uint32_t onlineJobHeapStart115=0,onlineJobHeapSample115=UINT32_MAX,onlineJobBlockSample115=UINT32_MAX;
static void onlineSample115(){uint32_t h=ESP.getFreeHeap(),b=ESP.getMaxAllocHeap();if(h<onlineJobHeapSample115)onlineJobHeapSample115=h;if(b<onlineJobBlockSample115)onlineJobBlockSample115=b;}
static bool onlineRateLimited=false;
static uint32_t onlineRateEpoch=0;static bool onlineRateNeedsClock=false;
static const char* onlineState="idle";
static char onlineMessage[192]="Проверка ещё не выполнялась";
static void onlineText(char* dst,size_t n,const char* src){if(!src)src="";size_t len=strlen(src);if(len>=n){len=n-1;while(len&&((unsigned char)src[len]&0xc0)==0x80)--len;}memcpy(dst,src,len);dst[len]=0;}
static bool onlineShaValid(const char* s){if(!s||strlen(s)!=64)return false;for(int i=0;i<64;i++)if(!isxdigit((unsigned char)s[i]))return false;return true;}
static bool onlineVersion(const char* tag,char* dst,size_t n){
  if(!tag||(tag[0]!='v'&&tag[0]!='V')||strlen(tag)>24)return false;
  size_t len=strlen(tag);bool c3=false,rc=false;
  for(unsigned i=0;i<2&&len>=3;i++){
    if(!c3&&!strncasecmp(tag+len-3,"-C3",3)){len-=3;c3=true;}
    else if(!rc&&!strncasecmp(tag+len-3,"-RC",3)){len-=3;rc=true;}
    else break;
  }
  const char* p=tag+1;const char* end=tag+len;unsigned groups=0;
  while(p<end){if(!isdigit((unsigned char)*p))return false;const char* start=p;while(p<end&&isdigit((unsigned char)*p))++p;if(p-start>3||(p-start>1&&*start=='0'))return false;++groups;if(p==end)break;if(*p++!='.'||p==end)return false;}
  if(groups<2||groups>3)return false;int written=snprintf(dst,n,"V%.*s-C3",(int)(len-1),tag+1);unsigned a,b,c;return written>0&&(size_t)written<n&&otaParseVersion(dst,a,b,c);
}
static bool onlineParse(const char* data,OnlineRelease& r,const char** reason=nullptr,bool* empty=nullptr,bool* parsed=nullptr,size_t noteBudget=onlineNoteLimit){
  r={};if(empty)*empty=false;if(parsed)*parsed=false;auto fail=[&](const char* msg){if(reason)*reason=msg;return false;};
  cJSON* root=cJSON_ParseWithOpts(data,nullptr,1);if(!root)return fail("GitHub: повреждённый JSON релиза");
  auto reject=[&](const char* msg){cJSON_Delete(root);r={};return fail(msg);};
  cJSON* j=root;
  if(cJSON_IsArray(root)){
    if(!root->child){if(empty)*empty=true;if(parsed)*parsed=true;cJSON_Delete(root);return false;}
    if(root->child->next)return reject("GitHub: неожиданный размер страницы релизов");
    j=root->child;
  }else if(empty)return reject("GitHub: ожидался список релизов");
  if(!cJSON_IsObject(j))return reject("GitHub: неверный объект релиза");
  if(parsed)*parsed=true;
  auto get=[](const cJSON* obj,const char* key)->const char*{cJSON* v=cJSON_GetObjectItemCaseSensitive(obj,key);return cJSON_IsString(v)?v->valuestring:nullptr;};
  const char* tag=get(j,"tag_name"),*notes=get(j,"body");
  if(!cJSON_IsFalse(cJSON_GetObjectItemCaseSensitive(j,"draft")))return reject("GitHub: черновик (Draft)");
  cJSON* pre=cJSON_GetObjectItemCaseSensitive(j,"prerelease");
  if(!cJSON_IsFalse(pre)&&!cJSON_IsTrue(pre))return reject("GitHub: неверный признак Pre-release");
  if(!onlineVersion(tag,r.version,sizeof(r.version)))return reject("GitHub: неверный тег (v1.1.3, V1.1.3-C3, V1.1.3-RC)");
  size_t tagLen=strlen(tag);r.prerelease=cJSON_IsTrue(pre)||(tagLen>=3&&!strcasecmp(tag+tagLen-3,"-RC"))||(tagLen>=6&&!strcasecmp(tag+tagLen-6,"-RC-C3"));
  if(r.prerelease)return reject("GitHub: тестовый релиз");

  cJSON* assets=cJSON_GetObjectItemCaseSensitive(j,"assets");unsigned matches=0;
  if(cJSON_IsArray(assets))for(cJSON* a=assets->child;a;a=a->next){
    const char* name=get(a,"name");if(!name)continue;
    if(rcArchive116(name))r.prerelease=true;
    if(strcmp(name,"DISTILLER_Pro.ino.bin"))continue;
    if(++matches>1)return reject("GitHub: несколько BIN с одинаковым именем");
    const char* url=get(a,"browser_download_url"),*digest=get(a,"digest"),*state=get(a,"state");
    cJSON* sz=cJSON_GetObjectItemCaseSensitive(a,"size"),*digestItem=cJSON_GetObjectItemCaseSensitive(a,"digest");char expected[384];snprintf(expected,sizeof(expected),"%s%s/DISTILLER_Pro.ino.bin",onlineAssetPrefix,tag);
    if(!url||strncasecmp(url,expected,strlen(onlineAssetPrefix))||strcmp(url+strlen(onlineAssetPrefix),expected+strlen(onlineAssetPrefix)))return reject("GitHub: неверная ссылка на BIN");
    if(!state||strcmp(state,"uploaded"))return reject("GitHub: загрузка BIN в релиз не завершена");
    if(!cJSON_IsNumber(sz)||sz->valuedouble<32768||sz->valuedouble>16777216||sz->valuedouble!=(uint32_t)sz->valuedouble)return reject("GitHub: неверный размер BIN");
    if(digestItem&&!cJSON_IsNull(digestItem)&&!digest)return reject("GitHub: неверный формат SHA-256");
    if(digest&&*digest&&(strncmp(digest,"sha256:",7)||!onlineShaValid(digest+7)))return reject("GitHub: неверный формат SHA-256");
    r.size=(uint32_t)sz->valuedouble;if(digest&&*digest)onlineText(r.sha,sizeof(r.sha),digest+7);
  }
  if(r.prerelease)return reject("GitHub: тестовый релиз");
  if(matches!=1)return reject("GitHub: в релизе нет DISTILLER_Pro.ino.bin");
  r.available=true;onlineText(r.tag,sizeof(r.tag),tag);
  if(notes&&*notes){size_t len=strlen(notes),cap=len; if(cap>onlineNoteLimit)cap=onlineNoteLimit;if(cap>noteBudget)cap=noteBudget;
    if(cap){r.notes.reset(new(std::nothrow) char[cap+1]);if(r.notes)onlineText(r.notes.get(),cap+1,notes);}
    r.notesTruncated=!r.notes||strlen(r.notes.get())<len;}
  cJSON_Delete(root);if(reason)*reason=nullptr;return true;
}
struct OnlineHeaders { String location; bool invalid=false; uint32_t retry=0,reset=0; int remaining=-1; };
static OnlineHeaders onlineResponseHeaders; // Only the single worker accesses it.
static uint32_t onlineHeaderNumber(const char* v){if(!v||!*v)return 0;uint64_t n=0;for(;*v;v++){if(*v<'0'||*v>'9')return 0;n=n*10+(*v-'0');if(n>UINT32_MAX)return 0;}return (uint32_t)n;}
static esp_err_t onlineHeaders(esp_http_client_event_t* e){if(e->event_id==HTTP_EVENT_ON_HEADER&&e->header_key&&e->header_value){auto* h=(OnlineHeaders*)e->user_data;const char* k=e->header_key;const char* v=e->header_value;if(!strcasecmp(k,"Location")){if(strlen(v)>4096)h->invalid=true;else h->location=v;}else if(!strcasecmp(k,"Retry-After"))h->retry=onlineHeaderNumber(v);else if(!strcasecmp(k,"X-RateLimit-Reset"))h->reset=onlineHeaderNumber(v);else if(!strcasecmp(k,"X-RateLimit-Remaining")&&(!strcmp(v,"0")||onlineHeaderNumber(v)))h->remaining=(int)onlineHeaderNumber(v);}return ESP_OK;}
static bool onlineHostAllowed(const String& url){return url.startsWith("https://api.github.com/")||url.startsWith("https://github.com/")||url.startsWith("https://release-assets.githubusercontent.com/")||url.startsWith("https://objects.githubusercontent.com/");}
static int onlineHttpStatus=0;
static char onlineNetError[192]={};
static bool onlinePermanentError=false;
static bool onlineTransient(){return !onlinePermanentError&&(onlineHttpStatus<=0||onlineHttpStatus==408||onlineHttpStatus>=500);}
static void onlineFailure(char* dst,size_t n){
  if(onlineHttpStatus==404)onlineText(dst,n,"GitHub: HTTP 404 — релиз или файл не найден");
  else if(onlineHttpStatus==403||onlineHttpStatus==429)onlineText(dst,n,"GitHub: HTTP 403/429 — доступ ограничен. Следующая проверка по таймеру");
  else onlineText(dst,n,onlineNetError[0]?onlineNetError:"Нет ответа GitHub");
}
static esp_http_client_handle_t onlineOpen(String url,int64_t& length){
  onlineHttpStatus=0;onlineNetError[0]=0;onlinePermanentError=false;
  bool usePem=false;
  for(int redirects=0;redirects<6&&!onlineCancel.load();redirects++){
    if(!onlineHostAllowed(url)){onlinePermanentError=true;onlineText(onlineNetError,sizeof(onlineNetError),"GitHub: запрещённый адрес перенаправления");return nullptr;}
    int hostEnd=url.indexOf('/',8);snprintf(onlineJobHost115,sizeof(onlineJobHost115),"%.*s",hostEnd>8?hostEnd-8:0,url.c_str()+8);
    onlineJobTls115=onlineJobFlags115=onlineJobTlsEsp115=0;onlineHttpStatus=0;onlineSample115();
    if(ESP.getFreeHeap()<65000||ESP.getMaxAllocHeap()<24000){onlinePermanentError=true;onlineText(onlineNetError,sizeof(onlineNetError),"HTTPS: мало RAM перед TLS (нужно 65000 / 24000)");return nullptr;}
    OnlineHeaders& h=onlineResponseHeaders;h.location="";h.invalid=false;h.retry=0;h.reset=0;h.remaining=-1;esp_http_client_config_t c={};c.url=url.c_str();c.timeout_ms=15000;c.buffer_size=1024;c.buffer_size_tx=4096;
#if defined(CONFIG_MBEDTLS_CERTIFICATE_BUNDLE) && CONFIG_MBEDTLS_CERTIFICATE_BUNDLE
    if(!usePem){c.crt_bundle_attach=esp_crt_bundle_attach;onlineText(onlineJobTrust115,sizeof(onlineJobTrust115),"IDF bundle");}
    else
#endif
    {c.cert_pem=onlineCa;onlineText(onlineJobTrust115,sizeof(onlineJobTrust115),"PEM roots");}
    c.disable_auto_redirect=true;c.event_handler=onlineHeaders;c.user_data=&h;
    auto client=esp_http_client_init(&c);if(!client){onlinePermanentError=true;onlineText(onlineNetError,sizeof(onlineNetError),"HTTPS: недостаточно памяти для клиента");return nullptr;}
    esp_http_client_set_header(client,"User-Agent","DISTILLER-PRO-ESP32-C3");if(url.startsWith("https://api.github.com/")){esp_http_client_set_header(client,"Accept","application/vnd.github+json");esp_http_client_set_header(client,"X-GitHub-Api-Version","2022-11-28");}esp_http_client_set_header(client,"Accept-Encoding","identity");esp_http_client_set_header(client,"Cache-Control","no-cache");
    esp_err_t err=esp_http_client_open(client,0);onlineSample115();
    if(err==ESP_OK){length=esp_http_client_fetch_headers(client);int code=esp_http_client_get_status_code(client);onlineHttpStatus=code;
      if(code==200&&(length>0||esp_http_client_is_chunked_response(client))){h.location="";return client;}
      if((code==301||code==302||code==303||code==307||code==308)&&!h.invalid&&onlineHostAllowed(h.location)){url=h.location;usePem=false;esp_http_client_close(client);esp_http_client_cleanup(client);continue;}
      if(code==200){onlineHttpStatus=0;onlineText(onlineNetError,sizeof(onlineNetError),"GitHub: неполные заголовки ответа");}
      else snprintf(onlineNetError,sizeof(onlineNetError),"GitHub: HTTP %d — ошибка ответа или перенаправления",code);
    }else{
      int tls=0,flags=0;esp_err_t tlsErr=esp_http_client_get_and_clear_last_tls_error(client,&tls,&flags);
      onlineJobTls115=tls;onlineJobFlags115=flags;onlineJobTlsEsp115=(int)tlsErr;
      const bool certError=flags||tls==MBEDTLS_ERR_X509_CERT_VERIFY_FAILED||tls==-MBEDTLS_ERR_X509_CERT_VERIFY_FAILED;
      if(certError){
#if defined(CONFIG_MBEDTLS_CERTIFICATE_BUNDLE) && CONFIG_MBEDTLS_CERTIFICATE_BUNDLE
        if(!usePem){esp_http_client_close(client);esp_http_client_cleanup(client);usePem=true;onlineSample115();continue;}
#endif
        onlinePermanentError=true;snprintf(onlineNetError,sizeof(onlineNetError),"TLS %s: сертификат не прошёл проверку (flags 0x%x, код %d)",onlineJobHost115,(unsigned)flags,tls);
      }
      #ifdef ESP_ERR_ESP_TLS_CANNOT_RESOLVE_HOSTNAME
      else if(tlsErr==ESP_ERR_ESP_TLS_CANNOT_RESOLVE_HOSTNAME)onlineText(onlineNetError,sizeof(onlineNetError),"DNS: не удалось определить адрес сервера GitHub");
#endif
      else snprintf(onlineNetError,sizeof(onlineNetError),"HTTPS %s: %s, TLS 0x%x/%d",onlineJobHost115,esp_err_to_name(err),(unsigned)tlsErr,tls);
    }
    esp_http_client_close(client);esp_http_client_cleanup(client);return nullptr;
  }onlineText(onlineNetError,sizeof(onlineNetError),"GitHub: превышен предел перенаправлений или операция отменена");return nullptr;
}
static void onlineClose(esp_http_client_handle_t c){if(c){esp_http_client_close(c);esp_http_client_cleanup(c);}}
// Request eight recent releases; on failure use GitHub's canonical latest stable release.
static bool onlineReadCatalogOnce(OnlineResult& result, unsigned pageLimit){
  auto& cat=result.catalog;onlineClearCatalog(cat);onlineScanned.store(0);size_t notesUsed=0;
  const bool latestOnly=pageLimit==1;
  String url=String(onlineReleaseUrl); if(latestOnly){url.remove(url.lastIndexOf('?'));url+="/latest";} int64_t len=0;auto client=onlineOpen(url,len);if(!client){cat.partial=true;onlineFailure(result.message,sizeof(result.message));return false;}
  OnlineArray107 stream(2048);bool latestStarted=false,latestEnded=false;if(latestOnly)stream.push('[');char chunk[1024];size_t received=0;bool ok=true;uint32_t started=millis(),lastData=started;const char* failure=nullptr;
  while(ok&&!onlineCancel.load()&&millis()-started<90000UL){
    if(esp_http_client_is_complete_data_received(client))break;
    int got=esp_http_client_read(client,chunk,sizeof(chunk));
    // Zero bytes or EAGAIN do not prove that the entire HTTP body arrived.
    if(got==0||got==-ESP_ERR_HTTP_EAGAIN){if(esp_http_client_is_complete_data_received(client))break;if(millis()-lastData>=20000UL){failure="тайм-аут чтения";ok=false;break;}vTaskDelay(pdMS_TO_TICKS(50));continue;}
    if(got<0){failure="ошибка чтения HTTPS";ok=false;break;}lastData=millis();
    received+=(size_t)got;if(received>1024UL*1024UL){failure="размер HTTP более 1 МБ";ok=false;break;}
    for(int k=0;k<got;k++){
      if(latestOnly){const char c=chunk[k];const bool ws=c==' '||c=='\t'||c=='\r'||c=='\n';if(!latestStarted&&!ws){if(c!='{'){failure="ожидался объект последнего релиза";ok=false;break;}latestStarted=true;}if(latestEnded&&!ws){failure="лишние данные после последнего релиза";ok=false;break;}}
      int state=stream.push(chunk[k]);if(state<0){failure=stream.error();ok=false;break;}if(!state)continue;if(latestOnly)latestEnded=true;
      ++cat.scanned;onlineScanned.store(cat.scanned);if(cat.scanned>pageLimit){failure="слишком много релизов в ответе";ok=false;break;}
      onlineSample115();
      if(ESP.getFreeHeap()<30000||ESP.getMaxAllocHeap()<8000){failure="мало RAM для безопасного разбора JSON";ok=false;break;}
      OnlineRelease r={};const char* why=nullptr;bool parsed=false;
      if(!onlineParse(stream.object(),r,&why,nullptr,&parsed,onlineNotesBudget-notesUsed)){if(!parsed){failure="JSON релиза повреждён или недостаточно RAM";ok=false;break;}++cat.skipped;if(!cat.skipReason[0]&&why)onlineText(cat.skipReason,sizeof(cat.skipReason),why);continue;}
      onlineSample115();r.notesTruncated=r.notesTruncated||stream.notesTruncated();
      unsigned pos=0;while(pos<cat.count&&otaCompareVersion(cat.items[pos].version,r.version)>0)++pos;
      if(pos<cat.count&&otaCompareVersion(cat.items[pos].version,r.version)==0){
        ++cat.skipped;
        // Same numeric firmware marker: prefer the stable publication over RC.
        if(cat.items[pos].prerelease&&!r.prerelease){if(cat.items[pos].notes)notesUsed-=strlen(cat.items[pos].notes.get());if(r.notes)notesUsed+=strlen(r.notes.get());cat.items[pos]=std::move(r);}continue;
      }
      if(pos>=onlineListLimit){cat.limited=true;continue;}
      if(cat.count==onlineListLimit){cat.limited=true;if(cat.items[cat.count-1].notes)notesUsed-=strlen(cat.items[cat.count-1].notes.get());}else ++cat.count;
      for(unsigned i=cat.count-1;i>pos;--i)cat.items[i]=std::move(cat.items[i-1]);
      if(r.notes)notesUsed+=strlen(r.notes.get());cat.items[pos]=std::move(r);
    }vTaskDelay(1);
  }
  if(latestOnly&&latestEnded&&ok&&!failure)stream.push(']');
  const bool completeHttp=esp_http_client_is_complete_data_received(client);
  if(!failure){if(onlineCancel.load())failure="операция отменена";else if(millis()-started>=90000UL&&!completeHttp)failure="общий тайм-аут";else if(!completeHttp)failure="HTTP не завершён";else if(len>0&&received!=(size_t)len)failure="не совпал Content-Length";else if(!stream.done())failure="незавершённый JSON";}
  ok=ok&&!failure&&completeHttp&&stream.done();onlineClose(client);
  cat.partial=!ok;cat.complete=ok;cat.limited=cat.limited||cat.scanned==pageLimit||pageLimit<onlinePageLimit;
  if(!ok){snprintf(result.message,sizeof(result.message),"GitHub: %s (HTTP %d, %lu Б, релизов %u)",failure?failure:"неполный ответ",onlineHttpStatus,(unsigned long)received,cat.scanned);}
  else if(!cat.count){if(cat.skipReason[0])snprintf(result.message,sizeof(result.message),"Нет подходящих стабильных релизов. %s",cat.skipReason);else onlineText(result.message,sizeof(result.message),"GitHub: нет опубликованных релизов");}
  return ok&&cat.count>0;
}
static bool onlineReadCatalog(OnlineResult& result){
  // Fall back to the official /releases/latest object, not the first unordered list item.
  const unsigned sizes[]={onlinePageLimit,1};char firstFailure[128]={};
  for(unsigned attempt=0;attempt<2&&!onlineCancel.load();++attempt){
    if(onlineReadCatalogOnce(result,sizes[attempt])){if(attempt)onlineText(result.catalog.fallbackReason,sizeof(result.catalog.fallbackReason),firstFailure);return true;}
    if(!attempt)onlineText(firstFailure,sizeof(firstFailure),result.message);
    if(result.catalog.complete||onlineResponseHeaders.remaining==0||(!onlineTransient()&&onlineHttpStatus!=200))break;
    if(attempt<1)vTaskDelay(pdMS_TO_TICKS(1000*(attempt+1)));
  }return false;
}
static uint32_t onlineWaitMs(bool ok,int status,uint32_t retry,uint32_t reset,int remaining,uint32_t epoch){
  if(status!=403&&status!=429&&remaining!=0)return ok?60000UL:300000UL;
  uint64_t sec=retry;if(epoch>1700000000UL&&reset>epoch&&(remaining==0||!retry)){uint32_t delta=reset-epoch+2;if(delta>sec)sec=delta;}
  if(!sec)sec=3600;if(sec>86400)sec=86400;return (uint32_t)sec*1000UL;
}
static uint32_t onlineWaitLeft(){if(!onlineManualNext)return 0;int32_t left=(int32_t)(onlineManualNext-millis());return left>0?(uint32_t)left:0;}
static bool onlineDownload(OnlineResult& result){
  const OnlineAsset& release=onlineJobRelease;int64_t len=0;esp_http_client_handle_t client=nullptr;
  for(unsigned attempt=0;attempt<3&&!onlineCancel.load();++attempt){client=onlineOpen(String(onlineAssetPrefix)+release.tag+"/DISTILLER_Pro.ino.bin",len);if(client||!onlineTransient())break;if(attempt<2)vTaskDelay(pdMS_TO_TICKS(1000*(attempt+1)));}
  if(!client){onlineFailure(result.message,sizeof(result.message));return false;}
  const bool sizeMatches=len<=0?esp_http_client_is_chunked_response(client):len==release.size;len=release.size;
  const esp_partition_t* part=esp_ota_get_next_update_partition(nullptr);esp_ota_handle_t handle=0;bool begun=false;
  std::unique_ptr<uint8_t[]> buffer(new(std::nothrow) uint8_t[4096]);mbedtls_md_context_t md;mbedtls_md_init(&md);
  const auto* info=mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);bool ok=sizeMatches&&part&&part!=esp_ota_get_running_partition()&&len>=32768&&len<=part->size&&buffer&&info&&mbedtls_md_setup(&md,info,0)==0&&mbedtls_md_starts(&md)==0;
  onlineText(result.message,sizeof(result.message),"Ошибка размера BIN, памяти или раздела OTA");
  size_t total=0;OtaMarkerScan scan;uint8_t header[36];size_t head=0;uint32_t started=millis();
  if(ok){onlineTotal.store((uint32_t)len);onlineText(result.message,sizeof(result.message),"Загрузка прервана или ошибка записи Flash");}
  while(ok&&total<(size_t)len&&!onlineCancel.load()&&millis()-started<300000UL){
    int got=esp_http_client_read(client,(char*)buffer.get(),(size_t)len-total<4096?(size_t)len-total:4096);if(got<=0){ok=false;break;}
    if(mbedtls_md_update(&md,buffer.get(),got)!=0){ok=false;break;}scan.feed(buffer.get(),got);
    size_t pos=0;if(!begun){while(pos<(size_t)got&&head<sizeof(header))header[head++]=buffer[pos++];if(head==sizeof(header)){
      if(!otaAppHeader(header,sizeof(header))){onlineText(result.message,sizeof(result.message),"Нужен образ приложения ESP32-C3");ok=false;break;}
      if(esp_ota_begin(part,(size_t)len,&handle)!=ESP_OK){ok=false;break;}begun=true;
      if(esp_ota_write(handle,header,sizeof(header))!=ESP_OK){ok=false;break;}
    }}
    if(begun&&pos<(size_t)got&&esp_ota_write(handle,buffer.get()+pos,got-pos)!=ESP_OK){ok=false;break;}
    total+=got;onlineBytes.store(total);if((total/65536)!=((total-got)/65536))onlineSample115();vTaskDelay(1);
  }
  // If a chunked body ended exactly at the expected byte count, consume its
  // terminating chunk/trailer. Reject any additional payload bytes.
  if(ok&&total==(size_t)len&&!esp_http_client_is_complete_data_received(client)&&esp_http_client_is_chunked_response(client)){
    uint8_t extra=0;ok=esp_http_client_read(client,(char*)&extra,1)==0;
  }
  ok=ok&&begun&&!onlineCancel.load()&&total==(size_t)len&&esp_http_client_is_complete_data_received(client);onlineClose(client);
  if(ok){onlinePhase.store(1);uint8_t digest[32];char hex[65];ok=mbedtls_md_finish(&md,digest)==0;if(ok){for(int i=0;i<32;i++)snprintf(hex+i*2,3,"%02x",digest[i]);ok=!release.sha[0]||strcasecmp(hex,release.sha)==0;if(!ok)onlineText(result.message,sizeof(result.message),"SHA-256 не совпадает. Старая прошивка сохранена");}}
  mbedtls_md_free(&md);
  if(ok&&otaCompareVersion(scan.result(),release.version)!=0){ok=false;onlineText(result.message,sizeof(result.message),"Версия внутри BIN не совпадает с тегом GitHub");}
  if(ok){onlinePhase.store(2);esp_err_t err=esp_ota_end(handle);begun=false;ok=err==ESP_OK;if(!ok)onlineText(result.message,sizeof(result.message),"ESP32 отклонил записанный образ");}
  if(begun)esp_ota_abort(handle);
  if(ok){result.partition=part;onlineText(result.message,sizeof(result.message),release.sha[0]?"Образ проверен (SHA-256)":"Образ проверен (без SHA-256 GitHub)");}return ok;
}
static void onlineWorker(void*){
  // Wait for MQTT to leave its network section, without blocking loop().
  uint32_t quietAt=millis();while(haActive116.load()&&!onlineCancel.load()&&millis()-quietAt<12000UL)vTaskDelay(pdMS_TO_TICKS(50));
  if(haActive116.load()||onlineCancel.load()){onlineText(onlineResult.message,sizeof(onlineResult.message),"MQTT занят или операция отменена; повторите позже");onlineDone.store(true);vTaskDelete(nullptr);return;}
  bool leased=false;while(!onlineCancel.load()&&millis()-quietAt<12000UL){if(network117.acquire(NET_OTA117)){leased=true;break;}vTaskDelay(pdMS_TO_TICKS(50));}
  if(!leased){onlineText(onlineResult.message,sizeof(onlineResult.message),"Сетевой диспетчер занят; повторите позже");onlineDone.store(true);vTaskDelete(nullptr);return;}
  // Wait for SNTP in the worker, not in loop(). Never disable TLS verification.
  uint32_t started=millis();while(time(nullptr)<1700000000&&!onlineCancel.load()&&millis()-started<30000UL)vTaskDelay(pdMS_TO_TICKS(250));
  if(time(nullptr)<1700000000||onlineCancel.load())onlineText(onlineResult.message,sizeof(onlineResult.message),"Нет точного времени NTP или операция отменена");
  else if(onlineInstall)onlineResult.ok=onlineDownload(onlineResult);
  else onlineResult.ok=onlineReadCatalog(onlineResult);
  onlineResponseHeaders.location=String();onlineSample115();network117.release(NET_OTA117);onlineDone.store(true);vTaskDelete(nullptr);
}
static bool onlineReadyRam118(){return !ram117.limited&&ESP.getFreeHeap()>=80000&&ESP.getMaxAllocHeap()>=32000;}
static void onlineRamMessage118(){snprintf(onlineMessage,sizeof(onlineMessage),"Недостаточно RAM для HTTPS: %lu / блок %lu байт (нужно 80000 / 32000)",(unsigned long)ESP.getFreeHeap(),(unsigned long)ESP.getMaxAllocHeap());}
static bool onlineLaunch118(){onlinePreparing118=false;onlinePhase.store(0);onlineJobHeapStart115=ESP.getFreeHeap();onlineText(onlineMessage,sizeof(onlineMessage),onlineInstall?"Загрузка прошивки с GitHub…":"Проверка GitHub…");if(xTaskCreate(onlineWorker,"onlineOTA",10240,nullptr,1,nullptr)!=pdPASS){haPause116.store(false);onlineOtaBusy=false;onlineOtaWriting=false;onlineState="error";onlineText(onlineMessage,sizeof(onlineMessage),"Недостаточно RAM для задачи HTTPS");return false;}return true;}
static bool onlineStart(bool install,bool allowNoSha=false,const OnlineRelease* selected=nullptr,bool allowRollback=false){
  if(!install&&onlineWaitLeft()){onlineText(onlineMessage,sizeof(onlineMessage),"GitHub временно ограничил запросы. Попробуйте позже");return false;}
  if(onlineOtaBusy||otaStarted||otaSeen||otaRebootAt){onlineText(onlineMessage,sizeof(onlineMessage),"Уже выполняется обновление");return false;}
  if(cfg.processMode!=0){onlineText(onlineMessage,sizeof(onlineMessage),"Остановите процесс и выберите режим ожидания");return false;}
  if(wifiTrial||webWifiScanStarted||apPendingAction){onlineText(onlineMessage,sizeof(onlineMessage),"Завершается настройка Wi-Fi. Повторите позже");return false;}
  if(WiFi.status()!=WL_CONNECTED){onlineText(onlineMessage,sizeof(onlineMessage),"Нет подключения ESP32 к домашнему Wi-Fi");return false;}
  if(install&&selected&&otaCompareVersion(selected->version,DISTILLER_FIRMWARE_VERSION)<0&&!allowRollback){onlineText(onlineMessage,sizeof(onlineMessage),"Подтвердите откат на предыдущую версию");return false;}
  if(install&&(!selected||!selected->available||!otaCapacity()||selected->size>otaCapacity())){onlineText(onlineMessage,sizeof(onlineMessage),"Релиз не подходит или не выполнены условия OTA (размер, раздел)");return false;}
  if(install&&!selected->sha[0]&&!allowNoSha){onlineText(onlineMessage,sizeof(onlineMessage),"SHA-256 отсутствует: подтвердите установку без контрольной суммы");return false;}
  if(install&&!recoveryOnly&&(eepromBatch||(EEPROM.dirty()&&!persistEeprom()))){onlineText(onlineMessage,sizeof(onlineMessage),"Ошибка записи настроек во Flash. Обновление остановлено");return false;}
  if(time(nullptr)<1700000000)configTime(0,0,"pool.ntp.org","time.google.com","time.cloudflare.com");
  onlineClearResult(onlineResult);onlineJobHeapStart115=ESP.getFreeHeap();onlineJobHeapSample115=onlineJobBlockSample115=UINT32_MAX;onlineJobHost115[0]=onlineJobTrust115[0]=0;onlineJobTls115=onlineJobFlags115=onlineJobTlsEsp115=0;onlinePhase.store(0);onlineScanned.store(0);onlineHttpStatus=0;onlinePermanentError=false;onlineResponseHeaders.retry=onlineResponseHeaders.reset=0;onlineResponseHeaders.remaining=-1;if(install)onlineJobRelease=*selected;onlineInstall=install;onlineDone.store(false);onlineCancel.store(false);onlineBytes.store(0);onlineTotal.store(0);haPause116.store(true);onlineOtaBusy=true;onlineOtaWriting=install;
  onlineState=install?"downloading":"checking";
  onlinePreparing118=true;onlinePrepareAt118=millis();if(haWorkerHandle)haStop117.store(true);onlinePhase.store(3);
  onlineText(onlineMessage,sizeof(onlineMessage),"Режим обслуживания: освобождение RAM и завершение сетевых запросов…");return true;
}
static void onlineSetRepo(const char* repo){snprintf(onlineRepo,sizeof(onlineRepo),"%s",repo);snprintf(onlineReleaseUrl,sizeof(onlineReleaseUrl),"https://api.github.com/repos/%s/releases?per_page=8",onlineRepo);snprintf(onlineAssetPrefix,sizeof(onlineAssetPrefix),"https://github.com/%s/releases/download/",onlineRepo);}
static void onlineInit(){if(onlineInitialized)return;onlineInitialized=true;Preferences p;if(p.begin("dp30-online",true)){onlineRateEpoch=p.getUInt("rateUntil",0);String saved=p.getString("repo",onlineDefaultRepo);char repo[onlineRepoCapacity];if(onlineNormalizeRepo(saved.c_str(),repo,sizeof(repo)))onlineSetRepo(repo);p.end();}onlineNext=millis()+5000UL;
 if(onlineRateEpoch>1700000000UL){uint32_t epoch=(uint32_t)time(nullptr);if(epoch<1700000000UL||onlineRateEpoch>epoch){onlineRateLimited=true;onlineRateNeedsClock=epoch<1700000000UL;uint32_t seconds=onlineRateNeedsClock?3600UL:onlineRateEpoch-epoch;if(seconds>86400UL)seconds=86400UL;onlineManualNext=millis()+seconds*1000UL;onlineNext=onlineManualNext;}}
}
static void onlineTick(){
  onlineInit();
  if(onlineRateNeedsClock&&time(nullptr)>1700000000){onlineRateNeedsClock=false;uint32_t epoch=(uint32_t)time(nullptr);uint32_t seconds=onlineRateEpoch>epoch?onlineRateEpoch-epoch:0;if(seconds>86400UL)seconds=86400UL;onlineManualNext=seconds?millis()+seconds*1000UL:0;onlineNext=seconds?onlineManualNext:millis();onlineRateLimited=seconds!=0;}
  if(onlineManualNext&&!onlineWaitLeft()){onlineManualNext=0;onlineRateLimited=false;}
  if(onlineOtaBusy){
    if(cfg.processMode!=0||wifiTrial||webWifiScanStarted||apPendingAction||WiFi.status()!=WL_CONNECTED)onlineCancel.store(true);
    if(onlinePreparing118){
      if(!onlineCancel.load()&&!tgBusy&&!haWorkerHandle&&!tgJobs&&!tgResults&&network117.owner()==NET_NONE117&&onlineReadyRam118()){if(!onlineLaunch118())onlineNext=millis()+60000UL;return;}
      if(!onlineCancel.load()&&millis()-onlinePrepareAt118<60000UL)return;
      onlinePreparing118=false;onlinePhase.store(0);onlineOtaBusy=false;onlineOtaWriting=false;haPause116.store(false);onlineState="error";onlineNext=millis()+60000UL;
      if(onlineCancel.load())onlineText(onlineMessage,sizeof(onlineMessage),"Подготовка OTA отменена: изменились условия");else if(tgBusy||haWorkerHandle)onlineText(onlineMessage,sizeof(onlineMessage),"Сетевой запрос не завершился. Повторите OTA");else onlineRamMessage118();return;
    }
    if(!onlineDone.load())return;
    onlineOtaBusy=false;onlineOtaWriting=false;haPause116.store(false);
    onlineLastJobHttp115=onlineHttpStatus;onlineLastTls115=onlineJobTls115;onlineLastFlags115=onlineJobFlags115;onlineLastTlsEsp115=onlineJobTlsEsp115;
    onlineText(onlineLastHost115,sizeof(onlineLastHost115),onlineJobHost115);onlineText(onlineLastTrust115,sizeof(onlineLastTrust115),onlineJobTrust115);onlineText(onlineLastOperation115,sizeof(onlineLastOperation115),onlineInstall?"download":"catalog");
    onlineLastHeapStart115=onlineJobHeapStart115;onlineLastHeapSample115=onlineJobHeapSample115==UINT32_MAX?0:onlineJobHeapSample115;onlineLastBlockSample115=onlineJobBlockSample115==UINT32_MAX?0:onlineJobBlockSample115;
    bool ok=onlineResult.ok&&!onlineCancel.load();
    if(onlineInstall){
      if(ok&&otaIdle()&&onlineResult.partition&&esp_ota_set_boot_partition(onlineResult.partition)==ESP_OK){onlineState="rebooting";onlineText(onlineMessage,sizeof(onlineMessage),onlineJobRelease.sha[0]?"Проверено SHA-256. Перезапуск":"Образ принят без SHA-256 GitHub. Перезапуск");char event[112];snprintf(event,sizeof(event),"OTA: %s → %s%s",DISTILLER_FIRMWARE_VERSION,onlineJobRelease.version,onlineJobRelease.sha[0]?"":" (без SHA-256 GitHub)");addWebEvent(event,onlineJobRelease.sha[0]?0:1);haPause116.store(true);otaRebootAt=millis()+1500UL;return;}
      onlineState="error";onlineText(onlineMessage,sizeof(onlineMessage),ok?"Условия OTA изменились. Установка отменена":onlineCancel.load()?"Операция отменена":onlineResult.message);addWebEvent("OTA: интернет-обновление не установлено",1);
    }else{
      onlineLastCheckMs=millis();onlineLastHttpCode=onlineHttpStatus;
      if(ok&&(!onlineResult.catalog.partial||onlineResult.catalog.count>=onlineCatalog.count)){
        onlineCatalog=std::move(onlineResult.catalog);onlineCatalogStale=false;int order=otaCompareVersion(onlineCatalog.items[0].version,DISTILLER_FIRMWARE_VERSION);onlineState=order>0?"available":"current";
        if(onlineCatalog.partial){snprintf(onlineMessage,sizeof(onlineMessage),"Список неполный: %u версий. Повторите поиск",onlineCatalog.count);}
        else if(onlineCatalog.fallbackReason[0])onlineText(onlineMessage,sizeof(onlineMessage),"Получен последний стабильный релиз GitHub; полный список недоступен. Причина в деталях ниже");
        else if(onlineCatalog.limited)onlineText(onlineMessage,sizeof(onlineMessage),"Получена первая страница каталога. Остальные релизы проверяйте на GitHub");
        else onlineText(onlineMessage,sizeof(onlineMessage),order>0?"Доступна новая версия":order==0?"Установлена актуальная версия. Можно переустановить":"Новых версий нет. Доступен откат");}
      else{onlineState="error";if(!onlineCancel.load()&&onlineResult.catalog.complete&&!ok){onlineClearCatalog(onlineCatalog);onlineCatalogStale=false;}else onlineCatalogStale=onlineCatalog.count>0;onlineText(onlineMessage,sizeof(onlineMessage),onlineCancel.load()?"Операция отменена":onlineResult.message[0]?onlineResult.message:"Список не получен. Повторите поиск");}
      onlineRateLimited=onlineHttpStatus==403||onlineHttpStatus==429||onlineResponseHeaders.remaining==0;
      uint32_t wait=onlineWaitMs(ok,onlineHttpStatus,onlineResponseHeaders.retry,onlineResponseHeaders.reset,onlineResponseHeaders.remaining,(uint32_t)time(nullptr));
      onlineManualNext=onlineRateLimited?millis()+wait:0;
      uint32_t epoch=(uint32_t)time(nullptr);uint32_t rateEpoch=onlineRateLimited&&epoch>1700000000UL?epoch+wait/1000UL:0;
      if(rateEpoch!=onlineRateEpoch){Preferences p;if(p.begin("dp30-online",false)){if(p.putUInt("rateUntil",rateEpoch)==sizeof(uint32_t))onlineRateEpoch=rateEpoch;p.end();}}
      onlineNext=millis()+(ok&&!onlineCatalogStale&&!onlineCatalog.partial&&!onlineRateLimited?900000UL:wait);
      onlineClearResult(onlineResult);
    }
  }
  static bool wasConnected=false;
  const bool connected=WiFi.status()==WL_CONNECTED;
  if(connected&&!wasConnected&&!onlineOtaBusy&&!onlineWaitLeft())onlineNext=millis()+5000UL;
  // A saved rate-limit deadline cannot be evaluated without wall-clock time.
  // Start SNTP even when Telegram is disabled and the OTA worker is blocked.
  static uint32_t lastRateNtp=0;
  if(connected&&onlineRateNeedsClock&&(!lastRateNtp||millis()-lastRateNtp>=60000UL)){lastRateNtp=millis();configTime(0,0,"pool.ntp.org","time.google.com","time.cloudflare.com");}
  wasConnected=connected;
  // V1.1.21: checking GitHub is manual, no recurring maintenance interruptions.
}
static void onlineSend(int code=200){
  if(!jsonCanQueue115()){jsonBusyReply115();return;}
  const OnlineRelease* latest=onlineCatalog.count?&onlineCatalog.items[0]:nullptr;
  
  bool activeInstall=onlineInstall&&(onlineOtaBusy||strcmp(onlineState,"rebooting")==0);
  const OnlineAsset* shown=activeInstall?&onlineJobRelease:latest;
  size_t capacity=otaCapacity();const OnlineRelease* newer=nullptr;
  for(unsigned i=0;i<onlineCatalog.count;i++){const auto& r=onlineCatalog.items[i];if(!onlineCatalogStale&&otaCompareVersion(r.version,DISTILLER_FIRMWARE_VERSION)>0){newer=&r;break;}}
  const bool summary=onlineOtaBusy||webServer.arg("summary")=="1";const String noteTag=summary?String():webServer.arg("notes");size_t reserve=1536+onlineCatalog.count*380;
  if(!summary)for(unsigned i=0;i<onlineCatalog.count;i++)if(noteTag==onlineCatalog.items[i].tag&&onlineCatalog.items[i].notes)reserve+=strlen(onlineCatalog.items[i].notes.get())+64;
  String j;j.reserve(reserve);j="{\"state\":\"";j+=onlineState;j+="\",\"message\":\"";j+=jsonEscape(onlineMessage);j+="\",\"repo\":\"";j+=onlineRepo;j+="\",\"installed\":\"";j+=DISTILLER_FIRMWARE_VERSION;j+="\",\"version\":\"";if(shown)j+=shown->version;j+="\",\"latestVersion\":\"";if(latest)j+=latest->version;j+="\",\"available\":";j+=newer?"true":"false";j+=",\"noticeVersion\":\"";if(newer)j+=newer->version;j+="\",\"noticeFits\":";j+=(newer&&capacity&&newer->size<=capacity)?"true":"false";j+=",\"capacity\":";j+=String(capacity);j+=",\"autoRollbackSupported\":";j+=otaAutoRollbackSupported116()?"true":"false";j+=",\"lastHttp\":";j+=String(onlineLastHttpCode);j+=",\"lastJobHttp\":";j+=String(onlineLastJobHttp115);j+=",\"lastOperation\":\"";j+=onlineLastOperation115;j+="\",\"lastHost\":\"";j+=onlineLastHost115;j+="\",\"trustStore\":\"";j+=onlineLastTrust115;j+="\",\"tlsCode\":";j+=String(onlineLastTls115);j+=",\"tlsFlags\":";j+=String(onlineLastFlags115);j+=",\"tlsEsp\":";j+=String(onlineLastTlsEsp115);j+=",\"jobHeapStart\":";j+=String(onlineLastHeapStart115);j+=",\"jobHeapSampleMin\":";j+=String(onlineLastHeapSample115);j+=",\"jobBlockSampleMin\":";j+=String(onlineLastBlockSample115);j+=",\"lastCheckAgeSec\":";if(onlineLastCheckMs)j+=String((millis()-onlineLastCheckMs)/1000UL);else j+="null";j+=",\"clockSynced\":";j+=time(nullptr)>1700000000?"true":"false";j+=",\"freeHeap\":";j+=String(ESP.getFreeHeap());j+=",\"maxAlloc\":";j+=String(ESP.getMaxAllocHeap());j+=",\"busy\":";j+=onlineOtaBusy?"true":"false";j+=",\"skipReason\":\"";j+=jsonEscape(onlineCatalog.skipReason);j+="\",\"fallbackReason118\":\"";j+=jsonEscape(onlineCatalog.fallbackReason);j+="\"";j+=",\"bytes\":";j+=String(onlineBytes.load());j+=",\"total\":";j+=String(onlineTotal.load());j+=",\"bootId\":";j+=String(eventBoot);j+=",\"partial\":";j+=onlineCatalog.partial?"true":"false";j+=",\"limited\":";j+=onlineCatalog.limited?"true":"false";j+=",\"stale\":";j+=onlineCatalogStale?"true":"false";j+=",\"scanned\":";j+=String(onlineOtaBusy&&!onlineInstall?onlineScanned.load():onlineCatalog.scanned);j+=",\"skipped\":";j+=String(onlineCatalog.skipped);j+=",\"phase\":";j+=String(onlinePhase.load());j+=",\"retrySeconds\":";j+=String((onlineWaitLeft()+999UL)/1000UL);j+=",\"rateLimited\":";j+=(onlineRateLimited&&onlineWaitLeft())?"true":"false";j+=",\"summary\":";j+=summary?"true":"false";j+=",\"notesTag\":\"";if(!summary)j+=jsonEscape(noteTag.c_str());j+="\",\"releases\":[";
  for(unsigned i=0;i<onlineCatalog.count;i++){const auto& r=onlineCatalog.items[i];if(i)j+=',';j+="{\"tag\":\"";j+=r.tag;j+="\",\"version\":\"";j+=r.version;j+="\",\"prerelease\":";j+=r.prerelease?"true":"false";j+=",\"notes\":\"";if(!summary&&noteTag==r.tag&&r.notes)j+=jsonEscape(r.notes.get());j+="\",\"notesTruncated\":";j+=r.notesTruncated?"true":"false";j+=",\"order\":";j+=String(otaCompareVersion(r.version,DISTILLER_FIRMWARE_VERSION));j+=",\"shaAvailable\":";j+=r.sha[0]?"true":"false";j+=",\"sha\":\"";j+=r.sha;j+="\",\"size\":";j+=String(r.size);j+=",\"fits\":";j+=(capacity&&r.size<=capacity)?"true":"false";j+='}';}
  j+="]}";jsonQueue115(std::move(j),code);
}
static void onlineRoutes(){
  webServer.on("/api/ota/online",HTTP_GET,[](){snprintf(loopCurrentHttpUri,sizeof(loopCurrentHttpUri),"%s","/api/ota/online");onlineInit();onlineSend();});
  webServer.on("/api/ota/online",HTTP_POST,[](){snprintf(loopCurrentHttpUri,sizeof(loopCurrentHttpUri),"%s","/api/ota/online");// Cancellation is allowed only during preparation or catalog read, never after install launch.
    if(webServer.arg("action")=="cancel"){
      if(!sameOrigin117()||webServer.header("X-Requested-With")!="MoonshineMonitor"){webServer.send(403,"application/json","{\"ok\":false}");return;}
      if(!onlineOtaBusy||(!onlinePreparing118&&onlineInstall)){onlineSend(409);return;}
      onlineCancel.store(true);onlineText(onlineMessage,sizeof(onlineMessage),"Отмена операции…");onlineSend();return;
    }
    if(!requireUiRequest())return;if(!jsonCanQueue115()){jsonBusyReply115();return;}onlineInit();String action=webServer.arg("action");
    if(action=="check"||action=="install"){webServer.send(409,"application/json; charset=utf-8","{\"ok\":false,\"message\":\"Обновите страницу: интернет-OTA теперь через браузер\"}");return;}
    if(action=="repo"){
      if(onlineOtaBusy||otaStarted||otaRebootAt||strcmp(onlineState,"rebooting")==0){onlineSend(409);return;}
      String value=webServer.arg("repo");value.trim();char repo[onlineRepoCapacity];
      if(!onlineNormalizeRepo(value.c_str(),repo,sizeof(repo))){onlineText(onlineMessage,sizeof(onlineMessage),"Укажите публичный репозиторий GitHub: владелец/репозиторий");onlineSend(409);return;}
      if(!strcmp(repo,onlineRepo)){onlineText(onlineMessage,sizeof(onlineMessage),"Сервер уже выбран");onlineSend();return;}
      Preferences p;if(!p.begin("dp30-online",false)){onlineText(onlineMessage,sizeof(onlineMessage),"Не удалось открыть хранилище настроек");onlineSend(500);return;}
      bool ok=p.putString("repo",repo)==strlen(repo)&&p.getString("repo","")==repo;p.end();
      if(!ok){onlineText(onlineMessage,sizeof(onlineMessage),"Не удалось сохранить сервер обновлений");onlineSend(500);return;}
      onlineSetRepo(repo);onlineClearCatalog(onlineCatalog);onlineClearResult(onlineResult);onlineCatalogStale=false;onlineState="idle";
      if(!onlineRateLimited){onlineManualNext=0;onlineNext=millis()+30000UL;}
      onlineText(onlineMessage,sizeof(onlineMessage),"Сервер сохранён. Нажмите «Проверить обновления»");onlineSend();return;
    }
    if(action=="check"&&onlineWaitLeft()){onlineText(onlineMessage,sizeof(onlineMessage),"GitHub временно ограничил запросы. Попробуйте позже");onlineSend(409);return;}
    if(action!="check"&&action!="install"){onlineSend(400);return;}
    if(onlineOtaBusy||strcmp(onlineState,"rebooting")==0){onlineSend(409);return;}
    const OnlineRelease* selected=nullptr;
    if(action=="install"){
      if(webServer.arg("repo")!=onlineRepo){onlineText(onlineMessage,sizeof(onlineMessage),"Сервер изменился. Выберите версию повторно");onlineSend(409);return;}
      if(onlineCatalogStale){onlineText(onlineMessage,sizeof(onlineMessage),"Список устарел. Сначала проверьте обновления повторно");onlineSend(409);return;}
      for(unsigned i=0;i<onlineCatalog.count;i++){const auto& r=onlineCatalog.items[i];if(webServer.arg("tag")==r.tag&&webServer.arg("version")==r.version&&webServer.arg("sha")==r.sha&&webServer.arg("size")==String(r.size)){selected=&r;break;}}
      if(selected&&selected->prerelease){onlineText(onlineMessage,sizeof(onlineMessage),"Тестовые релизы не поддерживаются");onlineSend(409);return;}
      if(!selected){onlineText(onlineMessage,sizeof(onlineMessage),"Список версий изменился. Выберите релиз повторно");onlineSend(409);return;}
    }
    bool ok=onlineStart(action=="install",webServer.arg("allowNoSha")=="1",selected,webServer.arg("allowRollback")=="1");if(!ok)onlineState="error";onlineSend(ok?202:409);
  });
}
