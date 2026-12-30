#pragma once
#include "scenes.hpp"

namespace pv::test {

constexpr Area room{0, 0, 1000, 720};
constexpr Area high{100, 360, 900, 650};
constexpr Area low{0, 684, 1000, 720};

inline WindowSnapshot scene(Area rect, std::uint64_t key = ledgeId) {
    WindowSnapshot sample;
    sample.add(key, rect, room, {96});
    return sample;
}

inline bool localShow(const Frame& f) {
    return f.event >= PV_EVT_IDLE_LOOK && f.event <= PV_EVT_IDLE_SURPRISE && !transition(f);
}

// Both drivers advance the production one-shot schedule. The fixture only
// supplies window geometry and elapsed awake time. No pet input until the
// explicit takeover/edge cases below.
template<class Driver>
Time wake(Driver& d) {
    const auto dt = d.delay();
    check(dt && dt <= 10000, "autonomous clock stopped");
    d.wake(dt);
    check(!d.frame().has(PV_FLAG_SCENE_DUE), "request survived a synchronous turn");
    return dt;
}

template<class Driver>
Time prepare(Driver& d, Area window, bool hop = false) {
    auto& f = d.frame();
    check(!f.paused && !f.reduced && f.adopted && !d.support() && !d.ground(),
          "autonomous initial eligibility");
    Time elapsed = 0, show = 0;
    while (elapsed < 5000) {
        elapsed += wake(d);
        if (!show && localShow(f)) show = elapsed;
    }
    check(show >= 2900 && show <= 4700 && !d.ground() && !d.air(),
          "missing first idle activity or premature ground survey");
    const auto reads = d.reads();
    d.list = scene(window);
    while (!d.ground() && elapsed < 57000) elapsed += wake(d);
    check(d.ground() == 1 && d.reads() == reads + 1 && elapsed >= 25000 && elapsed < 57000 &&
          !d.support() && !f.has(PV_FLAG_AIRBORNE), "first real survey");
    const auto first = elapsed;
    while (d.ground() == 1 && elapsed - first < 350) elapsed += wake(d);
    check(d.ground() == 2 && d.reads() == reads + 2 && elapsed - first == 350 &&
          f.event == (hop ? PV_EVT_ROAM_HOP_READY : PV_EVT_ROAM_FLY_READY) &&
          !transition(f) && !f.has(PV_FLAG_AIRBORNE), "second stable survey or direction cue");
    d.painted();
    return elapsed;
}

template<class Driver>
Time takeoff(Driver& d, Area window, bool hop = false) {
    const auto ready = prepare(d, window, hop);
    const auto& f = d.frame();
    const auto start = f;
    const auto reads = d.reads();
    Time elapsed = 0;
    bool changed = false;
    while (elapsed < 620) {
        check(f.x == start.x && f.y == start.y && f.event == start.event &&
              f.facing_left == start.facing_left && !transition(f) && d.ground() == 2,
              "premature launch, pose change or scan");
        changed |= f.physical != start.physical;
        elapsed += wake(d);
    }
    check(changed && elapsed == 620 && d.ground() == 3 && !d.air() && d.reads() == reads + 1 &&
          f.event == (hop ? PV_EVT_ROAM_HOP_UP : PV_EVT_ROAM_FLY_UP) &&
          f.has(PV_FLAG_ROAM_AIR) && f.has(PV_FLAG_AIRBORNE) && !transition(f) &&
          f.x == start.x && f.y == start.y && !d.support(), "launch verification or double scan");
    d.painted();
    if (!hop) d.capture("rise");
    return ready + elapsed;
}

template<class Driver>
void journey(Driver& d, Area window, bool hop, bool insistFresh) {
    const auto departure = takeoff(d, window, hop);
    const auto& f = d.frame();
    const auto start = f;
    const auto reads = d.reads();
    Time elapsed = 0;
    unsigned ticks = 0;
    std::set<unsigned> up, down;
    while (f.has(PV_FLAG_ROAM_AIR) && elapsed < 4000) {
        const auto ascent = hop ? PV_EVT_ROAM_HOP_UP : PV_EVT_ROAM_FLY_UP;
        check(!transition(f) && f.next_ms && f.next_ms <= 16 &&
              (f.event == ascent || f.event == ascent + 1), "missing ascent or descent");
        if (f.event == ascent) check(down.empty(), "lift restarted");
        auto& cells = f.event == ascent ? up : down;
        if (cells.insert(f.physical).second) d.painted();
        const auto priorY = f.y;
        const auto dt = wake(d);
        ++ticks;
        elapsed += dt;
        check(dt <= 16 && f.x >= 0 && f.y >= 0 && f.x + f.size <= room.right &&
              f.y + f.size <= room.bottom && std::abs(f.y - priorY) < 20,
              "flight path discontinuity");
    }
    const auto foot = f.size * 250. / 256.;
    const auto body = f.size * 5. / 6.;
    check(up.size() >= 2 && down.size() >= 2 && departure + elapsed < 60000 &&
          d.air() > 1 && d.air() * 3 < ticks && d.reads() == reads + d.air() && d.ground() == 3 &&
          d.support() == ledgeId && f.event == PV_EVT_LAND_CATCH_LEDGE &&
          std::abs(f.y + foot - window.top) < .001 && !d.life().quiet_left_ms &&
          (f.x == start.x || start.facing_left == unsigned(f.x < start.x)), "autonomous arrival");
    const auto inset = (f.size - body) / 2;
    const auto margin = .09 * body;
    const auto closest = std::min(f.x + inset - window.left, window.right - f.x - f.size + inset);
    check(closest >= margin - .001 && (hop || std::abs(closest - margin) < .001), "unsafe landing margin");
    d.painted();
    if (hop) return;

    const auto landing = f;
    bool activity = false, performed = false, done = false;
    Time sceneStart = 0;
    elapsed = 0;
    while (d.support() && elapsed < 90000) {
        if (f.event == PV_EVT_LEDGE_FISH || f.event == PV_EVT_LEDGE_NAP) {
            check(activity && !done && !transition(f) && elapsed >= 7350 && elapsed < 35000,
                  "repeated or mistimed autonomous scene");
            if (!performed) { sceneStart = elapsed; d.painted(); }
            performed = true;
        } else if (performed && !done) {
            check(elapsed - sceneStart >= 800 && elapsed - sceneStart <= 1400, "short autonomous scene");
            done = true;
        }
        if (localShow(f) && !activity) {
            check(elapsed >= 2900 && elapsed <= 5100, "late ledge activity");
            d.painted();
            d.capture("rest");
            activity = true;
        }
        check(d.support() == ledgeId && std::abs(f.y - landing.y) < .001 &&
              !d.life().quiet_left_ms, "incorrect ledge contact or manual lock");
        if (insistFresh && elapsed >= 34000 && elapsed < 80000) d.list.fail();
        if (insistFresh && elapsed >= 80000) d.list = scene(window);
        const auto before = d.reads();
        elapsed += wake(d);
        if (!d.support()) check(d.reads() == before + 1, "departure without fresh support");
    }
    check(done, "no ledge scene between landing and normal departure");
    check(activity && elapsed >= (insistFresh ? 80000u : 35000u) && elapsed < 90000 &&
          !d.support() && f.has(PV_FLAG_AIRBORNE) && !f.has(PV_FLAG_ROAM_AIR) &&
          f.y == landing.y, "unbounded stay, stale departure or return teleport");
    const auto edge = f.x;
    auto moved = window;
    moved.top += 25;
    d.list = scene(moved);
    elapsed = 0;
    while (f.has(PV_FLAG_AIRBORNE) && elapsed < 5000) {
        elapsed += wake(d);
        check(!d.support() && (edge < 500 - f.size / 2 ? f.x <= edge : f.x >= edge),
              "return crossed center or reattached to original ledge");
    }
    check(f.y == room.bottom - f.size && !d.support() && !d.life().quiet_left_ms,
          "return missed floor");
}

template<class Driver>
void interruptedFlight(Driver& d, bool stale) {
    takeoff(d, high);
    const auto& f = d.frame();
    for (Time t = 0; f.event == PV_EVT_ROAM_FLY_UP && t < 4000; ) t += wake(d);
    check(f.event == PV_EVT_ROAM_FLY_DOWN && !d.support(), "missing autonomous descent");
    const auto before = d.reads();
    if (stale) {
        d.wake(151);
        check(d.reads() == before && d.late() == 1 && !d.support(), "late sample backdated");
        d.list = {};
    } else {
        d.list = scene({0, 515, 1000, 685}, 42);
        d.wake(80);
        check(d.reads() == before + 1 && !d.late(), "missing in-air resample");
    }
    check(!f.has(PV_FLAG_ROAM_AIR) && f.has(PV_FLAG_AIRBORNE), "lost target retained lift");
    for (int i = 0; i < 500 && f.has(PV_FLAG_AIRBORNE); ++i) wake(d);
    check(stale ? !d.support() && f.y == room.bottom - f.size :
          d.support() == 42 && std::abs(f.y + f.size * 250. / 256. - 515) < .001,
          "failed or changed observation lost lower catch or kept stale support");
}

template<class Driver>
void noWindows(Driver& d) {
    Time elapsed = 0, prior = 0;
    unsigned idleFrames = 0;
    while (elapsed < 600000) {
        const auto before = d.ground();
        elapsed += wake(d);
        if (localShow(d.frame())) ++idleFrames;
        if (d.ground() != before) {
            check(!prior || elapsed - prior >= 30000, "ground survey burst");
            prior = elapsed;
        }
        check(!d.support() && !d.air() && !d.frame().has(PV_FLAG_ROAM_AIR), "flight without a window");
    }
    check(idleFrames && d.ground() > 0 && d.ground() <= 20 && d.reads() == d.ground(),
          "empty desktop sampling budget or missing idle shows");
}

template<class Driver>
void tired(Driver& d) {
    check(d.life().energy == 20 && d.life().mind == PV_MIND_RESTING, "initial rest");
    d.list = scene(high);
    Time t = 0;
    while (d.life().mind == PV_MIND_RESTING && t < 60000) {
        t += wake(d);
        check(!d.ground() && !d.reads() && !d.air(), "tired survey");
    }
    check(d.life().energy >= 45 && d.life().mind != PV_MIND_RESTING, "premature end of rest");
    const auto restored = t;
    while (!d.ground() && t - restored < 57000) t += wake(d);
    check(d.ground() == 1 && t - restored >= 25000 && !d.air(), "charged sleeping time to survey");
}

template<class Driver>
void rejectedRoute(Driver& d, unsigned scenario) {
    if (scenario < 2) {
        d.list = scene(scenario == 0 ? Area{100, 40, 900, 360} : Area{716, 360, 768, 650});
        for (Time t = 0; !d.ground() && t < 57000; ) t += wake(d);
    } else {
        prepare(d, high);
        if (scenario == 2) {
            d.list = scene({60, 20, 980, 700}, 42);
            d.list.add(ledgeId, high, room, {96});
        } else if (scenario == 3) d.list = {};
        else if (scenario == 4) d.list.fail();
        else if (scenario == 5) d.list = scene(high, 43);
        else d.list = scene({100, 361, 900, 650});
        for (Time t = 0; d.ground() == 2 && t < 620; ) t += wake(d);
    }
    const auto count = scenario < 2 ? 1u : 3u;
    d.list = scene(high);
    for (Time t = 0; t < 20000; ) {
        check(d.ground() == count && !d.support() && !d.air() &&
              !d.frame().has(PV_FLAG_ROAM_AIR), "unsafe route or retry burst");
        t += wake(d);
    }
}

} // namespace pv::test
