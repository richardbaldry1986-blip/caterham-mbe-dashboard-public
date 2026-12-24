#pragma once
#include "panel.hpp"

namespace dash {
// Copy after validation, with the reply time in microseconds from arming.
// The display consumer receives the whole copy, never a live CAN session.
struct PairedB {
    uint32_t epoch, count, replyUs;
    int tenths, mv;

    template<class Session>
    static PairedB capture(const Session& s, uint32_t epoch, uint32_t pairedCount) {
        if (!pairedCount || pairedCount!=s.valid || !s.fresh(s.now) ||
            s.tenths < -300 || s.tenths > 1300 || s.mv > 5000) return {};
        return {epoch,pairedCount,s.stamp,s.tenths,int(s.mv)};
    }

    // Use the same session clock for prepare and present. Re-evaluate
    // ownership at both calls so a pending frame cannot cover a prompt.
    Update screen(Owner owner, uint32_t currentEpoch, uint32_t nowUs) const {
        Update u{};
        u.owner=owner;
        u.epoch=currentEpoch;
        if (count && epoch==currentEpoch && nowUs>=replyUs &&
            nowUs-replyUs<750000 && (owner==Owner::Driving || owner==Owner::Commissioning))
            u.data=readB(tenths,replyUs/1000,750,true);
        return u;
    }

    // Existing commissioning voltage field only. No percentage calibration.
    int throttleMv(Owner owner, uint32_t currentEpoch, uint32_t nowUs) const {
        return owner==Owner::Commissioning && screen(owner,currentEpoch,nowUs).data.ecuOnline
            ? mv : drive::missing;
    }
};
}
