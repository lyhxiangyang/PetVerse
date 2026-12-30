#pragma once

#include "ground.hpp"

namespace pv::test {

// Synthetic PREVIEW only. No Ledge, panel, travel or artificially assigned
// stage. Let the public schedule pick the first eligible opportunity.
inline void groundVariants(const std::filesystem::path& folder) {
    for (const std::string name : {"onlyBubble", "onlyRhythm", "noPat", "neither", "legacy", "noAnchor"}) {
        const Pack pack((folder / name / "manifest.json").string().c_str());
        const auto atlas = readAtlas(pack, folder / (name + ".bgra"));
        const auto backing = companion_art::supported(atlas, pack.base, {96});
        const auto expected = name == "onlyBubble" ? unsigned(PV_COMPANION_BUBBLE) :
                              name == "onlyRhythm" ? unsigned(PV_COMPANION_RHYTHM) : 0u;
        check(backing == (name != "noAnchor") && (backing || pack.base.size() == 2) &&
              !pack.supports(PV_EVT_CROSS_POINT) && !pack.supports(PV_EVT_ROAM_FLY_READY) &&
              !pack.supports(PV_EVT_ROAM_HOP_READY) && !pack.info.zone_count &&
              companionOptions(pack, false, backing, 500) == expected, "host capability filter");

        std::unique_ptr<void, decltype(&pv_close)> session{
            openSession(":memory:", pack.handle.get(), PV_OPEN_PREVIEW), pv_close};
        auto* ctx = session.get();
        syncLife(ctx);
        pv_bounds(ctx, 0, 0, 1000, 720);
        check(!pv_adopt(ctx, ""), "variant adoption");
        const auto epoch = epochOf(ctx);
        PvCompanionState s{};
        const auto state = [&] {
            check(!pv_companion(ctx, epoch, 0, PV_COMPANION_STATE, 0, nullptr, 0, 0, &s), "variant state");
        };
        state();
        check(!s.enabled && !s.token &&
              pv_companion(ctx, epoch, 0, PV_COMPANION_ENABLE, 7, nullptr, 0, 0, &s) == PV_PACK_REJECTED,
              "preview enabled real signals");
        check(!pv_companion(ctx, epoch, 0, PV_COMPANION_FIXTURE, backing ? 7u : 0u, nullptr, 0, 0, &s) &&
              s.enabled == expected && !s.token, "core capability filter without Ledge");
        check(!pv_roam_scene(ctx, epoch, PV_ROAM_READY, nullptr, 0), "READY without Ledge");
        PvFrameEx visible{};
        const auto step = [&](Time dt) {
            check(!pv_step_v2(ctx, dt, &visible) && Frame(visible).valid(pack.info), "variant frame");
            state();
        };
        step(0);
        const bool rhythm = expected == PV_COMPANION_RHYTHM;
        bool demo = false;
        for (Time t = 0; !offering(s.phase) && t < (expected ? 3600000u : 300000u);) {
            const auto next = Frame(visible).next_ms;
            const auto dt = next && next < 500 ? next : 500;
            t += dt;
            step(dt);
            demo |= s.phase == PV_COMPANION_PHASE_RHYTHM_DEMO;
            check(expected || !s.token, "unexpected invitation without capability");
        }
        if (expected) {
            check(demo == rhythm && s.phase == (rhythm ? PV_COMPANION_PHASE_RHYTHM_OFFER :
                  PV_COMPANION_PHASE_BUBBLE_OFFER), "single game did not start naturally");
            const auto touch = [&](bool beat) {
                const auto f = Frame(visible);
                const auto token = s.token;
                check(f.event == PV_EVT_POSE_BASE && !f.zoneSet && token &&
                      !pv_companion(ctx, epoch, token, PV_COMPANION_PRESS, beat ? 0 : 500,
                                    &visible, f.facing_left ? .45 : .55, .72, &s) && s.ticket,
                      "single ability press");
                const auto ticket = s.ticket;
                if (!beat) step(500);
                check(!pv_commit_touch(ctx, ticket), "single ability join");
                step(0);
            };
            touch(false);
            if (rhythm) {
                for (unsigned beat = 0; beat < 3; ++beat) {
                    check(listening(s.phase) && s.count == beat, "single ability listen");
                    step(300);
                    touch(true);
                }
            }
            check(s.phase == (rhythm ? PV_COMPANION_PHASE_RHYTHM_REPLY : PV_COMPANION_PHASE_BUBBLE_LIFT)
                  && snapshotOf(ctx).reward_left_ms == 5000, "single ability ending");
            step(s.left_ms);
            check(!s.token && !s.phase, "single ability failed to retire");
        }
        std::cout << "PASS Companion fixture " << name << " mask=" << s.enabled << " backing="
                  << backing << " no 17xx, no travel, no zones" << std::endl;
    }
}

} // namespace pv::test
