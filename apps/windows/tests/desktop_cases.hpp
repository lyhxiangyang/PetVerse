#pragma once
#include "play.hpp"
#include "../src/desktop_bridge.hpp"
#include <array>
#include <vector>

namespace pv::test {

enum class DeskPart { Safety, Daily, Move, Gone, Shrink, Switch, Stroke, Repeat, Dialogue, Space };

struct DeskEvidence {
    struct Safety { Time age, elapsed; bool safe; };
    std::vector<Safety> safety;
    unsigned exact = 0, daily = 0;
    struct Trip {
        bool pending;
        std::array<unsigned,3> items;
        bool operator==(const Trip& other) const { return pending == other.pending && items == other.items; }
    };
    std::vector<Trip> trip;
    using Memory = std::array<unsigned,4>;
    std::vector<Memory> memory;
    bool forget = false, isolated = false;
    bool collection = false;
    unsigned gift = 0;
    bool windows = false, switched = false;
    bool timeout = false, interrupted = false, focus = false;
    int stale = 0;
    std::vector<std::array<unsigned, 3>> dialog;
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
        sample();
        const auto prior = frame;
        auto risk = clear();
        risk.flags |= PV_DESK_RISK;
        sample(risk);
        check(host.hidden() && !frame.flags && !state().token, "unsafe hit or dialogue");
        reset();
        check(host.hidden(), "RESET released HIDE");
        sample();
        check(!host.hidden() && (state().flags & PV_DESK_SAFE), "HIDE recovery");
        check(prior.physical == frame.physical && prior.facing_left == frame.facing_left &&
              prior.x == frame.x && prior.y == frame.y && prior.stamp != frame.stamp &&
              !core.probe(prior, {48,48}, 96), "restored pixels accepted pre-HIDE hit");
        const auto current = core.probe(frame, {48,48}, 96);
        check(current != 0, "restored pixels lost current hit");
        core.cancel(current);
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
    void environment(DeskPart part) {
        const auto sampleForeground = [&](unsigned id, int left, int width, Time dt) {
            WindowSnapshot rows;
            if (id) rows.add(id, {left,20,left + width,630}, {0,0,1200,800}, {96});
            step(dt);
            auto input = clear();
            input.front = id;
            sample(input, &rows);
            check((state().flags & PV_DESK_SAFE) && !state().token &&
                  !(state().flags & PV_DESK_HIDE), "valid desktop change");
        };
        sampleForeground(1,200,600,0);
        if (part == DeskPart::Move) {
            sampleForeground(1,260,600,100);
            check(state().scene == PV_DESK_MOVE, "missed window move");
            sampleForeground(1,260,600,200);
            check(state().scene == PV_DESK_STOP, "missed window stop");
        } else if (part == DeskPart::Gone) {
            sampleForeground(0,0,0,100);
            check(state().scene == PV_DESK_GONE, "guessed disappearance reason");
        } else if (part == DeskPart::Shrink) {
            sampleForeground(1,200,300,100);
            check(state().scene == PV_DESK_SHRINK, "missed window resize");
            proof.windows = true;
        } else {
            sampleForeground(2,200,600,100);
            check(state().scene == PV_DESK_SWITCH, "missed foreground change");
            for (unsigned i = 0; i < 6; ++i) {
                sampleForeground(1 + i % 2,200,600,100);
                check(state().phase == PV_DESK_IDLE, "repeated switch caused disturbance");
            }
            step(500);
            check(!(state().flags & PV_DESK_SAFE) && !state().token, "stale front");
            reset();
            sampleForeground(9,140,730,200);
            proof.switched = true;
        }
    }
    void stroke(bool repeat) {
        sample();
        for (unsigned i = 0; i < (repeat ? 2u : 1u); ++i) {
            if (i) for (int j = 0; j < 6; ++j) tick(100);
            const auto ticket = core.probe(frame, {48,48}, 96);
            check(ticket && core.commit(ticket) >= 0, "stroke receipt");
            step(0);
        }
        const unsigned expected = repeat ? PV_DESK_REPEAT : PV_DESK_STROKE;
        for (int i = 0; i < 25 && state().scene != expected; ++i) tick(100);
        check(state().scene == expected && !state().token, "missing touch response");
    }
    void part(DeskPart part) {
        switch (part) {
        case DeskPart::Safety: safety(); break;
        case DeskPart::Daily: sample(); daily(); break;
        case DeskPart::Stroke: case DeskPart::Repeat: stroke(part == DeskPart::Repeat); break;
        case DeskPart::Dialogue: sample(); dialogue(); break;
        case DeskPart::Space: moved(); break;
        default: environment(part); break;
        }
    }
    Ticket talk() {
        for (int i = 0; i < 3000; ++i) {
            tick();
            check(!state().token, "talk before explicit invitation");
            if (!(state().flags & PV_DESK_CONTEXT)) continue;
            if (host.issue(core, now, PV_DESK_TALK) == PV_PACK_REJECTED) continue;
            step(0);
            check(state().phase == PV_DESK_QUESTION && (state().flags & PV_DESK_CHOICES) &&
                  state().token && !core.deskText(epoch, state().token, PV_DESK_LINE).empty() &&
                  !core.deskText(epoch, state().token, PV_DESK_LABEL_A).empty() &&
                  !core.deskText(epoch, state().token, PV_DESK_LABEL_B).empty(), "missing context labels");
            return state().token;
        }
        throw std::runtime_error("no dialogue context");
    }
    void dialogue() {
        for (unsigned op : {PV_DESK_FIRST, PV_DESK_SECOND}) {
            PvDesktopInput original{};
            original.token = talk();
            check(!host.issue(core, now, op, &original), "choose answer");
            step(0);
            const auto reply = state().token;
            check(reply && reply != original.token && state().phase == PV_DESK_REPLY &&
                  !(state().flags & PV_DESK_CHOICES) &&
                  !core.deskText(epoch, reply, PV_DESK_LINE).empty(), "reply not replaced");
            check(host.issue(core, now, op, &original) == PV_PACK_REJECTED && state().token == reply,
                  "stale answer changed active reply");
            if (op == PV_DESK_FIRST) {
                for (int i = 0; i < 19; ++i) tick();
                tick(199);
                check(state().token == reply && state().left_ms == 1, "reply expired before 4000");
                tick(1);
                check(!state().token, "reply not expired at 4000");
            }
            reset();
            original.token = reply;
            check(host.issue(core, now, PV_DESK_DISMISS, &original) == PV_PACK_REJECTED &&
                  !state().token, "expired reply dismissed");
        }
        proof.interrupted = true;
        const auto question = talk();
        for (int i = 0; i < 59; ++i) tick();
        tick(199);
        check(state().token == question && state().left_ms == 1, "question expired before 12000");
        tick(1);
        check(!state().token && !(state().flags & PV_DESK_CHOICES), "ignored prompt persisted");
        proof.timeout = true;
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
        std::set<unsigned> stages;
        for (int i = 0; i < 300 && state().phase == PV_DESK_ACTIVITY; ++i) {
            stages.insert(state().stage);
            tick(std::min(200u, state().left_ms));
        }
        check(stages == std::set<unsigned>{1,2,3}, "daily stages skipped");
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
    void moved() {
        sample();
        PvDesktopInput old{};
        old.token = talk();
        reset();
        check(state().flags == PV_DESK_ENABLED && state().phase == PV_DESK_IDLE &&
              state().scene == PV_DESK_NONE, "RESET preserved old context");
        // New monitor is left of the origin, at 150%. This changes the
        // bounds. No old observation, prompt or interaction can cross over.
        core.bounds({nullptr,{-1800,0,0,1200},{144},{-1800,0,0,1240}});
        step(0);
        check(!state().token && state().flags == PV_DESK_ENABLED, "bounds resurrected evidence");
        sample();
        check(state().flags == (PV_DESK_ENABLED | PV_DESK_SAFE | PV_DESK_CONTEXT) &&
              !state().token && state().scene == PV_DESK_SPACE && state().phase == PV_DESK_REACT &&
              state().stage == 1 && core.supports(state().event) && frame.x < 0,
              "expected independent SPACE on safe resample");
        check(host.issue(core, now, PV_DESK_FIRST, &old) == PV_PACK_REJECTED && !state().token &&
              state().scene == PV_DESK_SPACE, "old screen option changed new context");
        reset();
        sample();
        check(state().flags == (PV_DESK_ENABLED | PV_DESK_SAFE) && !state().token &&
              state().phase == PV_DESK_IDLE && state().scene == PV_DESK_NONE, "reused SPACE without bounds");
    }
    DeskEvidence::Memory observations() const {
        return {state().options, state().calm, state().play, state().correction};
    }
    int edit(unsigned op, unsigned arg) {
        PvDesktopInput change{};
        change.arg = arg;
        const int result = host.issue(core, now, op, &change);
        step(0);
        return result;
    }
    void pat() {
        const auto t = core.probe(frame, {48,48}, 96);
        check(t && core.commit(t) >= 0, "memory pat");
        step(0);
    }
    void advance(Time elapsed) {
        while (elapsed) {
            const auto amount = std::min(200u, elapsed);
            tick(amount);
            elapsed -= amount;
        }
    }
    DeskEvidence::Trip trip() const {
        return {!!(state().flags & PV_DESK_PENDING), {state().stars, state().leaves, state().letters}};
    }
    void depart() {
        check(host.issue(core, now, PV_DESK_EXPLORE) == PV_PACK_REJECTED && !trip().pending,
              "trip without safe sample");
        sample();
        check(!host.issue(core, now, PV_DESK_EXPLORE) && trip().pending &&
              state().phase == PV_DESK_AWAY, "trip start");
        step(0);
        check(host.issue(core, now, PV_DESK_EXPLORE) == PV_PACK_REJECTED && trip().pending,
              "overlapping departures");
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

// Reopen the same fictional SINGLE via the appropriate library adapter.
// Never regenerate an existing file on the restart path.
template<class Run>
void journeys(Run run, DeskEvidence& proof) {
    using Trip = DeskEvidence::Trip;
    run("trip", 0, [&](auto& trial) {
        auto& sample = proof.trip;
        sample.push_back(trial.trip());
        check(sample.back() == Trip{}, "unexpected initial collection");
        trial.depart();
        sample.push_back(trial.trip());
        check(sample.back().items == sample.front().items, "gift paid early");
        trial.advance(11999);
        check(trial.trip() == sample.back(), "early return");
        trial.tick(1);
        proof.gift = trial.state().gift;
        check(proof.gift >= PV_DESK_STAR && proof.gift <= PV_DESK_LETTER &&
              trial.state().phase == PV_DESK_RETURN, "missing gift on return");
        Trip expected{};
        ++expected.items[proof.gift - 1];
        check(trial.trip() == expected, "gift applied to wrong shelf");
        for (unsigned i = PV_DESK_STAR; i <= PV_DESK_LETTER; ++i)
            check(!trial.core.deskText(trial.epoch, 0, PV_DESK_ITEM_NAME, i).empty(), "missing collection item");
        trial.advance(1200);
        check(trial.state().phase == PV_DESK_GIFT && !trial.state().token, "gift requires response");
        trial.advance(3500);
        check(trial.state().phase == PV_DESK_KEEP, "missing put-away");
        trial.advance(1300);
        check(trial.state().phase == PV_DESK_IDLE && trial.trip() == expected, "lost or duplicated gift");
        sample.push_back(trial.trip());
    });
    run("trip", 30000, [&](auto& trial) {
        trial.sample();
        trial.advance(6000);
        proof.trip.push_back(trial.trip());
        check(proof.trip[2] == proof.trip.back() && !trial.state().gift, "gift paid on restart");
    });
    Trip interrupted{};
    run("interrupted", 0, [&](auto& trial) {
        trial.depart();
        trial.tick();
        trial.reset();
        interrupted = trial.trip();
        check(interrupted.pending, "reset erased trip");
    });
    run("interrupted", 11999, [&](auto& trial) {
        check(trial.trip() == interrupted, "reopened before maturity");
    });
    run("interrupted", 12000, [&](auto& trial) {
        interrupted = trial.trip();
        const auto& n = interrupted.items;
        check(!interrupted.pending && n[0] + n[1] + n[2] == 1, "lost pending reward");
    });
    run("interrupted", 60000, [&](auto& trial) {
        trial.step(30000);
        check(trial.trip() == interrupted && !trial.state().gift, "duplicate offline gift");
    });
    proof.collection = true;
}

template<class Run>
void memories(Run run, DeskEvidence& proof) {
    using Record = DeskEvidence::Memory;
    const auto initial = PV_DESK_DEFAULT;
    const auto remember = initial | PV_DESK_MEMORY;
    const auto both = remember | PV_DESK_SHARE;
    const Record off{initial,0,0,0}, empty{remember,0,0,0};
    std::string original;
    const auto collection = proof.trip.back();
    run("trip", 40000, [&](auto& trial) {
        original = trial.core.identity().instance_id;
        check(!original.empty() && trial.trip() == collection, "memory lost collection");
        trial.pat();
        proof.memory.push_back(trial.observations());
        check(proof.memory.back() == off && !trial.state().preference, "unauthorized memory");
        check(trial.edit(PV_DESK_SET, both) < 0 && trial.edit(PV_DESK_SET, initial | PV_DESK_SHARE) < 0 &&
              trial.edit(PV_DESK_CORRECT, PV_DESK_CALM) < 0 && trial.observations() == off,
              "single-step share or correction bypassed consent");
        check(!trial.edit(PV_DESK_SET, remember) && trial.observations() == empty, "explicit permission");
        trial.step(5000);
        trial.pat();
        proof.memory.push_back(trial.observations());
        check(proof.memory.back() == Record{remember,1,0,0} && !trial.state().preference,
              "single contact generalized");
        trial.step(4999);
        trial.pat();
        check(trial.observations() == proof.memory.back(), "duplicate observation within five seconds");
        check(!trial.edit(PV_DESK_SET, both) && !trial.edit(PV_DESK_CORRECT, PV_DESK_PLAY) &&
              trial.state().preference == PV_DESK_PLAY, "share or correction");
        proof.memory.push_back(trial.observations());
        check(proof.memory.back() == Record{both,1,0,PV_DESK_PLAY}, "privacy edit counted as behavior");
    });
    run("other", 0, [&](auto& trial) {
        const auto identity = trial.core.identity();
        check(identity.instance_id[0] && original != identity.instance_id && trial.observations() == off &&
              trial.trip() == DeskEvidence::Trip{}, "individual isolation");
        proof.isolated = true;
    });
    run("trip", 60000, [&](auto& trial) {
        proof.memory.push_back(trial.observations());
        check(proof.memory[2] == proof.memory[3] && trial.state().preference == PV_DESK_PLAY &&
              trial.trip() == collection, "restart discarded correction");
        check(!trial.edit(PV_DESK_SET, initial), "revoke");
        proof.memory.push_back(trial.observations());
        check(proof.memory.back() == off && !trial.state().preference && trial.trip() == collection,
              "revocation left memory or removed collection");
    });
    run("trip", 80000, [&](auto& trial) {
        check(trial.observations() == off && !trial.edit(PV_DESK_SET, remember), "revocation not durable");
        for (unsigned i = 0; i < 3; ++i) {
            if (i) trial.step(5000);
            trial.pat();
            check(trial.state().calm == i + 1 && trial.state().preference ==
                  (i < 2 ? PV_DESK_AUTO : PV_DESK_CALM), "preference evidence threshold");
        }
        check(!trial.edit(PV_DESK_CORRECT, PV_DESK_PLAY) && trial.state().preference == PV_DESK_PLAY &&
              !trial.edit(PV_DESK_CORRECT, PV_DESK_AUTO) && trial.state().preference == PV_DESK_CALM &&
              !trial.edit(PV_DESK_CORRECT, PV_DESK_CALM), "preference override recovery");
        check(!trial.host.issue(trial.core, trial.now, PV_DESK_FORGET) && trial.observations() == empty &&
              !trial.state().preference && trial.trip() == collection, "forget consent or collection");
    });
    run("trip", 110000, [&](auto& trial) {
        check(trial.observations() == empty && trial.trip() == collection, "forgotten record returned");
        proof.forget = true;
    });
}

} // namespace pv::test
