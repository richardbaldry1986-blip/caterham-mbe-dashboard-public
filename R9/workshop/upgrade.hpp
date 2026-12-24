#pragma once
#include "release.hpp"
#include "release_key.hpp"
#include <esp_ota_ops.h>
#include <esp_flash.h>
#include <esp_task_wdt.h>
#include <mbedtls/pk.h>
#include <mbedtls/sha256.h>
#if !CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE || !CONFIG_ESP_TASK_WDT_PANIC
#error Require rollback and watchdog reset
#endif
// Override the core's immediate acceptance, before Arduino setup.
extern "C" bool verifyRollbackLater(){return true;}
namespace release {
static bool trial=false,watch=false;
static uint32_t started=0;
static void reject(){
    esp_ota_mark_app_invalid_rollback_and_reboot();
    esp_restart();
}
static void boot(){
    esp_ota_img_states_t state{};
    if(esp_ota_get_state_partition(esp_ota_get_running_partition(),&state)!=ESP_OK)return;
    if(state==ESP_OTA_IMG_NEW)esp_restart();
    if(state!=ESP_OTA_IMG_PENDING_VERIFY)return;
    trial=true;started=millis();
    if(!esp_ota_check_rollback_is_possible())reject();
    if(esp_task_wdt_status(nullptr)!=ESP_OK){
        if(esp_task_wdt_add(nullptr)!=ESP_OK)reject();
        watch=true;
    }
}
static void health(bool ok){
    static unsigned cycles=0,remaining=0;
    static uint32_t held=0;
    static bool released=false;
    if(!ok || !parked() || millis()-started>=30000 || esp_task_wdt_reset()!=ESP_OK)reject();
    if(!cycles++){
        screen.fillScreen(ink);
        label(10,36,2,mint,ink,marker);
        label(10,80,2,TFT_WHITE,ink,"DISPLAY OK?  CAN OFF");
        screen.fillRoundRect(6,109,308,47,7,amber);
        label(16,125,2,ink,amber,"HOLD 2s TO KEEP UPDATE");
    }
    const unsigned seconds=30-(millis()-started)/1000;
    if(seconds!=remaining){
        remaining=seconds;
        char line[24];
        snprintf(line,sizeof line,"ROLLBACK IN %2u s",seconds);
        label(10,165,2,muted,ink,line);
        if(Serial)Serial.printf("r29 TRIAL CAN=OFF seconds=%u\n",seconds);
    }
    int32_t x,y;
    if(!screen.getTouch(&x,&y)){held=0;released=true;}
    else if(released && cycles>=50 && y>=110 && y<=155){
        if(!held)held=millis();
        if(millis()-held>=2000){
            if(esp_ota_mark_app_valid_cancel_rollback()!=ESP_OK)reject();
            if(watch)esp_task_wdt_delete(nullptr);
            esp_restart();
        }
    }else held=0;
    delay(10);
}
static bool verify(const uint8_t* head,const uint8_t* signature){
    mbedtls_pk_context key;mbedtls_pk_init(&key);
    uint8_t digest[32];
    const bool ok=manifest(head) && !mbedtls_sha256(head,56,digest,0) &&
        !mbedtls_pk_parse_public_key(&key,anchor,sizeof anchor) &&
        !mbedtls_pk_verify(&key,MBEDTLS_MD_SHA256,digest,32,signature,head[56]);
    mbedtls_pk_free(&key);
    return ok;
}
static uint8_t block[4096];
static bool matchFlash(uint32_t address,uint32_t size,const uint8_t* expected){
    mbedtls_sha256_context ctx;
    mbedtls_sha256_init(&ctx);
    bool ok=!mbedtls_sha256_starts(&ctx,0);
    while(size && ok){
        const unsigned n=size>sizeof block?sizeof block:size;
        ok=esp_flash_read(nullptr,block,address,n)==ESP_OK && !mbedtls_sha256_update(&ctx,block,n);
        size-=n;address+=n;
    }
    uint8_t digest[32];
    ok=ok && !mbedtls_sha256_finish(&ctx,digest) && !memcmp(digest,expected,32);
    mbedtls_sha256_free(&ctx);
    return ok;
}
static const esp_partition_t* destination(){
    const auto* here=esp_ota_get_running_partition();
    const auto* next=esp_ota_get_next_update_partition(nullptr);
    esp_ota_img_states_t state{};
    if(!here || !next || esp_ota_get_boot_partition()!=here ||
       esp_ota_get_app_partition_count()!=2 ||
       !layout(here->address,next->address,here->size,next->size) ||
       esp_ota_get_state_partition(here,&state)!=ESP_OK ||
       (state!=ESP_OTA_IMG_VALID && state!=ESP_OTA_IMG_UNDEFINED) ||
       !matchFlash(CONFIG_BOOTLOADER_OFFSET_IN_FLASH,20656,loaderHash) ||
       !matchFlash(CONFIG_PARTITION_TABLE_OFFSET,3072,tableHash))return nullptr;
    return next;
}
}
