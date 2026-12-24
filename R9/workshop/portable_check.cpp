#include "release.hpp"
#include "keyboard.hpp"
#include "reconnect.hpp"
#ifdef NDEBUG
#error portable checks need assertions
#endif
#include <cassert>
#include <cstdio>
#include <cstdlib>
int main(int argc,char** argv){
    using namespace home;
    for(unsigned op=0;op<256;op++){
        assert(permits(true,'L',op)==(op=='L'));
        assert(!permits(true,'U',op));
        assert(permits(false,'U',op)==(op=='U'));
        assert(permits(false,'L',op)==(op=='L'));
    }
    Link link;
    uint32_t now=0xfffffff0;
    for(unsigned i=0;i<8;++i){
        assert(link.tick(now,true,false)==Action::Start);
        assert(link.tick(now+14999,true,false)==Action::None);
        now+=15000;
        assert(link.tick(now,true,false)==Action::Stop);
        now+=1000u<<(i<5?i:5);
        assert(link.tick(now-1,true,false)==Action::None);
    }
    assert(link.tick(now,true,false)==Action::Start);
    assert(link.tick(now+15000,true,true)==Action::Online);
    assert(link.tick(now+3600000,true,true)==Action::Online);
    now+=3600001;
    assert(link.tick(now,true,false)==Action::Stop);
    assert(link.tick(now+1000,true,false)==Action::Start);
    assert(link.tick(now+1200,true,true)==Action::Online);
    assert(link.tick(now+1300,false,true)==Action::Stop);
    assert(link.tick(now+1400,false,false)==Action::None);
    assert(link.tick(now+1500,true,false)==Action::Start);
    puts("PASS automatic join, retry cap, rollover, sustained link, loss, resume and suspension");
    assert(argc==2);
    auto* file=fopen(argv[1],"rb");
    uint8_t bytes[57];
    assert(file && fread(bytes,1,sizeof bytes,file)==sizeof bytes);fclose(file);
    assert(release::number(bytes+16)==29 && !release::manifest(bytes));
    bytes[19]=30;
    assert(release::manifest(bytes));
    bytes[20]=1;assert(!release::manifest(bytes));
    bytes[20]=0;bytes[56]=73;assert(!release::manifest(bytes));
    assert(release::layout(65536,0x340000,0x330000,0x330000));
    assert(release::layout(0x340000,65536,0x330000,0x330000));
    assert(!release::layout(65536,65536,0x330000,0x330000));
    assert(!release::layout(65536,0x340000,0x330000,0x300000));
    bool chars[128]{};
    localentry::Entry e;
    for(unsigned i=0;i<3;++i)for(unsigned j=0;j<40;++j)
        chars[unsigned(e.key(i,j))]=true;
    for(unsigned i=33;i<=126;++i)assert(chars[i]);
    e.press(10,165);assert(e.choice==localentry::Log);
    e.press(260,220);assert(!e.name);
    e.press(130,220);assert(e.buf[0]==' ');
    e.press(210,220);assert(!e.n);
    for(int j=0;j<33;++j)e.press(10,50);
    e.press(260,220);assert(e.name==32);
    assert(!e.press(260,220));
    for(int j=0;j<70;++j)e.press(44,50);
    assert(e.press(260,220) && e.length()==63);
    e.clear();for(char c:e.buf)assert(c==0);
    e.press(260,165);assert(e.choice==localentry::Update);
    puts("PASS firmware manifest gates, slot selection, local input, all printable ASCII, lengths and clearing");
}
