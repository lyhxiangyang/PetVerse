// Optional, off-Windows integration test. Link to the real Rust staticlib.
#include "fixtures.hpp"
#include "speech.hpp"
#include "../life.hpp"
#include <bitset>
#include <fstream>
#include <iostream>
#include <memory>
#include <set>

namespace pv::test {

class Driver {
    const Pack& pack_;
    std::unique_ptr<void, decltype(&pv_close)> core_{nullptr, pv_close};
    WindowSnapshot& list_;
    WindowWatch watch_;
    Visibility visibility_;
    Deadline animation_;
    Time now_ = 0;
    unsigned reads_ = 0;
    Frame frame_{};
    std::bitset<actionCount> seen_;

    void refresh() {
        pv_windows(core_.get(), list_.data(), list_.count());
        ++reads_;
    }

public:
    std::int64_t calendar_ = adoption;
    Driver(WindowSnapshot& list, const Pack& pack, const FixedProfile* fixed = nullptr)
        : pack_(pack), list_(list) {
        core_.reset(pv_open_pack(fixed ? fixed->path.string().c_str() : ":memory:", pack_.handle.get()));
        check(core_ && pv_version() == 1 && sizeof(PvFrame) == 56, "open pack");
        syncLife(core_.get());
        area(work);
        if (fixed) command(Command::Find);
        else {
            syncLife(core_.get());
            check(!pv_adopt(core_.get(), ""), "life adoption");
            tick(0);
            for (int i = 0; i < 400 && frame_.action != 15; ++i) tick(16);
            check(frame_.action == 15, "adoption landing");
        }
        check(life().days == 1, "initial day");
    }
    void finish() { syncLife(core_.get(), PV_HOST_EXIT, calendar_); }
    PvLifeSnapshot life() const { return snapshotOf(core_.get()); }
    void dateAt(std::int64_t elapsed) {
        calendar_ = adoption + elapsed;
        check(!pv_life_sync(core_.get(), calendar_, -300, 0), "date refresh");
        command(Command::Open);
        command(Command::Close);
    }
    void source(bool Visibility::*flag, bool value) {
        visibility_.*flag = value;
        syncLife(core_.get(), visibility_.mask(), calendar_);
        if (visibility_.hidden()) animation_ = {};
        else area(work);
        tick(0);
    }
    void sleep() { source(&Visibility::asleep, true); }
    void gap(Time ms) { calendar_ += ms; }
    void wake() { source(&Visibility::asleep, false); }
    void lock(bool locked) { source(&Visibility::locked, locked); }
    void display(bool on) { source(&Visibility::displayOff, !on); }
    void area(Area screen) {
        pv_bounds(core_.get(), scale.points(screen.left), scale.points(screen.top),
                  scale.points(screen.right), scale.points(screen.bottom));
    }
    Frame step(Time elapsed) {
        PvFrameEx raw{};
        check(!pv_step_ex(core_.get(), elapsed, &raw), "pv_step_ex");
        const Frame f(raw);
        check(f.valid(pack_.info), "frame bounds");
        checkFrame(f);
        if (!transition(f.tile)) seen_.set(actionIndex(f.action));
        return f;
    }
    void tick(Time elapsed) {
        now_ += elapsed;
        const auto before = frame_;
        frame_ = watch_.advance(*this, frame_.has(PV_FLAG_AIRBORNE), now_, elapsed, [this] { refresh(); });
        animation_.frame(now_, before, frame_);
    }
    void command(Command command) {
        pv_event(core_.get(), id(command));
        tick(0);
    }
    void replies() {
        constexpr unsigned expected[]{PV_BUBBLE_CLOUD, PV_BUBBLE_MIST, PV_BUBBLE_BURST, PV_BUBBLE_NIGHT,
            PV_BUBBLE_EARS, PV_BUBBLE_MIST, PV_BUBBLE_NOTE, PV_BUBBLE_EARS,
            PV_BUBBLE_BURST, PV_BUBBLE_NOTE, PV_BUBBLE_BURST, PV_BUBBLE_NIGHT};
        check(pv_pack_welcome_bubble(pack_.handle.get()) == PV_BUBBLE_CLOUD, "bundled welcome");
        command(Command::Open);
        char text[512]{};
        std::array<std::string, 12> lines{};
        uint32_t theme = 0;
        for (unsigned i = 0; i < std::size(expected); ++i) {
            theme = 77;
            check(!pv_reply_ex(core_.get(), i / 4, text, 1, &theme) && theme == 77 &&
                  !pv_reply_ex(core_.get(), i / 4, text, sizeof(text), nullptr), "invalid reply outputs");
            const auto bytes = pv_reply_ex(core_.get(), i / 4, text, sizeof(text), &theme);
            check(bytes && bytes < sizeof(text) && text[bytes] == 0 && theme == expected[i],
                  "chat reply, theme or cursor after rejected call");
            lines[i] = text;
            tick(0);
            check(frame_.action == 15 || frame_.action == 4, "unexpected chat gesture");
        }
        for (unsigned i = 0; i < lines.size(); ++i) {
            const auto count = i % 2 == 0 ? pv_reply(core_.get(), i / 4, text, sizeof(text)) :
                pv_reply_ex(core_.get(), i / 4, text, sizeof(text), &theme);
            check(count && lines[i] == text && (!(i % 2) || theme == expected[i]), "shared legacy cursor");
        }
        command(Command::Close);
        std::cout << "PASS real welcome and 12 reply themes, failure atomicity and shared legacy cursor\n";
    }
    bool complete() const { return seen_.all(); }
    void drop(double x = dropX, double y = dropY) {
        pv_drag(core_.get(), x, y);
        frame_ = step(0);
        check(frame_.action == 5, "drag");
        refresh();
        watch_.sampled(now_);
        pv_release_2d(core_.get(), 0, 0);
        tick(0);
    }
    void toss(int x, int y, int dx, int dy, Time ms) {
        Velocity speed;
        const Vector from{x - scale.points(dx), y - scale.points(dy)};
        speed.reset(now_, from);
        pv_drag(core_.get(), from.x, from.y);
        frame_ = step(0);
        now_ += ms;
        speed.add(now_, {double(x), double(y)});
        pv_drag(core_.get(), x, y);
        refresh();
        watch_.sampled(now_);
        const auto velocity = speed.release();
        pv_release_2d(core_.get(), velocity.x, velocity.y);
        tick(0);
    }
    void image(const wchar_t*) const { std::cout << "Sprite tile " << frame_.tile << '\n'; }
    std::uint64_t support() const { return pv_support(core_.get()); }
    unsigned reads() const { return reads_; }
    Time pointerStubs() {
        const auto verify = [&] {
            return checkPointerStubs(
                [&](double x, double y, unsigned valid) { pv_pointer(core_.get(), x, y, valid); },
                [&] { return pv_pointer_delay(core_.get()); },
                [&](Time dt) { tick(dt); return frame_; });
        };
        const auto floor = verify();
        drop(-1000, -400);
        const auto edge = verify();
        drop(-984, -96);
        tick(350);
        const auto corner = verify();
        command(Command::Find);
        return std::max({floor, edge, corner});
    }
    void perform(const Show& show) {
        check(!pv_perform(core_.get(), show.index), "pv_perform");
        tick(0);
    }
    Ticket probe(Point p, int side) const {
        const auto displayed = frame_.displayed();
        return pv_probe_touch(core_.get(), &displayed, (p.x + .5) / side, (p.y + .5) / side);
    }
    int commit(Ticket ticket) {
        const int status = pv_commit_touch(core_.get(), ticket);
        tick(0);
        return status;
    }
    void highFive() {
        check(frame_.has(PV_FLAG_CAN_ACCEPT) && commit(probe({48, 48}, 96)) == PV_PACK_OK,
              "missed high five");
    }
    void showImage(const Show&) const { std::cout << "Performance tile " << frame_.tile << '\n'; }
    Time delay() const {
        return watch_.delay(now_, animation_.remaining(now_), support() != 0,
                            frame_.has(PV_FLAG_AIRBORNE));
    }
    const Frame& frame() const { return frame_; }
    void enter() { command(Command::Hover); }
    void leave() { command(Command::Leave); }
    std::vector<Pixel> sprite() const { return {}; }
    void scene(const wchar_t*, const WindowSnapshot&) const {
        std::cout << "support=" << support() << " x=" << frame_.x << " y=" << frame_.y << '\n';
    }
};

void touches(Driver& driver) {
    unsigned clicks = 0;
    for (const auto size : {96, 104}) {
        driver.command(size == 96 ? Command::Small : Command::Large);
        driver.command(Command::Find);
        for (const auto left : {false, true}) {
            driver.drop(left ? -size : -1000, -400);
            driver.drop(-540, -size);
            driver.tick(350);
            for (const auto& zone : front) {
                driver.command(Command::Sit);
                original(driver, 15);
                const auto f = driver.frame();
                const int side = scale.pixels(f.size);
                const auto p = zone.local(side, left);
                Gesture gesture;
                check(f.facing_left == unsigned(left) &&
                          !gesture.down(p, 0, {500, 3, 3, 6, 6}, driver.probe(p, side)) &&
                          gesture.up() == Release::Pending && !gesture.flush(500), "premature zone press");
                const auto event = gesture.flush(501);
                check(event && driver.commit(event) == (zone.action == 4 ? PV_TOUCH_PAT_EFFECT : PV_PACK_OK),
                      "zone press did not use local coordinates");
                check(driver.frame().action == zone.action, "wrong zone action");
                original(driver, zone.action);
                ++clicks;
            }
        }
    }
    driver.command(Command::Small);
    driver.command(Command::Find);
    std::cout << clicks << " zone clicks" << std::endl;
}

void actions(Driver& driver) {
    driver.command(Command::Stand);
    const auto mood = driver.frame().mood;
    driver.command(Command::Hover);
    driver.tick(200);
    check(driver.frame().action == 17 && driver.frame().mood == mood, "hover");
    original(driver, 17);
    driver.command(Command::Leave);
    driver.command(Command::Sit);
    check(driver.frame().action == 15, "front sit");
    driver.command(Command::Stand);
    driver.command(Command::Run);
    check(driver.frame().action == 18, "run");
    const double x = driver.frame().x;
    driver.tick(125);
    check(std::abs(std::abs(driver.frame().x - x) - 25) < 1, "run speed");
    driver.replies();
    driver.drop(-500, -720);
    check(driver.frame().action == 14, "hang");
    driver.drop(-1000, -460);
    check(driver.frame().action == 12, "peek");
    driver.tick(2100);
    check(driver.frame().action == 13, "climb");
    driver.command(Command::Find);
    driver.command(Command::Stand);
    for (int i = 0; i < 28800; ++i) {
        driver.tick(125);
        if (driver.complete()) return;
    }
    throw std::runtime_error("incomplete action coverage");
}

} // namespace pv::test

