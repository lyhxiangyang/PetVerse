#pragma once

#include "pet_core.h"
#include <cmath>

namespace pv {

// Keep the entire frame that was displayed, including when multiple clips
// share the same pixels. Only the original PvFrameEx crosses the C boundary.
struct Frame : PvFrame {
    uint32_t physical = PV_PACK_NONE, clip = PV_PACK_NONE, flags = 0, zoneSet = 0;

    Frame() : PvFrame{} {}
    explicit Frame(const PvFrameEx& f)
        : PvFrame(f.base), physical(f.physical), clip(f.clip), flags(f.flags), zoneSet(f.zone_set) {}
    PvFrameEx displayed() const { return {*this, physical, clip, flags, zoneSet}; }
    bool has(uint32_t mask) const { return (flags & mask) != 0; }
    bool valid(const PvPackInfo& info) const {
        if (!std::isfinite(x) || !std::isfinite(y) || (size != 96 && size != 104) || facing_left > 1)
            return false;
        if (!adopted) return physical == PV_PACK_NONE && clip == PV_PACK_NONE && !flags && !zoneSet;
        return physical < info.physical_count && tile < info.logical_count &&
               clip < info.clip_count && zoneSet <= info.zone_count &&
               (!has(PV_FLAG_TRANSITION) || (!reduced && next_ms && !zoneSet));
    }
};

} // namespace pv
