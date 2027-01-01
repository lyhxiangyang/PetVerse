#pragma once
#include "play.hpp"
#include "../src/desktop_bridge.hpp"
#include <array>
#include <vector>

namespace pv::test {

struct DeskEvidence {
    struct Safety { Time age, elapsed; bool safe; };
    std::vector<Safety> safety;
    unsigned exact = 0, daily = 0;
    bool windows = false, switched = false;
    bool reset = false, risk = false, hidden = false, protectedMove = false, touch = false, drag = false;
};

// Shared between the embedded Windows check and the portable real-library
// replay. Only handles created from fictional SINGLE files may enter here.
template<class Session>
struct DeskCase {
    Session& core;
    Epoch epoch;
    DeskEvidence& proof;
    DesktopBridge host;
    Frame frame{};
    Awake now = 1000;
    static constexpr std::int64_t noon = 1704099600000LL;

    DeskCase(Session& session, int size, DeskEvidence& result)
        : core(session), epoch(session.identity().epoch), proof(result) {
        check(epoch && !core.event(epoch, size == 96 ? Command::Small : Command::Large) &&
              !core.event(epoch, Command::Find), "desk placement");
        host.bind(core, epoch, now);
        step(0);
        check(frame.size == size && frame.adopted && !frame.paused && !frame.reduced,
              "desk size or initial preferences");
    }
    const PvDesktopState& state() const { return host.state(); }
    void step(Time elapsed) {
        now += elapsed;
        frame = core.step(elapsed);
        check(!host.issue(core, now, PV_DESK_STATE), "desktop STATE");
        if (state().flags & PV_DESK_EXACT) ++proof.exact;
        check(!proof.exact, "ENABLE inferred typing");
    }
    static PvDesktopInput clear(Time age = 0) {
        PvDesktopInput input{};
        input.flags = PV_DESK_FRESH | PV_DESK_READY;
        input.gate = PV_PRO_CLEAR;
        input.age_ms = age;
        return input;
    }
    void sample(PvDesktopInput input = clear(), const WindowSnapshot* windows = nullptr) {
        const auto result = host.issue(core, now, PV_DESK_SAMPLE, &input, windows);
        check(result == PV_PACK_OK || result == PV_PACK_REJECTED, "SAMPLE status");
        step(0);
    }
    void tick(Time delta = 200) { step(delta); sample(); }
    void reset() {
        check(!host.issue(core, now, PV_DESK_RESET), "desk reset");
        step(0);
        check(!(state().flags & (PV_DESK_SAFE | PV_DESK_CONTEXT | PV_DESK_CHOICES)) && !state().token,
              "RESET kept evidence");
    }
    void safety() {
        const auto row = [&](Time age, Time elapsed, bool expected) {
            proof.safety.push_back({age, elapsed, !!(state().flags & PV_DESK_SAFE)});
            check(proof.safety.back().safe == expected, "wrong lease boundary");
        };
        sample(clear(100));
        const auto origin = now;
        step(399);
        step(0);
        row(100, static_cast<Time>(now - origin), true);
        step(1);
        row(100, static_cast<Time>(now - origin), false);
        sample(clear(101));
        row(101, 0, false);
        sample();
        row(0, 0, true);
        reset();
        proof.reset = true;
        for (const auto gate : {PV_PRO_UNKNOWN, PV_PRO_BLOCKED}) {
            auto invalid = clear();
            invalid.gate = gate;
            sample(invalid);
            check(!(state().flags & PV_DESK_SAFE) && !state().token, "invalid gate");
        }
        auto risk = clear();
        risk.flags |= PV_DESK_RISK;
        sample(risk);
        check(host.hidden() && !frame.flags && !state().token, "unsafe hit or dialogue");
        reset();
        check(host.hidden(), "RESET released HIDE");
        sample();
        check(!host.hidden() && (state().flags & PV_DESK_SAFE), "HIDE recovery");
        proof.hidden = true;
        reset();
        check(core.sync({noon,0}, PV_HOST_FULLSCREEN), "fullscreen sync");
        sample();
        check(!state().token && state().phase != PV_DESK_WALK, "fullscreen approach");
        check(core.sync({noon,0}, 0), "fullscreen resume");
        check(!core.event(epoch, Command::Pause), "desk pause");
        sample();
        check(frame.paused && !state().token && state().phase != PV_DESK_WALK, "paused approach");
        check(!core.event(epoch, Command::Resume), "resume after desk pause");
        reset();
        proof.risk = true;
    }
    void environment() {
        const auto front = [&](std::uint64_t id, Area area) {
            WindowSnapshot rows;
            rows.add(id, area, {0,0,1200,800}, {96});
            step(200);
            auto input = clear();
            input.front = id;
            sample(input, &rows);
            check((state().flags & PV_DESK_SAFE) && !state().token &&
                  !(state().flags & PV_DESK_HIDE), "valid desktop change");
        };
        front(1, {50,90,820,630});
        front(1, {130,90,900,630});
        front(1, {130,90,900,630});
        front(1, {150,100,550,440});
        tick();
        check((state().flags & PV_DESK_SAFE) && !state().token, "missing foreground not rechecked");
        proof.windows = true;
        for (unsigned i = 0; i < 6; ++i) front(10 + i % 2, {120,60,880,600});
        step(500);
        check(!(state().flags & PV_DESK_SAFE) && !state().token, "stale front");
        reset();
        front(9, {140,60,870,600});
        reset();
        proof.switched = true;
    }
    void waitDaily() {
        for (int i = 0; i < 3000; ++i) {
            tick();
            check(!state().token, "daily proactivity without consent");
            if (state().phase == PV_DESK_ACTIVITY) {
                check(state().scene >= PV_DESK_TIDY && state().scene <= PV_DESK_MISHAP &&
                      state().event && core.supports(state().event), "unavailable daily");
                return;
            }
        }
        check(false, "no daily event");
    }
    void daily() {
        waitDaily();
        const auto scene = state().scene;
        for (int i = 0; i < 300 && state().phase == PV_DESK_ACTIVITY; ++i) tick();
        check(state().phase != PV_DESK_ACTIVITY && !state().token, "unfinished solo daily");
        proof.daily = scene;
        waitDaily();
        const auto ticket = core.probe(frame, {48,48}, 96);
        check(ticket && core.commit(ticket) >= 0, "daily touch");
        step(0);
        check(state().phase != PV_DESK_ACTIVITY && core.commit(ticket) < 0, "replayed daily touch");
        proof.touch = true;
        waitDaily();
        core.drag(220, 300);
        step(0);
        check(frame.has(PV_FLAG_HELD) && state().phase != PV_DESK_ACTIVITY, "daily drag");
        proof.drag = true;
        protect();
    }
    void protect() {
        core.drag(100, 800 - frame.size);
        core.release({0,0});
        step(350);
        reset();
        const auto after = frame.x;
        const auto quiet = state().quiet_ms;
        check(quiet >= 299000 && quiet <= 300000, "lost five-minute protection");
        for (int i = 0; i < 5; ++i) tick();
        check(frame.x == after && state().quiet_ms == quiet - 1000 && state().phase != PV_DESK_WALK,
              "resampled into movement after drop");
        proof.protectedMove = true;
    }
};

} // namespace pv::test
