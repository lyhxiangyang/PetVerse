#pragma once
#include "../src/chain.hpp"

namespace pv::test {

// Independent, deliberately racy receipts for cases a well-behaved core
// won't generate on the serial UI thread. No real windows or system time.
inline void chainClock() {
    const auto expect = [](bool ok) {
        if (!ok) throw std::runtime_error("chain clock, stale receipt or additional wake");
    };
    struct Session {
        unsigned reads = 0, presents = 0, dismissals = 0;
        bool reject = false;
        PvChainState hint{};
        int chain(Epoch epoch, Ticket token, unsigned op, const PvFrameEx* frame, PvChainState& out) {
            out = {};
            if (epoch != 9 || (op == PV_CHAIN_PRESENT) != !!frame) return PV_STALE_EPOCH;
            if (op == PV_CHAIN_STATE) ++reads;
            if (op == PV_CHAIN_PRESENT) {
                ++presents;
                if (!token || token != hint.token) return PV_PACK_REJECTED;
                if (reject) {
                    ++hint.token; // Simulate replacement during a failed submission.
                    return PV_PACK_REJECTED;
                }
                hint.phase = PV_CHAIN_PHASE_SHOWN;
                hint.left_ms = 6000;
            }
            if (op == PV_CHAIN_DISMISS) {
                ++dismissals;
                if (token != hint.token) return PV_PACK_REJECTED;
                hint = {};
            }
            if (op == PV_CHAIN_RESET) hint = {};
            out = hint;
            return PV_PACK_OK;
        }
    };
    for (const unsigned scenario : {0u,1u,2u,3u,4u,5u,6u,7u}) {
        Session core;
        ChainBridge bridge;
        bridge.enable(core, 9);
        Frame body;
        body.event = PV_EVT_POSE_BASE;
        Awake now = 0xfffffff0ULL, sampled = now;
        unsigned drawings = 0;
        const auto repaint = [&] {
            return bridge.sync(core, body, sampled, scenario != 6,
                [&](const PvChainState&, bool initial) {
                    if (initial) ++drawings;
                    if (scenario == 1) now += 250;
                    return scenario != 2;
                }, [&] { return now; }, [&] { return static_cast<Time>(now); });
        };
        for (unsigned i = 0; i < 10000; ++i) expect(!repaint() && !bridge.delay(now));
        expect(!core.reads && !core.presents && !drawings);
        bridge.committed();
        body.event = PV_EVT_TOUCH_PART;
        expect(!repaint() && bridge.watching() && !bridge.visible());
        body.event = PV_EVT_POSE_BASE;
        core.hint = {42, .2, .3, PV_CHAIN_PHASE_READY, PV_CHAIN_MARK_RING, PV_EVT_CHAIN_PAIR, 250};
        core.reject = scenario == 3;
        if (!scenario) now += 250;
        expect(repaint());
        if (scenario <= 2 || scenario == 6) {
            expect(!bridge.visible() && !core.hint.token && !core.presents && core.dismissals == 1 &&
                   drawings == unsigned(scenario == 1 || scenario == 2));
        } else if (scenario == 3) {
            expect(!bridge.visible() && core.presents == 1 && core.hint.token == 43 &&
                   core.reads == 3 && !core.dismissals && !repaint());
        } else {
            expect(bridge.visible() == 42 && bridge.delay(now) == 6000 && core.presents == 1);
            const auto message = static_cast<Time>(now);
            if (scenario == 4) bridge.beforeProbe(core, now, message - 1); // queued before paint
            if (scenario == 5) {
                now += 5999;
                bridge.beforeProbe(core, now, static_cast<Time>(now));
                expect(bridge.visible() == 42 && bridge.delay(now) == 1);
                bridge.beforeProbe(core, now + 1, static_cast<Time>(now + 1));
            }
            if (scenario == 7) {
                now += 200;
                sampled = now;
                core.hint.left_ms = 100;
                expect(!repaint() && bridge.delay(now) == 100 && drawings == 1);
                core.hint.left_ms = 6000;
                expect(!repaint() && bridge.delay(now) == 100 && drawings == 1);
                now += 100;
                expect(repaint());
            }
            expect(!bridge.visible() && !bridge.watching() && !bridge.delay(now) &&
                   !core.hint.token && core.presents == 1 && core.dismissals == 1);
        }
    }
}

} // namespace pv::test
