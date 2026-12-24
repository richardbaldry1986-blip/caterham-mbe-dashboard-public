#pragma once
// A notification may contain multiple native buffers. Keep their lifetime
// inside the callback. BLE fragment boundaries are independent of GPS frames.
namespace seven {
template<class Block,class Next>
unsigned collectMini(Block* head,Next next,uint8_t (&out)[512]){
    unsigned count=0;
    for(auto b=head;b;b=next(b)){
        if(b->om_len>sizeof(out)-count)return 0;
        if(!b->om_len)continue;
        memcpy(out+count,b->om_data,b->om_len);
        count+=b->om_len;
    }
    return count;
}
struct RxStats {
    unsigned notes=0,bytes=0,chains=0,shorter=0,longer=0,discard=0;
    unsigned fallback=0,wholeBad=0,firstLen=0,lastLen=0;
    unsigned interval=0,mtu=0;
    void record(unsigned n,unsigned first,bool stock){
        ++notes;bytes+=n;chains+=first<n;shorter+=n<88;longer+=n>88;
        firstLen=first;lastLen=n;fallback+=stock;
    }
};
}
