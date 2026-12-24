#pragma once
#include "upgrade.hpp"
#include "reconnect.hpp"
#include "trip.hpp"
#include <lwip/sockets.h>
#include <mbedtls/ssl.h>
#include <mbedtls/platform_util.h>
#include <esp_random.h>
namespace transfer {
enum class State {Idle,Listen,Receive,Review,Done,Cancelled,Error,Install,Layout,Signature,Write,Hash};
static std::atomic<State> state{State::Idle};
static std::atomic<bool> cancel{false},approve{false};
static uint8_t key[32],head[57],operation=0;
static uint32_t began;
static int sock=-1;
static mbedtls_ssl_context tls;
static const esp_partition_t* dest=nullptr;
static bool background=false,enrol=false;
static bool active(){return !cancel && parked() && millis()-began<(background?15000u:120000u);}
static void prepare(bool automatic){
    background=automatic;cancel=false;approve=false;state=State::Idle;
    sock=-1;dest=nullptr;began=millis();
}
static int randomBytes(void*,unsigned char* p,size_t n){esp_fill_random(p,n);return 0;}
static int put(void*,const unsigned char* p,size_t n){
    int r=send(sock,p,n,MSG_DONTWAIT);
    return r<0 && (errno==EWOULDBLOCK||errno==EAGAIN)?MBEDTLS_ERR_SSL_WANT_WRITE:r;
}
static int get(void*,unsigned char* p,size_t n){
    int r=recv(sock,p,n,MSG_DONTWAIT);
    return r<0 && (errno==EWOULDBLOCK||errno==EAGAIN)?MBEDTLS_ERR_SSL_WANT_READ:r;
}
static bool again(int r){
    if(r!=MBEDTLS_ERR_SSL_WANT_READ && r!=MBEDTLS_ERR_SSL_WANT_WRITE)return false;
    delay(2);return true;
}
static bool readAll(uint8_t* p,unsigned n){
    while(n && active()){
        int r=mbedtls_ssl_read(&tls,p,n);
        if(again(r))continue;
        if(r<=0)return false;
        p+=r;n-=r;
    }
    return n==0 && active();
}
static bool line(const char* text){
    size_t n=strlen(text);
    while(n && active()){
        int r=mbedtls_ssl_write(&tls,(const uint8_t*)text,n);
        if(again(r))continue;
        if(r<=0)return false;
        text+=r;n-=r;
    }
    return !n;
}
static State logs(){
    char buf[144];
    static trip::History savedLog;
    const bool saved=trip::load(savedLog);
    const auto count=saved?(savedLog.count>trip::capacity?trip::capacity:savedLog.count):0;
    const auto* app=esp_ota_get_running_partition();
    snprintf(buf,sizeof buf,"C5LOG %u %u %u %u %u %u %u\n",unsigned(release::revision),count,
        unsigned(release::destination()!=nullptr),unsigned(app?app->address:0),
        unsigned(resetCause),unsigned(millis()),unsigned(ESP.getFreeHeap()));
    const bool combined=saved && savedLog.version==2;
    if(!line(buf) || !line(combined?
        "ms,rx,rejected,mph10,hz10,battery,satellites,links,pair,reply_us,coolant10,throttle_mv,rpm\n":
        "ms,rx,rejected,mph10,hz10,battery,satellites,links\n"))return State::Error;
    for(unsigned i=0;i<count;++i){
        const auto idx=(savedLog.count-count+i)%trip::capacity;
        auto& v=savedLog.rows[idx];
        snprintf(buf,sizeof buf,"%u,%u,%u,%d,%d,%d,%d,%u\n",unsigned(v.ms),unsigned(v.rx),
            unsigned(v.bad),v.mph10,v.hz10,v.battery,v.sats,unsigned(v.links));
        if(combined){
            auto& e=savedLog.engine[idx];
            const size_t pos=strlen(buf)-1;
            snprintf(buf+pos,sizeof buf-pos,",%u,%u,%d,%u,%u\n",unsigned(e.pair),unsigned(e.replyUs),
                e.coolant10,unsigned(e.mv),unsigned(e.rpm));
        }
        if(!line(buf))return State::Error;
    }
    return line("END\n")?State::Done:State::Error;
}
static State stage(){
    uint8_t sig[72];
    if(!readAll(head,sizeof head) || !release::manifest(head) ||
       !readAll(sig,head[56]) || !release::verify(head,sig))return State::Signature;
    dest=release::destination();
    if(!dest)return State::Layout;
    unsigned left=release::number(head+20);
    esp_ota_handle_t h{};
    if(!active() || esp_ota_begin(dest,OTA_WITH_SEQUENTIAL_WRITES,&h)!=ESP_OK)return State::Write;
    while(left){
        unsigned n=left>sizeof release::block?sizeof release::block:left;
        if(!readAll(release::block,n) || esp_ota_write(h,release::block,n)!=ESP_OK){
            esp_ota_abort(h);return State::Write;
        }
        left-=n;
    }
    if(esp_ota_end(h)!=ESP_OK || !release::matchFlash(dest->address,release::number(head+20),head+24))
        return State::Hash;
    if(!line("STAGED\n"))return State::Error;
    state=State::Review;
    while(active()){
        uint8_t b;
        const int r=mbedtls_ssl_read(&tls,&b,1);
        if(r!=MBEDTLS_ERR_SSL_WANT_READ)return State::Error;
        if(approve && active())return line("APPROVED\n")?State::Install:State::Error;
        delay(20);
    }
    return State::Cancelled;
}
static State serve(int listener,mbedtls_ssl_config& cfg){
    static const int suites[]={MBEDTLS_TLS_PSK_WITH_AES_128_GCM_SHA256,0};
    static const uint8_t identity[]="seven-c5";
    if(mbedtls_ssl_config_defaults(&cfg,MBEDTLS_SSL_IS_SERVER,MBEDTLS_SSL_TRANSPORT_STREAM,MBEDTLS_SSL_PRESET_DEFAULT))return State::Error;
    mbedtls_ssl_conf_ciphersuites(&cfg,suites);
    mbedtls_ssl_conf_rng(&cfg,randomBytes,nullptr);
    mbedtls_ssl_conf_min_tls_version(&cfg,MBEDTLS_SSL_VERSION_TLS1_2);
    mbedtls_ssl_conf_max_tls_version(&cfg,MBEDTLS_SSL_VERSION_TLS1_2);
    if(mbedtls_ssl_conf_psk(&cfg,key,sizeof key,identity,sizeof identity-1) || mbedtls_ssl_setup(&tls,&cfg))return State::Error;
    sockaddr_in addr{};
    addr.sin_family=AF_INET;addr.sin_port=htons(45225);addr.sin_addr.s_addr=INADDR_ANY;
    int reuse=1;
    setsockopt(listener,SOL_SOCKET,SO_REUSEADDR,&reuse,sizeof reuse);
    if(bind(listener,(sockaddr*)&addr,sizeof addr) || listen(listener,1) || fcntl(listener,F_SETFL,O_NONBLOCK)<0)return State::Error;
    state=State::Listen;
    while(background?(!cancel && parked()):active()){
        sock=accept(listener,nullptr,nullptr);
        if(sock>=0)break;
        if(errno!=EWOULDBLOCK && errno!=EAGAIN)return State::Error;
        delay(20);
    }
    if(sock<0)return State::Cancelled;
    if(background)began=millis();
    mbedtls_ssl_set_bio(&tls,nullptr,put,get,nullptr);
    int r;
    do{r=mbedtls_ssl_handshake(&tls);}while(active() && again(r));
    if(r || !active())return State::Error;
    state=State::Receive;
    uint8_t op;
    if(!readAll(&op,1) || !home::permits(background,operation,op))return State::Error;
    if(op=='L'){
        if(enrol && !profile::logKey(true,key))return State::Error;
        return logs();
    }
    if(op=='U')return stage();
    return State::Error;
}
static void worker(void*){
    mbedtls_ssl_config cfg;
    mbedtls_ssl_config_init(&cfg);mbedtls_ssl_init(&tls);
    int listener=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);
    State result=listener<0?State::Error:serve(listener,cfg);
    if(sock>=0){
        if(result==State::Done || result==State::Install)mbedtls_ssl_close_notify(&tls);
        close(sock);
    }
    if(listener>=0)close(listener);
    mbedtls_ssl_free(&tls);mbedtls_ssl_config_free(&cfg);
    mbedtls_platform_zeroize(key,sizeof key);
    state=active()?result:State::Cancelled;
    vTaskDelete(nullptr);
}
}
