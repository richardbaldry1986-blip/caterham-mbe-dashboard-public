#pragma once
#include <Arduino.h>
#include <BLEDevice.h>
#include <BLEClient.h>
#include <BLEScan.h>
#include "motion.hpp"
#include "mini_stream.hpp"
#include "mini_rx.hpp"
#include "radio_policy.hpp"
#if !CONFIG_IDF_TARGET_ESP32C5
#error ToughC5 only
#endif
namespace seven {
static portMUX_TYPE guard=portMUX_INITIALIZER_UNLOCKED;
static MiniStream parser{};
static RxStats stats{};
static uint16_t txHandle=0;
static uint32_t generation=0;
static BLEClient *peer=nullptr;
static void revoke(){
    portENTER_CRITICAL(&guard);
    ++generation;txHandle=0;parser.link(false);
    portEXIT_CRITICAL(&guard);
}
class Events final:public BLEClientCallbacks{
public:
    void onDisconnect(BLEClient*) override {revoke();}
};
static Events events;
// No device identity or location in the display copy.
int speedTenths(){
    portENTER_CRITICAL(&guard);
    int value=parser.speed10(millis());
    portEXIT_CRITICAL(&guard);
    return value;
}
static void consume(uint32_t token,const uint8_t* data,size_t n,size_t first,bool stock){
    const auto now=millis();
    portENTER_CRITICAL(&guard);
    if(token!=generation || !parser.connected){portEXIT_CRITICAL(&guard);return;}
    if(!data || !n || n>512){
        ++stats.discard;parser.wire.len=0;parser.wire.fix.valid=false;
        portEXIT_CRITICAL(&guard);return;
    }
    stats.record(n,first,stock);
    const auto before=parser.checksums;
    const bool whole=n==88 && !parser.wire.len && data[0]==0xb5 && data[1]==0x62;
    portEXIT_CRITICAL(&guard);
    for(size_t i=0;i<n;){
        portENTER_CRITICAL(&guard);
        const bool current=token==generation;
        if(current){
            for(unsigned j=0;j<16 && i<n;++j)parser.feed(data[i++],now);
            if(whole && i==n && parser.checksums!=before)++stats.wholeBad;
        }
        portEXIT_CRITICAL(&guard);
        if(!current)return;
    }
}
static int miniEvent(ble_gap_event* event,void* arg){
    // Only consume our own notification. Preserve all library lifecycle events.
    if(event->type!=BLE_GAP_EVENT_NOTIFY_RX)return BLEClient::handleGAPEvent(event,arg);
    auto& rx=event->notify_rx;
    auto* client=static_cast<BLEClient*>(arg);
    if(rx.indication || !client->isConnected() || rx.conn_handle!=client->getConnId())
        return BLEClient::handleGAPEvent(event,arg);
    portENTER_CRITICAL(&guard);
    const auto token=generation;
    const bool match=txHandle && txHandle==rx.attr_handle;
    portEXIT_CRITICAL(&guard);
    if(!match)return BLEClient::handleGAPEvent(event,arg);
    uint8_t bytes[512];
    auto n=collectMini(rx.om,[](os_mbuf* p){return SLIST_NEXT(p,om_next);},bytes);
    consume(token,bytes,n,rx.om?rx.om->om_len:0,false);
    return 0;
}
static bool subscribe(BLEAdvertisedDevice& device){
    if(!peer)peer=BLEDevice::createClient();
    if(!peer)return false;
    peer->setClientCallbacks(&events);
    if(!peer->connect(device.getAddress(),device.getAddressType(),6000))return false;
    // 25 Hz produces a new frame every 40 ms. Ask once per connection
    // for 7.5–15 ms if slower. A declined request never gates reception.
    ble_gap_conn_desc initial{};
    if(!ble_gap_conn_find(peer->getConnId(),&initial) && initial.conn_itvl>12)
        peer->updateConnParams(6,12,0,initial.supervision_timeout);
    // Rediscover handles after a new connection, even when reusing the client.
    peer->getServices();
    auto service=peer->getService("6e400001-b5a3-f393-e0a9-e50e24dcca9e");
    auto tx=service?service->getCharacteristic("6e400003-b5a3-f393-e0a9-e50e24dcca9e"):nullptr;
    if(!tx || !tx->canNotify())return false;
    portENTER_CRITICAL(&guard);
    const uint32_t token=++generation;
    parser.link(true);
    txHandle=tx->getHandle();
    portEXIT_CRITICAL(&guard);
    // Keep the library subscription for descriptor setup and as a fallback
    // if the native callback cannot be installed on this connection.
    ble_gap_set_event_cb(peer->getConnId(),miniEvent,peer);
    return tx->subscribe(true,[token](BLERemoteCharacteristic*,uint8_t* p,size_t n,bool notify){
        if(notify)consume(token,p,n,n,true);
    },true) && peer->isConnected();
}
}
