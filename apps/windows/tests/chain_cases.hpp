#pragma once

#include "scenes.hpp"
#include <array>
#include <ostream>
#include <set>
#include "../src/chain.hpp"
#include "../src/chain_art.hpp"

namespace pv::test {

// Independent expectations, in unmirrored source coordinates. A star hint
// points at the first paw. Either physical paw must accept the next press.
struct ChainCase {
    bool rain, repeat;
    double x, y, targetX, targetY;
    unsigned mark, first;
    Time duration;
    unsigned ending, opening, second, key;
    Time beat, total;
    unsigned event() const { return repeat ? PV_EVT_CHAIN_REPEAT : PV_EVT_CHAIN_PAIR; }
    const char* label() const { return repeat ? "repeat" : "pair"; }
};

constexpr ChainCase chainCases[] = {
    {false,false,65,156,95,223,1,25,1000,81,112,253,253,160,1120},
    {false,true,162.5,221.5,95,223,2,2,400,82,148,254,254,120,1120},
    {true,false,75,184,128.5,80.5,3,31,2440,93,202,203,204,175,1170},
    {true,true,127.5,227.5,127.5,227.5,4,13,915,94,205,206,206,170,1130}
};

inline Point chainPoint(int side, bool flip, double x, double y) {
    return {static_cast<int>((flip ? 256 - x : x) * side / 256), static_cast<int>(y * side / 256)};
}

struct ChainChecks {
    std::bitset<actionCount> actions;
    std::bitset<2> pair, repeat, mirror, reunion, reduced, rewards;
    std::bitset<3> expiry;
    bool hit = false, hover = false, timing = false, interrupt = false, privacy = false;
    bool complete() const {
        return pair.all() && repeat.all() && mirror.all() && reduced.all() && rewards.all() &&
               expiry.all() && hit && hover && timing && interrupt && privacy && reunion.all();
    }
};

struct ChainEvidence {
    std::array<ChainChecks, 4> checks{};
    std::bitset<actionCount> actions;
    unsigned api = 0, events = 0;
    std::vector<std::string> packs;
    std::set<int> sizes;
    std::bitset<4> answers;
    void report(std::ostream& out, bool member = true) const {
        check(api == 1 && events == 100 && packs == std::vector<std::string>{"starmoon", "qingya"} &&
                sizes == std::set<int>{96,104} && answers.all() &&
                std::all_of(checks.begin(), checks.end(), [](const auto& item) { return item.complete(); }),
                "incomplete chain evidence");
        const auto all = [&](auto field) {
            return std::all_of(checks.begin(), checks.end(), [&](const auto& item) { return field(item); });
        };
        if (member) out << R"(,"chain":)";
        out << std::boolalpha << R"({"api":)" << api << R"(,"events":)" << events
            << R"(,"packs":[")" << packs[0] << R"(",")" << packs[1] << R"("],"sizes":[)"
            << *sizes.begin() << ',' << *sizes.rbegin() << ']'
            << R"(,"pair":)" << all([](const auto& s) { return s.pair.all(); })
            << R"(,"repeat":)" << all([](const auto& s) { return s.repeat.all(); })
            << R"(,"expiry":)" << all([](const auto& s) { return s.expiry.all(); })
            << R"(,"timing":)" << all([](const auto& s) { return s.timing; })
            << R"(,"interrupt":)" << all([](const auto& s) { return s.interrupt; })
            << R"(,"hover":)" << all([](const auto& s) { return s.hover; })
            << R"(,"rewards":)" << all([](const auto& s) { return s.rewards.all(); })
            << R"(,"reduced":)" << all([](const auto& s) { return s.reduced.all(); })
            << R"(,"mirror":)" << all([](const auto& s) { return s.mirror.all(); })
            << R"(,"hit":)" << all([](const auto& s) { return s.hit; })
            << R"(,"reunion":)" << all([](const auto& s) { return s.reunion.all(); })
            << R"(,"answers":)" << answers.all()
            << R"(,"privacy":)" << all([](const auto& s) { return s.privacy; }) << '}';
    }
};

inline void checkMarker(const Pixel* body, const Pixel* mark, int side, Scale displayScale,
                        const PvChainState& hint) {
    unsigned ink = 0, dark = 0, light = 0;
    for (int y = 0; y < side; ++y) for (int x = 0; x < side; ++x) {
        const auto p = mark[y * side + x];
        if (!p.a) continue;
        check(p.premultiplied() &&
              (std::abs(x + .5 - hint.u * side) + .5) * 96 <= 10 * displayScale.dpi &&
              (std::abs(y + .5 - hint.v * side) + .5) * 96 <= 10 * displayScale.dpi,
              "chain marker escaped the 20 point box");
        check(chain_art::over(p, body[y * side + x]).premultiplied(), "chain compositing");
        ++ink;
        if (p.a > 140 && p.g < 100) ++dark;
        if (p.a > 140 && p.g > 170) ++light;
    }
    check(ink >= 85 && dark >= 12 && light >= 24, "invisible or single-tone marker");
}

// Both the native message driver and portable staticlib driver time from
// confirmation of the first single click, never from its button-down.
template<class Driver>
Time startChain(Driver& d, const ChainCase& c) {
    const bool flip = d.frame().facing_left != 0;
    const auto point = chainPoint(d.side(), flip, c.x, c.y);
    const auto before = d.life();
    check(d.frame().event == PV_EVT_POSE_BASE && d.frame().zoneSet && !d.shown(), "chain source pose");
    d.click(point);
    check(d.frame().event == PV_EVT_TOUCH_PART && d.frame().action == c.first && !d.shown() &&
          d.life().reward_left_ms == 5000 && d.life().calm_habit == before.calm_habit + 1,
          "chain source click or reward");
    d.tick(c.duration - 1);
    check(!d.shown() && !d.hint().token && d.frame().event == PV_EVT_TOUCH_PART && d.delay() == 1,
          "chain source duration");
    d.tick(1);
    Time join = 0;
    while (transition(d.frame())) {
        const auto dt = d.delay();
        check(!d.frame().zoneSet && !d.shown() && !d.hint().token && dt && dt <= 42 &&
              join + dt <= 167, "hint during return transition");
        join += dt;
        d.tick(dt);
    }
    const auto hint = d.hint();
    check((join > 0) == (c.mark == 2 && !d.frame().paused && !d.frame().reduced) &&
          d.frame().event == PV_EVT_POSE_BASE && d.frame().zoneSet && d.frame().has(PV_FLAG_TAPPABLE) &&
          hint.token && hint.token == d.shown() && hint.phase == PV_CHAIN_PHASE_SHOWN &&
          hint.mark == c.mark && hint.event == c.event() && hint.left_ms == 6000 &&
          hint.u == (flip ? 256 - c.targetX : c.targetX) / 256 && hint.v == c.targetY / 256,
          "incorrect presented hint");
    check(d.delay() && d.delay() <= 6000 &&
          (!(d.frame().paused || d.frame().reduced) || d.delay() == 6000), "extra static wake");
    return c.duration + join;
}

template<class Driver>
void finishChain(Driver& d, const ChainCase& c, ChainChecks& result, bool save) {
    const bool flip = d.frame().facing_left != 0;
    const auto before = d.life().quiet_left_ms;
    const auto elapsed = startChain(d, c);
    const auto visible = d.shown();
    const bool reduced = d.frame().reduced != 0;
    const bool paused = d.frame().paused != 0;
    const auto target = chainPoint(d.side(), flip, c.targetX, c.targetY);
    d.checkPixels(target);
    result.hit = true;
    if (save) d.capture(c, true);
    d.hoverAt(target);
    d.tick(250);
    check(visible == d.shown() && d.hint().left_ms == 5750 &&
          !d.frame().has(PV_FLAG_HOVER_PENDING | PV_FLAG_HOVER_GREETING | PV_FLAG_INVITING |
                         PV_FLAG_HOVER_ELIGIBLE), "hover stole hint");
    result.hover = true;
    d.tick(5749);
    check(d.shown() == visible && d.hint().left_ms == 1 && d.delay() == 1, "5999ms lost hint");
    const auto other = !c.rain && flip ? chainPoint(d.side(), flip, 162.5, 221.5) : target;
    d.click(other);
    check(!d.shown() && !d.hint().token && d.frame().action == c.ending && d.frame().event == c.event() &&
          !d.frame().zoneSet && !transition(d.frame()) && d.frame().facing_left == unsigned(flip) &&
          d.frame().physical == (reduced ? c.key : c.opening), "wrong or late chain ending");
    if (!c.rain) {
        checkFrame(d.frame());
        result.actions.set(actionIndex(d.frame().action));
    }
    result.expiry.set(0);
    result.mirror.set(flip);
    (c.repeat ? result.repeat : result.pair).set(flip);
    if (reduced) result.reduced.set(c.repeat);
    if (save) d.capture(c, false);
    if (!reduced) {
        d.tick(c.beat - 1);
        check(d.frame().physical == c.opening && d.delay() == 1, "truncated first chain beat");
        d.tick(1);
        check(d.frame().physical == c.second && d.frame().event == c.event(), "missing second chain beat");
    }
    d.tick(c.total - 1 - (reduced ? 0u : c.beat));
    check(d.frame().event == c.event() && d.delay() == 1, "chain ending duration");
    d.tick(1);
    check(d.frame().event == PV_EVT_POSE_BASE && !d.shown() && !d.hint().token &&
          (!(paused || reduced) || !d.delay()), "third hint or static timer");
    check(before > 20000 && d.life().quiet_left_ms == before - 1002 - elapsed - 5999 - c.total,
          "manual hold was shortened or reset");
    result.timing = true;
}

template<class Driver>
void lateChain(Driver& d, const ChainCase& c, ChainChecks& result, Time age, bool queued) {
    if (!queued) d.command(Command::Pause); // stable pose after the normal schedule resumes
    startChain(d, c);
    if (queued) d.elapse(age); // expired host clock while the core still shows the old pose
    else d.tick(age);
    check(queued == !!d.shown(), "expiry not driven by the earlier clock");
    const auto target = chainPoint(d.side(), d.frame().facing_left != 0, c.targetX, c.targetY);
    d.click(target);
    check(!d.shown() && d.frame().event == PV_EVT_TOUCH_PART && d.frame().action == (c.rain ? 30u : 2u),
          "late press paired or lost ordinary touch");
    result.expiry.set(age - 5999);
}

template<class Driver>
void chainReward(Driver& d, const ChainCase& c, ChainChecks& result, Time age) {
    const auto prior = d.life();
    const auto first = startChain(d, c);
    d.tick(age - first - 501);
    const auto target = chainPoint(d.side(), d.frame().facing_left != 0, c.targetX, c.targetY);
    d.click(target);
    const auto after = d.life();
    const unsigned count = age == 4999 ? 1u : 2u;
    check(d.frame().event == c.event() && after.calm_habit == prior.calm_habit + count &&
          after.play_habit == prior.play_habit && after.mood == prior.mood + 5 * count &&
          after.reward_left_ms == (age == 4999 ? 1u : 5000u), "shared 4999/5000ms reward boundary");
    result.rewards.set(age - 4999);
}

template<class Driver>
void chainReunions(Driver& d, ChainChecks& result, bool rain) {
    for (int round = 0; round < 24 && !result.reunion.all(); ++round) {
        d.away();
        d.tick(749);
        check(d.life().flags & PV_LIFE_REUNION_PENDING, "early reunion");
        d.tick(1);
        const bool play = d.frame().event == PV_EVT_REUNION_PLAY;
        const unsigned action = rain ? (play ? 95u : 50u) : (play ? 84u : 83u);
        const unsigned key = rain ? (play ? 209u : 208u) : (play ? 138u : 99u);
        const Time offset = rain ? (play ? 145u : 390u) : (play ? 100u : 140u);
        const Time duration = play ? 1000u : rain ? 1300u : 1500u;
        check((play || d.frame().event == PV_EVT_REUNION_CALM) && d.frame().action == action &&
              (d.life().flags & PV_LIFE_REUNION_ACTIVE) && !d.shown(), "wrong reunion clip");
        d.tick(offset);
        check(d.frame().physical == key && d.frame().action == action && !d.hint().token,
              "missing reunion key frame");
        if (!rain) {
            checkFrame(d.frame());
            result.actions.set(actionIndex(d.frame().action));
        }
        result.reunion.set(play);
        d.tick(duration - offset - 1);
        check(d.frame().action == action, "truncated reunion");
        d.tick(1);
        check(!(d.life().flags & PV_LIFE_REUNION_ACTIVE) && !d.hint().token && !d.shown(),
              "reunion seeded a hint");
        d.tick(1000);
    }
    check(result.reunion.all(), "missing calm or playful reunion");
}
} // namespace pv::test
