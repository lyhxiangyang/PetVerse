#pragma once

#include "pet_core.h"
#include <cmath>
#include <cstddef>

namespace pv {

static_assert(PV_ABI_VERSION == 2 && PV_PACK_SCHEMA == 7 && PV_PACK_API_VERSION == 6 &&
              PV_LIFE_API_VERSION == 1 && PV_PROACTIVE_API_VERSION == 2 && PV_ECHO_API_VERSION == 1 &&
              PV_LEDGE_API_VERSION == 1 && PV_CHAIN_API_VERSION == 1 && PV_BUBBLE_API_VERSION == 1 &&
              PV_COMPANION_API_VERSION == 1);
static_assert(sizeof(PvCompanionState) == 32 && offsetof(PvCompanionState, token) == 0 &&
              offsetof(PvCompanionState, ticket) == 8 && offsetof(PvCompanionState, phase) == 16 &&
              offsetof(PvCompanionState, enabled) == 20 && offsetof(PvCompanionState, left_ms) == 24 &&
              offsetof(PvCompanionState, count) == 28);
static_assert(sizeof(PvBubbleState) == 24 && offsetof(PvBubbleState, token) == 0 &&
              offsetof(PvBubbleState, round) == 8 && offsetof(PvBubbleState, phase) == 12 &&
              offsetof(PvBubbleState, size_permille) == 16 && offsetof(PvBubbleState, flags) == 20);
static_assert(sizeof(PvChainState) == 40 && offsetof(PvChainState, token) == 0 &&
              offsetof(PvChainState, u) == 8 && offsetof(PvChainState, v) == 16 &&
              offsetof(PvChainState, phase) == 24 && offsetof(PvChainState, mark) == 28 &&
              offsetof(PvChainState, event) == 32 && offsetof(PvChainState, left_ms) == 36);
static_assert(sizeof(PvLedgeState) == 24 && offsetof(PvLedgeState, token) == 0 &&
              offsetof(PvLedgeState, phase) == 8 && offsetof(PvLedgeState, directions) == 12 &&
              offsetof(PvLedgeState, contact_ms) == 16 && offsetof(PvLedgeState, reserved) == 20);
static_assert(sizeof(PvEchoState) == 24 && offsetof(PvEchoState, token) == 0 &&
              offsetof(PvEchoState, phase) == 8 && offsetof(PvEchoState, input_count) == 12 &&
              offsetof(PvEchoState, replay_count) == 16 && offsetof(PvEchoState, flags) == 20);
static_assert(sizeof(PvFrameEx) == 88 && offsetof(PvFrameEx, event) == 72 &&
              offsetof(PvFrameEx, reserved) == 76 && offsetof(PvFrameEx, input_stamp) == 80);
static_assert(sizeof(PvIdentity) == 88 && offsetof(PvIdentity, instance_id) == 45);
static_assert(sizeof(PvInstanceRow) == 184 && offsetof(PvInstanceRow, nickname) == 86);

// Keep the entire frame that was displayed, including when multiple clips
// share the same pixels. Only the original PvFrameEx crosses the C boundary.
struct Frame : PvFrame {
    uint32_t physical = PV_PACK_NONE, clip = PV_PACK_NONE, flags = 0, zoneSet = 0;
    uint32_t event = 0, reserved = 0;
    uint64_t stamp = 0;

    Frame() : PvFrame{} {}
    explicit Frame(const PvFrameEx& f)
        : PvFrame(f.base), physical(f.physical), clip(f.clip), flags(f.flags), zoneSet(f.zone_set),
          event(f.event), reserved(f.reserved), stamp(f.input_stamp) {}
    PvFrameEx displayed() const { return {*this, physical, clip, flags, zoneSet, event, reserved, stamp}; }
    bool has(uint32_t mask) const { return (flags & mask) != 0; }
    bool valid(const PvPackInfo& info) const {
        if (!std::isfinite(x) || !std::isfinite(y) || (size != 96 && size != 104) || facing_left > 1)
            return false;
        if (reserved || (has(PV_FLAG_ROAM_AIR) && !has(PV_FLAG_AIRBORNE)) ||
            (has(PV_FLAG_CROSS_AIR) && (!has(PV_FLAG_AIRBORNE) || has(PV_FLAG_ROAM_AIR) ||
                                        !next_ms || next_ms > 16)) ||
            (has(PV_FLAG_SCENE_DUE | PV_FLAG_LEDGE_DUE) && has(PV_FLAG_AIRBORNE))) return false;
        if (!adopted) return !event && !stamp && !action && physical == PV_PACK_NONE && clip == PV_PACK_NONE && !flags && !zoneSet;
        return stamp && action == clip + 1 && physical < info.physical_count && tile < info.logical_count &&
               clip < info.clip_count && zoneSet <= info.zone_count &&
               (!has(PV_FLAG_TRANSITION) || (!reduced && next_ms && !zoneSet));
    }
};

} // namespace pv