int main(int argc, char** argv) {
    try {
        using namespace pv::test;
        const Pack pack(argc >= 3 ? argv[2] : "assets/starmoon/manifest.json");
        fixture(Pack(argc >= 4 ? argv[3] : "assets/tests/fixtures/grid-a.json"), false);
        fixture(Pack(argc >= 5 ? argv[4] : "assets/tests/fixtures/grid-b.json"), true);
        pv::WindowSnapshot list;
        LifeEvidence life;
        for (int i = 0; i < 5; ++i) {
            Driver driver(list, pack);
            if (!i) dates(driver, life);
            else if (i == 1) oneReunion(driver, life);
            else if (i == 2) quietAndInterrupt(driver);
            else if (i == 3) lockedWake(driver, life);
            else reunionHover(driver, life);
            driver.finish();
        }
        std::cout << "PASS calendar rollback, sleep, quiet and direct interruption, "
                  << life.count << " reunion with dx=" << life.dx << '\n';
        std::cout << "PASS locked wake " << life.lockedCount
                  << " reunion, 30000/30001 ms, display power, 50/199/200 ms hover\n";
        const auto input = argc > 5 ? std::filesystem::path(argv[5]) :
            std::filesystem::path(argv[0]).parent_path() / "test-profile.sqlite3";
        retrySpeech(pack, input);
        Autonomy routine;
        for (const auto prefix : {"first", "second"}) {
            FixedProfile fixed(input, prefix);
            Driver fresh(list, pack, &fixed);
            auto stream = autonomy(fresh);
            fresh.finish();
            if (routine.shows) check(routine.samples == stream.samples, "non-deterministic replay");
            routine = std::move(stream);
        }
        std::cout << routine.shows << " autonomous clips, nine distinct actions, five-minute hold and "
                  << routine.samples.size() << " matching samples\n";
        {
            FixedProfile fixed(input, "transitions");
            pv::test::Driver transitionDriver(list, pack, &fixed);
            pv::test::Timeline timeline;
            for (const int size : {96, 104})
                pv::test::transitions(transitionDriver, list, timeline, size);
            const auto glides = pv::test::glides(transitionDriver);
            const auto delay = transitionDriver.pointerStubs();
            transitionDriver.enter();
            pv::Time gate = 0;
            while (!transitionDriver.frame().has(PV_FLAG_HOVER_GREETING) && gate < 300) {
                transitionDriver.tick(1);
                ++gate;
            }
            check(gate == 200, "hover gate");
            transitionDriver.leave();
            timeline.layout();
            if (argc >= 2) {
                std::ofstream output(argv[1]);
                timeline.write(output);
            }
            std::cout << timeline.samples.size() << " transition samples, " << timeline.height
                      << " sequences at 96pt, all " << pv::transitionTiles
                      << " transition tiles at 96/104pt" << std::endl;
            std::set<unsigned> seen;
            for (const auto& s : timeline.samples) {
                if (pv::transition(s.shot.frame.tile)) seen.insert(s.shot.frame.tile);
            }
            std::cout << '{';
            pv::test::writeReport(std::cout, pv::actionTiles, seen, glides, gate, delay);
            std::cout << '}' << std::endl;
            transitionDriver.finish();
        }
        FixedProfile fixed(input, "actions");
        pv::test::Driver driver(list, pack, &fixed);
        pv::test::touches(driver);
        const auto paths = pv::test::flights(driver, list);
        for (std::size_t i = 0; i < paths.size(); ++i) {
            const auto& arc = paths[i];
            std::cout << pv::test::flicks[i].speed << " pt/s, apex " << arc.apex.x << ',' << arc.apex.y
                      << " at " << arc.spread << " ms, glide speed=" << arc.descent << ", landing "
                      << arc.landing.x << ',' << arc.landing.y << " at " << arc.duration << " ms" << std::endl;
        }
        const auto result = pv::test::windows(driver, list);
        std::cout << "flight samples=" << result.flightSamples << '/' << result.flightTicks
                  << ", losses=" << result.losses << ", floor samples=" << result.floorSamples << std::endl;
        pv::test::check(pv::test::performances(driver) == 72, "short performance stream");
        pv::test::actions(driver);
        driver.finish();
        std::cout << "PASS " << pv::actionCount << " live actions and desktop scenes\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
    return 0;
}
