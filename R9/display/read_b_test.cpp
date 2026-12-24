// Host only. Include the real session decoder without the hardware drivers.
#include "read_b.hpp"
#include "../../R8r/firmware/Caterham_C5_r8r/pacing.hpp"
#include "../../R8r/firmware/Caterham_C5_r8r/session.hpp"
#undef NDEBUG
#include <cassert>
#include <initializer_list>
using namespace dash;
static uint16_t pixels[W*H];
int main() {
    // r8p first paired reply, times relative to arming.
    Session s{};
    s.limit=idleLimit;
    s.phase=Await;
    s.attempts=1;
    s.start=500647;
    s.confirmed=501780;
    const uint8_t payload[]={7,129,147,74,128,19,110,5};
    r7_step(&s,Reply,502768,response,payload);
    assert(s.valid==1 && !PairedB::capture(s,3,0).count);
    auto b=PairedB::capture(s,3,1);
    assert(b.replyUs==502768 && b.tenths==166 && b.mv==381);
    constexpr auto drivePage=Owner::Driving, volts=Owner::Commissioning;
    const auto u=b.screen(drivePage,3,600000);
    const auto v=u.view(600);
    assert(v.coolant==17 && v.throttle==drive::missing &&
           v.intake==drive::missing && v.speed==drive::missing);
    assert(b.throttleMv(volts,3,1252767)==381);
    assert(b.throttleMv(volts,3,1252768)==drive::missing);
    assert(!b.screen(drivePage,4,600000).data.ecuOnline);
    assert(!b.screen(drivePage,3,502767).data.ecuOnline);
    Panel panel{};
    assert(panel.prepare(u,600,pixels)==All && panel.present(u,600)==All);
    for(auto owner : {Owner::Splash,Owner::Prompt,Owner::Stop,Owner::Fault,Owner::Lockout,volts}) {
        panel.invalidate();
        assert(panel.prepare(u,601,pixels)==All);
        assert(!panel.present(b.screen(owner,3,602000),602));
    }
    assert(panel.prepare(u,603,pixels)==All);
    auto expired=b.screen(drivePage,3,1252768);
    assert(!panel.present(expired,1252) && expired.view(1252).banner==drive::Lost);
    s.fail(Transport);
    assert(!PairedB::capture(s,3,1).count);
}
