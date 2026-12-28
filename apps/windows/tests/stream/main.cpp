// Optional, off-Windows integration test. Link to the real Rust staticlib.
#include "../tease.hpp"
#include <bitset>
#include <fstream>
#include <iostream>
#include <memory>
#include <set>

namespace pv::test {

class Driver {
    std::unique_ptr<void, decltype(&pv_close)> core_{nullptr, pv_close};
    WindowSnapshot& list_;
    Area screen_{};
    Scale dpi_{};
    WindowWatch watch_;
    Deadline animation_;
    PointerWatch pointer_;
    std::optional<Point> target_;
    unsigned samples_ = 0;
    Time now_ = 0;
    unsigned reads_ = 0;
    PvFrame frame_{};
    std::bitset<actionCount> seen_;

    void refresh() {
        pv_windows(core_.get(), list_.data(), list_.count());
        ++reads_;
    }

public:
    explicit Driver(WindowSnapshot& list) : list_(list) { reset(work, scale); }
    void reset(Area screen, Scale dpi) {
        core_.reset(pv_open(":memory:"));
        watch_ = {};
        pointer_ = {};
        animation_ = {};
        target_.reset();
        screen_ = screen;
        dpi_ = dpi;
        check(core_ && pv_version() == 1 && sizeof(PvFrame) == 56, "open v1");
        pv_bounds(core_.get(), dpi.points(screen.left), dpi.points(screen.top),
                  dpi.points(screen.right), dpi.points(screen.bottom));
        check(!pv_adopt(core_.get(), ""), "adoption");
        command(Command::Find);
    }
    PvFrame step(Time elapsed) {
        PvFrame f{};
        check(!pv_step(core_.get(), elapsed, &f), "pv_step");
        checkFrame(f);
        if (!transition(f.tile)) seen_.set(f.action - 1);
        return f;
    }
    void tick(Time elapsed) {
        now_ += elapsed;
        const auto before = frame_;
        frame_ = watch_.advance(*this, frame_.action, now_, elapsed, [this] { refresh(); });
        pointer_.update(*this, frame_, now_, true, [this] {
            ++samples_;
            return target_ ? nearby(*target_, screen_, dpi_, frame_) : PointerSample{};
        });
        animation_.frame(now_, before, frame_);
    }
    void command(Command command) {
        pointer_.clear(*this, frame_);
        pv_event(core_.get(), id(command));
        tick(0);
    }
    void replies() {
        command(Command::Open);
        for (unsigned i = 0; i < 12; ++i) {
            char text[512]{};
            check(pv_reply(core_.get(), i / 4, text, sizeof(text)) > 0, "chat reply");
            tick(0);
            check(frame_.action == 15 || frame_.action == 4, "unexpected chat gesture");
        }
        command(Command::Close);
    }
    bool complete() const { return seen_.all(); }
    void drop(double x = dropX, double y = dropY) {
        pointer_.clear(*this, frame_);
        pv_drag(core_.get(), x, y);
        frame_ = step(0);
        check(frame_.action == 5, "drag");
        refresh();
        watch_.sampled(now_);
        pv_release_2d(core_.get(), 0, 0);
        tick(0);
    }
    void toss(int x, int y, int dx, int dy, Time ms) {
        pointer_.clear(*this, frame_);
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
    void pointer(PointerSample p) {
        pv_pointer(core_.get(), p.point.x, p.point.y, static_cast<std::uint32_t>(p.kind));
    }
    Time pointerDelay() const { return pv_pointer_delay(core_.get()); }
    Time pointerWake() const { return pointer_.remaining(now_); }
    void target(Point p) { target_ = p; }
    unsigned samples() const { return samples_; }
    void perform(const Show& show) { command(show.command); }
    void highFive() { command(Command::Pat); }
    void showImage(const Show&) const { std::cout << "Performance tile " << frame_.tile << '\n'; }
    Time delay() const {
        return watch_.delay(now_, earlier(animation_.remaining(now_), pointerWake()),
                            support() != 0, frame_.action);
    }
    const PvFrame& frame() const { return frame_; }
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
                          !gesture.down(p, 0, {500, 3, 3, 6, 6}, touchAt(f, p, side)) &&
                          gesture.up() == Release::Pending && !gesture.flush(500), "premature zone press");
                const auto event = gesture.flush(501);
                check(event == zone.event, "zone press did not use local coordinates");
                driver.command(*event);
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
        pv::WindowSnapshot list;
        {
            pv::test::Driver transitionDriver(list);
            pv::test::Timeline timeline;
            for (const int size : {96, 104})
                pv::test::transitions(transitionDriver, list, timeline, size);
            const auto tease = pv::test::tease(transitionDriver, list, timeline);
            timeline.layout();
            if (argc == 2) {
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
            pv::test::writePlayReport(std::cout, pv::actionTiles, seen, tease);
            std::cout << '}' << std::endl;
        }
        pv::test::Driver driver(list);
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
        const auto play = pv::test::chase(driver, list);
        std::cout << play.waves << " wave responses, " << play.rounds << " rounds, swat tiles=" << play.swats.count()
                  << ", chase tiles=" << play.leaps.count() << std::endl;
        driver.tick(667);
        pv::test::check(pv::test::performances(driver) == 72, "short performance stream");
        pv::test::actions(driver);
        std::cout << "PASS " << pv::actionCount << " live actions and desktop scenes\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
    return 0;
}
