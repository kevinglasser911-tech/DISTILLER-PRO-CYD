#pragma once
// V25.7 web appearance, separate from measurement/display settings.
static bool appearanceValid257(const String& raw){
 if(!raw.length())return true; if(raw.length()>384)return false;
 static const uint32_t bounds[][2]={{0,8},{0,2},{0,1},{0,1},{0,2},{0,1},{0,1},{0,3},{1,2},{25,100},{0,2},{0,24},{0,2},{0,16777216},{0,16777215},{0,16777215},{0,16777215},{0,1},{0,1},{0,1},{0,1},{220,500},{1,5},{0,1},{0,1},{0,1},{0,1},{0,1},{0,6},{0,3},{0,1},{1,7},{0,5},{0,3},{0,8},{0,8},{0,8}};
 size_t pos=0; for(size_t i=0;i<sizeof(bounds)/sizeof(bounds[0]);++i){
  if(pos>=raw.length())return false; uint32_t n=0;uint8_t digits=0;
  while(pos<raw.length()&&raw[pos]>='0'&&raw[pos]<='9'){if(++digits>8)return false;n=n*10U+(raw[pos++]-'0');}
  if(!digits||n<bounds[i][0]||n>bounds[i][1])return false;
  if(i+1<sizeof(bounds)/sizeof(bounds[0])){if(pos>=raw.length()||raw[pos++]!=',')return false;}
 }
 return pos==raw.length();
}
static String appearanceRead257(){Preferences p;if(!p.begin("dp25-ui",true))return String();String raw=p.getString("appearance","");p.end();return appearanceValid257(raw)?raw:String();}
static bool appearanceWrite257(const String& raw){if(!appearanceValid257(raw))return false;nvs_handle_t h;esp_err_t err=nvs_open("dp25-ui",NVS_READWRITE,&h);if(err==ESP_OK){if(raw.length())err=storageString118(h,"appearance",raw.c_str());else{err=nvs_erase_key(h,"appearance");if(err==ESP_ERR_NVS_NOT_FOUND)err=ESP_OK;else if(err==ESP_OK)err=nvs_commit(h);}nvs_close(h);}if(err!=ESP_OK)storageFailure118("NVS appearance",err);return err==ESP_OK;}
static void appearanceRoutes257(){
 webServer.on("/api/appearance",HTTP_GET,[](){snprintf(loopCurrentHttpUri,sizeof(loopCurrentHttpUri),"%s","/api/appearance");webServer.sendHeader("Cache-Control","no-store");String raw=appearanceRead257();webServer.send(200,"application/json",String("{\"data\":\"")+raw+"\"}");});
 webServer.on("/api/appearance",HTTP_POST,[](){snprintf(loopCurrentHttpUri,sizeof(loopCurrentHttpUri),"%s","/api/appearance");if(!requireUiRequest())return;if(!webServer.hasArg("data")||!appearanceValid257(webServer.arg("data"))){webServer.send(400,"application/json","{\"ok\":false}");return;}bool ok=appearanceWrite257(webServer.arg("data"));if(ok)++configEpoch;if(ok)webServer.send(200,"application/json","{\"ok\":true}");else storageReply118();});
}
