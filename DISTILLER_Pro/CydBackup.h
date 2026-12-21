#pragma once
// Optional companion to full255. Keep the existing EEPROM image unchanged.
struct CydBackup {
  uint64_t device, signals;
  uint32_t magic, options, mask;
  CydCalibration::Matrix touch[2];
  uint32_t crc;

  static const char* key(unsigned i){return i?"land3":"land1";}
  uint32_t checksum()const{return ~crc255(~0U,this,offsetof(CydBackup,crc));}
  bool valid()const{
    if(magic!=0x43594418 || crc!=checksum() || !device || mask>3 ||
       !CydSignals::validConfig(signals) || !CydSignals::validOptions(options))return false;
    for(unsigned i=0;i<2;i++)if(mask&(1U<<i)){
      CydCalibration check;
      check.m=touch[i];
      if(!check.valid() || fabsf(check.m.ux)>4095 || fabsf(check.m.uy)>4095 ||
         fabsf(check.m.vx)>4095 || fabsf(check.m.vy)>4095)return false;
    }
    return true;
  }
  bool read(){
    *this=CydBackup{};
    device=ESP.getEfuseMac();magic=0x43594418;
    signals=cydSignals.config();options=cydSignals.options;
    nvs_handle_t h;
    esp_err_t err=nvs_open("cyd-touch",NVS_READONLY,&h);
    if(err==ESP_OK){
      for(unsigned i=0;i<2;i++){
        size_t n=sizeof(touch[i]);
        err=nvs_get_blob(h,key(i),&touch[i],&n);
        if(err==ESP_ERR_NVS_NOT_FOUND)continue;
        if(err!=ESP_OK||n!=sizeof(touch[i])){nvs_close(h);return false;}
        mask|=1U<<i;
      }
      nvs_close(h);
    }else if(err!=ESP_ERR_NVS_NOT_FOUND)return false;
    crc=checksum();
    return valid();
  }
  String encode()const{
    String out;
    if(!out.reserve(sizeof(*this)*2))return out;
    const char* hex="0123456789abcdef";
    const auto* bytes=reinterpret_cast<const uint8_t*>(this);
    for(size_t i=0;i<sizeof(*this);i++){out+=hex[bytes[i]>>4];out+=hex[bytes[i]&15];}
    return out;
  }
  bool decode(const String& data,uint32_t chip){
    if(data.length()!=sizeof(*this)*2)return false;
    auto* bytes=reinterpret_cast<uint8_t*>(this);
    for(size_t i=0;i<sizeof(*this);i++){
      int hi=hex255(data[2*i]),lo=hex255(data[2*i+1]);
      if(hi<0||lo<0)return false;
      bytes[i]=(hi<<4)|lo;
    }
    return valid() && uint32_t(device)==chip;
  }
  uint32_t localTouchMask()const{return device==ESP.getEfuseMac()?mask:0;}
  // Apply only supplied orientations. On rollback remove a newly created key
  // if that orientation was never calibrated on this device.
  bool write(uint32_t selected)const{
    CydSignals::Stored v{signals,options,0x43594416};
    bool ok=storageBlob119("cyd-alert","signals16",&v,sizeof(v));
    for(unsigned i=0;i<2;i++)if(selected&(1U<<i)){
      if(mask&(1U<<i)){
        ok=storageBlob119("cyd-touch",key(i),&touch[i],sizeof(touch[i]))&&ok;
      }else{
        Preferences p;
        if(!p.begin("cyd-touch",false))ok=false;
        else{if(p.isKey(key(i))&&!p.remove(key(i)))ok=false;p.end();}
      }
    }
    return ok;
  }
};
static_assert(sizeof(CydBackup)==80,"CYD18 backup format");
