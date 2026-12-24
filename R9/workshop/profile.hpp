#pragma once
#include "station_input.hpp"
#include <mbedtls/gcm.h>
#include <mbedtls/platform_util.h>
#include <esp_random.h>
#include <nvs.h>

// Application encryption only. A complete flash dump can include the key.
// Never modify the standard Wi-Fi namespace, eFuses or partition table.
namespace profile {
enum class Status {Empty,Saved,Error};
struct Record {uint8_t nonce[12],body[98],tag[16];};
struct Secret {
    uint8_t key[32]{};
    ~Secret(){mbedtls_platform_zeroize(key,sizeof key);}
};
struct Storage {
    nvs_handle_t h{};
    bool open=false;
    ~Storage(){if(open)nvs_close(h);}
    esp_err_t begin(nvs_open_mode_t mode){
        auto e=nvs_open("seven_wifi",mode,&h);
        open=e==ESP_OK;return e;
    }
    esp_err_t read(const char* name,void* out,size_t len){
        size_t n=len;
        auto e=nvs_get_blob(h,name,out,&n);
        return e==ESP_OK && n!=len?ESP_FAIL:e;
    }
    bool write(const char* name,const void* data,size_t len){
        return nvs_set_blob(h,name,data,len)==ESP_OK && nvs_commit(h)==ESP_OK;
    }
};
inline bool valid(const seven::StationInput& in){
    const auto* d=in.data;
    if(d[0]!=0xa4 || !d[1] || d[1]>32 || d[2]<8 || d[2]>63)return false;
    for(unsigned i=3;i<3u+d[1]+d[2];++i)
        if(!d[i] || (i>=3u+d[1] && (d[i]<32 || d[i]>126)))return false;
    return true;
}
inline bool crypt(bool seal,Secret& s,Record& r,uint8_t* plain,bool log=false){
    static const uint8_t aad[]="K162 wifi profile v1";
    static const uint8_t logAad[]="K162 log pairing v1";
    const auto* context=log?logAad:aad;
    size_t length=log?sizeof logAad:sizeof aad;
    mbedtls_gcm_context ctx;
    mbedtls_gcm_init(&ctx);
    int err=mbedtls_gcm_setkey(&ctx,MBEDTLS_CIPHER_ID_AES,s.key,256);
    if(!err){
        if(seal)err=mbedtls_gcm_crypt_and_tag(&ctx,MBEDTLS_GCM_ENCRYPT,sizeof r.body,
            r.nonce,sizeof r.nonce,context,length,plain,r.body,sizeof r.tag,r.tag);
        else err=mbedtls_gcm_auth_decrypt(&ctx,sizeof r.body,r.nonce,sizeof r.nonce,
            context,length,r.tag,sizeof r.tag,r.body,plain);
    }
    mbedtls_gcm_free(&ctx);
    return err==0;
}
inline Status load(seven::StationInput& in){
    in.clear();
    Storage db;
    auto e=db.begin(NVS_READONLY);
    if(e==ESP_ERR_NVS_NOT_FOUND)return Status::Empty;
    if(e!=ESP_OK)return Status::Error;
    Record rec{};Secret secret;
    e=db.read("entry",&rec,sizeof rec);
    if(e==ESP_ERR_NVS_NOT_FOUND)return Status::Empty;
    if(e!=ESP_OK || db.read("key",secret.key,sizeof secret.key)!=ESP_OK ||
       !crypt(false,secret,rec,in.data) || !valid(in)){
        in.clear();return Status::Error;
    }
    in.n=3+in.data[1]+in.data[2];
    return Status::Saved;
}
// Only after IPv4 assignment with the Wi-Fi radio running for entropy.
inline bool save(seven::StationInput& in){
    if(!valid(in))return false;
    seven::StationInput prior{};
    auto previous=load(prior);
    bool same=previous==Status::Saved && !memcmp(prior.data,in.data,sizeof in.data);
    prior.clear();
    if(same)return true;
    Storage db;Secret secret;Record rec{};
    if(db.begin(NVS_READWRITE)!=ESP_OK)return false;
    auto e=db.read("key",secret.key,sizeof secret.key);
    if(e==ESP_ERR_NVS_NOT_FOUND){
        esp_fill_random(secret.key,sizeof secret.key);
        if(!db.write("key",secret.key,sizeof secret.key))return false;
    }else if(e!=ESP_OK)return false;
    esp_fill_random(rec.nonce,sizeof rec.nonce);
    if(!crypt(true,secret,rec,in.data) || !db.write("entry",&rec,sizeof rec))return false;
    bool ok=load(prior)==Status::Saved && !memcmp(prior.data,in.data,sizeof in.data);
    prior.clear();return ok;
}
// Authenticated USB-assisted enrolment only. Forgetting Wi-Fi revokes this too.
inline bool logKey(bool write,uint8_t* key){
    Storage db;Secret secret;Record rec{};
    if(db.begin(write?NVS_READWRITE:NVS_READONLY)!=ESP_OK ||
       db.read("key",secret.key,sizeof secret.key)!=ESP_OK)return false;
    uint8_t plain[sizeof rec.body]{};
    bool ok;
    if(write){
        memcpy(plain,key,32);
        esp_fill_random(rec.nonce,sizeof rec.nonce);
        ok=crypt(true,secret,rec,plain,true) && db.write("logpair",&rec,sizeof rec);
    }else{
        ok=db.read("logpair",&rec,sizeof rec)==ESP_OK && crypt(false,secret,rec,plain,true);
        if(ok)memcpy(key,plain,32);
    }
    mbedtls_platform_zeroize(plain,sizeof plain);
    return ok;
}
inline bool forget(){
    Storage db;
    auto e=db.begin(NVS_READWRITE);
    return e==ESP_OK && nvs_erase_all(db.h)==ESP_OK && nvs_commit(db.h)==ESP_OK;
}
}
