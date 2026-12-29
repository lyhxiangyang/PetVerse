#pragma once
#include "fixtures.hpp"
#include "../play.hpp"
#include "../roam_contacts.hpp"

namespace pv::test {

class PlayStream {
    const Pack& pack_;
    std::unique_ptr<void, decltype(&pv_close)> core_;
    WindowWatch watch_;
    Time now_ = 1000;
    Velocity velocity_;
    Epoch epoch_;
    unsigned reads_ = 0;
    Frame frame_{};
    void refresh() {
        pv_windows(core_.get(), list.data(), list.count());
        ++reads_;
    }
    void drag(double x, double y) {
        pv_drag(core_.get(), x, y);
        frame_ = step(0);
    }
    int invoke(Ticket token, unsigned op) {
        PvEchoState result{};
        const int status = pv_echo(core_.get(), epoch_, token, op, &result);
        if (status != PV_PACK_OK) check(!result.phase && !result.token && !result.input_count &&
                                       !result.replay_count && !result.flags, "uncleared echo error");
        tick(0);
        return status;
    }
public:
    WindowSnapshot list;
    explicit PlayStream(const Pack& pack, int size)
        : pack_(pack), core_(openSession(":memory:", pack.handle.get(), PV_OPEN_PREVIEW), pv_close) {
        syncLife(core_.get());
        pv_bounds(core_.get(), 0, 0, 1000, 720);
        check(!pv_adopt(core_.get(), ""), "play adoption");
        epoch_ = epochOf(core_.get());
        command(size == 96 ? Command::Small : Command::Large);
    }
    const Frame& frame() const { return frame_; }
    PvLifeSnapshot life() const { return snapshotOf(core_.get()); }
    Frame step(Time dt) {
        PvFrameEx raw{};
        check(!pv_step_v2(core_.get(), dt, &raw) && Frame(raw).valid(pack_.info), "play stream frame");
        return Frame(raw);
    }
    unsigned reads() const { return reads_; }
    std::uint64_t support() const { return pv_support(core_.get()); }
    Time delay() const {
        return watch_.delay(now_, frame_.next_ms, support() != 0, frame_.has(PV_FLAG_AIRBORNE));
    }
    void tick(Time ms) {
        now_ += ms;
        frame_ = watch_.advance(*this, frame_.has(PV_FLAG_AIRBORNE), now_, ms, [this] { refresh(); });
    }
    void command(Command code) {
        if (code == Command::Find) check(!pv_play_reset(core_.get(), epoch_), "play reset");
        check(!pv_command(core_.get(), epoch_, id(code)), "play command");
        tick(0);
    }
    void begin(double x, double y) {
        check(!pv_play_reset(core_.get(), epoch_), "drag boundary");
        velocity_.reset(now_, {x, y});
        drag(x, y);
    }
    void move(double x, double y, Time elapsed, bool up) {
        tick(elapsed);
        velocity_.add(now_, {x, y});
        drag(x, y);
        if (up) {
            refresh();
            watch_.sampled(now_);
            const auto v = velocity_.release();
            pv_release_2d(core_.get(), v.x, v.y);
            tick(0);
        }
    }
    void cancelDrag() {
        pv_cancel_drag(core_.get());
        tick(0);
    }
    void open() { check(!invoke(0, PV_ECHO_OPEN), "echo open"); }
    PvEchoState state() const {
        PvEchoState s{};
        check(!pv_echo(core_.get(), epoch_, 0, PV_ECHO_STATE, &s), "read echo");
        return s;
    }
    bool tap(Time elapsed) {
        const auto token = state().token;
        tick(elapsed);
        const auto status = invoke(token, PV_ECHO_TAP);
        check(!status || status == PV_PACK_REJECTED, "echo tap status");
        return !status;
    }
    bool rejectStale(Ticket token) {
        const auto live = state().token;
        PvEchoState out{};
        return invoke(token, PV_ECHO_CLOSE) == PV_PACK_REJECTED &&
               pv_echo(core_.get(), epoch_ + 1, live, PV_ECHO_TAP, &out) == PV_STALE_EPOCH &&
               pv_play_reset(core_.get(), epoch_ + 1) == PV_STALE_EPOCH && state().token == live;
    }
    void close() { check(!invoke(state().token, PV_ECHO_CLOSE), "echo close"); }
    void boundary() {
        check(!pv_play_reset(core_.get(), epoch_), "synchronous play reset");
        tick(0);
    }
    void place() {
        command(Command::Find);
        list = platform();
        const int y = 420 - static_cast<int>(frame_.size) + 5;
        begin(380, y);
        move(380, y, 80, true);
        tick(350);
        check(support() == ledgeId, "boundary support");
    }
    void sample(Time elapsed) {
        watch_.invalidate();
        tick(elapsed);
    }
    void pressDuringEcho() {
        command(Command::Find);
        open();
        const auto shown = frame_.displayed();
        const auto ticket = pv_probe_touch_v2(core_.get(), &shown, .5, .4);
        check(ticket && state().token, "probe during echo");
        tick(20);
        close();
        boundary();
        tick(501);
        check(pv_commit_touch(core_.get(), ticket) >= PV_PACK_OK &&
              pv_commit_touch(core_.get(), ticket) == PV_PACK_REJECTED,
              "echo CLOSE or host reset invalidated press");
    }
    void painted() const {
        check(pv_pack_uses_tile(pack_.handle.get(), frame_.physical) == 1, "unbound play tile");
    }
    void capture(const char*) const {}
    void image(bool) const {} // Native owner-drawn evidence only on Windows.
};

inline std::bitset<actionCount> exercisePlay(const Pack& star, const Pack& rain) {
    check(pv_echo_api_version() == PV_ECHO_API_VERSION, "echo version");
    std::bitset<actionCount> seen;
    for (const auto* pack : {&star, &rain}) {
        const bool qingya = pack == &rain;
        check(pack->info.schema == PV_PACK_SCHEMA && pack->info.clip_count == (qingya ? 95U : 84U) &&
              pack->text(PV_TEXT_VERSION, 0) == (qingya ? "1.4.0" : "0.13.0"), "play pack version");
        const auto events = eventCount([&](unsigned code) {
            unsigned kind = 0;
            check(!pv_pack_capability(pack->handle.get(), code, &kind), "play event lookup");
            return kind;
        });
        for (const int size : {96, 104}) {
            PlayStream driver(*pack, size);
            const auto evidence = playScenes(driver, size, qingya);
            seen |= evidence.star;
            driver.command(Command::Normal);
            driver.command(Command::Resume);
            seen |= contacts(driver, qingya, size);
            std::cout << "PASS " << pack->text(PV_TEXT_DISPLAY_NAME, 0) << " " << size << "pt " << events
                      << " events, ride, brake, catch, place, swing, release, echo, reduced, stale\n";
        }
    }
    return seen;
}
} // namespace pv::test
