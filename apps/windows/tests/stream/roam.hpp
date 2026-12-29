#pragma once
#include "fixtures.hpp"
#include "../roam.hpp"
#include "../../src/ledge.hpp"

namespace pv::test {

class RoamStream {
    const Pack& pack_;
    LedgeBridge bridge_;
    std::optional<FixedProfile> profile_;
    std::unique_ptr<void, decltype(&pv_close)> session_;
    Epoch epoch_;
    Time now_ = 1000;
    WindowWatch watch_;
    Deadline animation_;
    Frame frame_;
    unsigned reads_ = 0, ground_ = 0, air_ = 0, late_ = 0;
    void refresh(Sample type) {
        if (type != Sample::Late) ++reads_;
        if (type == Sample::Passive) {
            if (!list.reliable()) {
                check(bridge_.send(*this, PV_LEDGE_MISS, bridge_.state(*this).token), "missed support");
                if (!support()) pv_windows(session_.get(), nullptr, 0);
            } else if (support()) {
                check(bridge_.send(*this, PV_LEDGE_SAMPLE, 0, &list), "roam support");
            } else pv_windows(session_.get(), list.data(), list.count());
            return;
        }
        if (type == Sample::Ground) ++ground_;
        if (type == Sample::Air) ++air_;
        if (type == Sample::Late) ++late_;
        const bool good = type != Sample::Late && list.reliable();
        check(!pv_roam_scene(session_.get(), epoch_, good ? PV_ROAM_FRESH : PV_ROAM_FAILED,
                             good ? list.data() : nullptr, good ? list.count() : 0), "roam scene reply");
    }

public:
    int ledge(Epoch binding, Ticket token, unsigned op, const WindowSnapshot* rows, PvLedgeState& out) {
        return pv_ledge(session_.get(), binding, token, op, rows ? rows->data() : nullptr,
                        rows ? rows->count() : 0, &out);
    }
    WindowSnapshot list;
    std::bitset<actionCount> seen;
    RoamStream(const Pack& pack, int size, const std::filesystem::path& path)
        : pack_(pack), profile_(std::in_place, path, "roam"),
          session_(openSession(profile_->path.string(), pack.handle.get(), PV_OPEN_SINGLE), pv_close),
          epoch_(epochOf(session_.get())) {
        auto* ctx = session_.get();
        syncLife(ctx);
        check(!pv_command(ctx, epoch_, id(size == 96 ? Command::Small : Command::Large)), "roam size");
        bridge_.enable(*this, epoch_);
        pv_bounds(ctx, 0, 0, 1000, 720);
        check(!pv_roam_scene(ctx, epoch_, PV_ROAM_READY, nullptr, 0), "roam availability");
        wake(0);
    }
    RoamStream(const Pack& pack, int size, const std::filesystem::path& path, bool reopen)
        : pack_(pack), session_(openSession(path.string(), pack.handle.get(), PV_OPEN_SINGLE), pv_close) {
        auto* ctx = session_.get();
        syncLife(ctx);
        if (!reopen) {
            check(!pv_adopt(ctx, ""), "roam adoption");
            check(!pv_command(ctx, epochOf(ctx), id(size == 96 ? Command::Small : Command::Large)), "new size");
        }
        epoch_ = epochOf(ctx);
        bridge_.enable(*this, epoch_);
        pv_bounds(ctx, 0, 0, 1000, 720);
        wake(0);
        check(frame_.size == size && !support() && !pv_roam_scene(ctx, epoch_, PV_ROAM_READY, nullptr, 0),
              "saved size or stale landing");
        wake(0);
    }
    void finish() {
        check(!pv_roam_scene(session_.get(), epoch_, PV_ROAM_BUSY, nullptr, 0), "retire trip");
        syncLife(session_.get(), PV_HOST_EXIT, adoption + now_ - 1000);
    }
    const Frame& frame() const { return frame_; }
    unsigned reads() const { return reads_; }
    unsigned ground() const { return ground_; }
    unsigned air() const { return air_; }
    unsigned late() const { return late_; }
    std::uint64_t support() const { return pv_support(session_.get()); }
    PvLifeSnapshot life() const { return snapshotOf(session_.get()); }
    Time delay() const {
        return watch_.delay(now_, animation_.remaining(now_), support() != 0, frame_.has(PV_FLAG_AIRBORNE));
    }
    Frame step(Time dt) {
        PvFrameEx raw{};
        check(!pv_step_v2(session_.get(), dt, &raw) && Frame(raw).valid(pack_.info), "roam stream frame");
        return Frame(raw);
    }
    void wake(Time dt) {
        const auto before = frame_;
        now_ += dt;
        frame_ = watch_.advance(*this, before, now_, dt, [this](Sample type) { refresh(type); });
        animation_.frame(now_, before, frame_);
        if (pack_.info.clip_count == actionCount) {
            checkFrame(frame_);
            if (!transition(frame_)) seen.set(actionIndex(frame_.action));
        }
    }
    void painted() const {
        check(pv_pack_uses_tile(pack_.handle.get(), frame_.physical) == 1, "missing roam cell");
    }
    void capture(const char*) const {} // Native DIBs are checked by the hidden Windows test.
};

inline std::bitset<actionCount> roamStreams(const Pack& star, const Pack& rain, const std::filesystem::path& root) {
    std::bitset<actionCount> seen;
    for (const auto* pack : {&star, &rain}) for (const int size : {96, 104}) {
        const auto fixture = root / (pack == &star ? "starmoon-19.sqlite3" : "qingya-19.sqlite3");
        const auto single = root / "roam-single.sqlite3";
        check(!std::filesystem::exists(single), "unexpected isolated roaming file");
        for (const bool reopen : {false, true}) {
            RoamStream d(*pack, size, single, reopen);
            takeoff(d, high);
            for (Time t = 0; d.frame().has(PV_FLAG_ROAM_AIR) && t < 4000; ) t += wake(d);
            check(d.support() == ledgeId, "empty or reopened SINGLE landing");
            seen |= d.seen;
            d.finish();
        }
        check(std::filesystem::remove(single), "close roaming store");
        {
            RoamStream d(*pack, size, root / (pack == &star ? "starmoon-tired.sqlite3" : "qingya-tired.sqlite3"));
            tired(d);
        }
        for (unsigned i = 0; i < 12; ++i) {
            RoamStream d(*pack, size, fixture);
            if (!i) journey(d, size == 96 ? high : Area{120, 360, 520, 650}, false, size == 104);
            else if (i == 1) journey(d, low, true, false);
            else if (i == 2 || i == 3) interruptedFlight(d, i == 3);
            else if (i == 4) noWindows(d);
            else rejectedRoute(d, i - 5);
            seen |= d.seen;
        }
        std::cout << "PASS " << pack->text(PV_TEXT_DISPLAY_NAME, 0) << ' ' << size
                  << "pt flight, hop, ledge stay, fresh departure, lower catch, stale and no-window schedule\n";
    }
    return seen;
}

} // namespace pv::test
