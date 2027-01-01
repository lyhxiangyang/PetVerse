#pragma once

#include "ledge.hpp"
#include "../ground_cases.hpp"
#include "../../src/chain_art.hpp"

namespace pv::test {

// A headless driver for the same ABI, window sampler, cue raster and press
// receipts used by App. No HWND, message pump or desktop source here.
class GroundStream {
    const Pack& pack_;
    const Atlas& atlas_;
    std::filesystem::path output_;
    FixedProfile file_;
    std::unique_ptr<void, decltype(&pv_close)> ctx_;
    Epoch epoch_;
    static constexpr Awake start = 0xffff3900ULL;
    Awake now_ = start, last_ = start;
    WindowWatch watch_;
    LedgeBridge bridge_;
    GroundPlay play_;
    Gesture gesture_;
    Frame frame_;
    unsigned reads_ = 0, verifies_ = 0;
    Time doubleMs_;
    Scale scale_;
    bool watching_ = false;
    std::vector<Pixel> sprite_, layer_;

    Time clock() const { return static_cast<Time>(now_); }
    void ready(bool value) {
        check(!pv_roam_scene(ctx_.get(), epoch_, value ? PV_ROAM_READY : PV_ROAM_BUSY, nullptr, 0),
              "companion availability");
    }
    void refresh(Sample reason, Awake deadline) {
        const auto s = status();
        const bool corner = s.phase == PV_LEDGE_PHASE_CORNER;
        if (!corner && reason != Sample::Late && reason != Sample::CrossLate) ++reads_;
        if (reason == Sample::Verify) {
            if (!corner) {
                ++verifies_;
                watch_.sampled(clock());
            }
            bridge_.verify(*this, s, list, now_, deadline);
        } else if (reason == Sample::Passive) {
            if (support()) bridge_.send(*this, PV_LEDGE_SAMPLE, 0, &list, now_);
            else pv_windows(ctx_.get(), list.data(), list.count());
        } else if (reason == Sample::Cross || reason == Sample::CrossLate) {
            if (reason == Sample::CrossLate || !list.reliable()) bridge_.send(*this, PV_LEDGE_MISS, s.token);
            else check(bridge_.send(*this, PV_LEDGE_AIR, s.token, &list), "autonomous AIR");
        } else {
            check(!pv_roam_scene(ctx_.get(), epoch_, PV_ROAM_FRESH, list.data(), list.count()),
                  "autonomous survey");
        }
    }

    void draw(const PvCompanionState& s) {
        const int side = scale_.pixels(frame_.size);
        sprite_.resize(static_cast<std::size_t>(side * side));
        rasterize(atlas_, frame_.physical, sprite_.data(), side, frame_.facing_left != 0, false);
        layer_.assign(sprite_.size(), {});
        if (!showsCue(s.phase)) return;
        const companion_art::Body body{side, frame_.size, frame_.facing_left != 0};
        check(frame_.event == PV_EVT_POSE_BASE && body.supported(sprite_.data()) &&
              !frame_.has(PV_FLAG_TRANSITION | PV_FLAG_INVITING), "cue over invalid frame");
        const Time elapsed = s.phase == PV_COMPANION_PHASE_BUBBLE_OFFER ? 4000 - s.left_ms :
                             s.phase == PV_COMPANION_PHASE_RHYTHM_OFFER ? 4500 - s.left_ms : 1000;
        companion_art::paint(layer_.data(), body, {s, elapsed});
        unsigned n = 0;
        for (int i = 0; i < side * side; ++i) if (layer_[i].a) {
            check(layer_[i].premultiplied() && sprite_[i].a >= 8 && body.inside({i % side, i / side}),
                  "unbacked cue, wrong mirror or DPI");
            ++n;
        }
        check(n > 4, "blank cue");
    }

public:
    WindowSnapshot list;
    GroundStream(const Pack& pack, const Atlas& atlas, const std::filesystem::path& profile,
                 const std::filesystem::path& folder, int size, int width, Time doubleMs, unsigned dpi)
        : pack_(pack), atlas_(atlas), output_(folder), file_(profile, "ground"),
          ctx_(openSession(file_.path.string(), pack.handle.get(), PV_OPEN_SINGLE), pv_close),
          epoch_(epochOf(ctx_.get())), doubleMs_(doubleMs), scale_{dpi} {
        check(!pv_life_sync(ctx_.get(), 1704099600000LL, 0, 0) && life().mood == 85 &&
              life().energy == 90 && life().play_habit == 12 && !life().quiet_left_ms, "ground fixture");
        check(!pv_command(ctx_.get(), epoch_, id(size == 96 ? Command::Small : Command::Large)), "game size");
        PvChainState chain{};
        check(!pv_chain(ctx_.get(), epoch_, 0, PV_CHAIN_ENABLE, nullptr, &chain), "chain enable at startup");
        bridge_.enable(*this, epoch_);
        play_.enable(*this, epoch_, companionOptions(pack_, bridge_.enabled(), true, doubleMs));
        pv_bounds(ctx_.get(), 0, 0, width, 720);
        ready(true);
        tick(0);
        check(game().enabled == 7 && !game().phase && !cue(), "startup ability or resumed play");
    }
    int ledge(Epoch binding, Ticket token, unsigned op, const WindowSnapshot* rows, PvLedgeState& out) {
        return pv_ledge(ctx_.get(), binding, token, op, rows ? rows->data() : nullptr, rows ? rows->count() : 0, &out);
    }
    int companion(Epoch binding, Ticket token, unsigned op, unsigned arg,
                  const PvFrameEx* shown, double u, double v, PvCompanionState& out) const {
        return pv_companion(ctx_.get(), binding, token, op, arg, shown, u, v, &out);
    }
    PvLedgeState status() { return bridge_.state(*this); }
    PvCompanionState game() const { return play_.state(*this); }
    const Frame& frame() const { return frame_; }
    unsigned reads() const { return reads_; }
    unsigned verifies() const { return verifies_; }
    std::uint64_t support() const { return pv_support(ctx_.get()); }
    Ticket cue() const { return play_.cue.token; }
    Ticket claim() const { return play_.press.ticket; }
    bool rejected(Ticket ticket) const { return pv_commit_touch(ctx_.get(), ticket) == PV_PACK_REJECTED; }
    PvLifeSnapshot life() const { return snapshotOf(ctx_.get()); }
    Time delay() const {
        return watch_.delay(clock(), earlier(frame_.next_ms, play_.press.delay(now_)),
                            support() != 0, frame_.has(PV_FLAG_AIRBORNE));
    }
    Frame step(Time dt) const {
        PvFrameEx raw{};
        check(!pv_step_v2(ctx_.get(), dt, &raw) && Frame(raw).valid(pack_.info), "companion frame");
        return Frame(raw);
    }
    void tick(Time dt) {
        const auto deadline = last_ + frame_.next_ms;
        elapse(dt);
        const auto delta = consumeAwake(last_, now_, true);
        frame_ = watch_.advance(*this, frame_, clock(), delta, [&](Sample reason) {
            refresh(reason, deadline);
        }, status().contact_ms);
        const auto press = play_.press;
        if (claim() && (!press.matches(epoch_, game(), gesture_.ticket()) || press.expired(now_))) {
            play_.cancel(*this, press.token);
            pv_cancel_touch(ctx_.get(), gesture_.cancel());
            frame_ = step(0);
        } else if (press.confirm && now_ >= press.confirm) {
            check(gesture_.waiting() && !pv_commit_touch(ctx_.get(), gesture_.cancel()), "offer commit");
            play_.press = {};
            ready(!watching_);
            frame_ = step(0);
        }
        const auto s = game();
        if (showsCue(s.phase)) {
            draw(s);
            play_.cue.show(s, last_, clock());
            if (!holdingOffer(s.phase)) check(frame_.next_ms && frame_.next_ms <= 50, "slow offer wake");
        } else play_.cue = {};
    }
    void elapse(Time dt) { now_ += dt; }
    void wake(Time dt) { tick(dt); }
    void watch(unsigned index) {
        if (index == 1) ready(true);
        watching_ = true;
        ready(false);
        tick(0);
    }
    void down() {
        const auto side = scale_.pixels(frame_.size);
        const auto local = chest(frame_, side);
        check(hasInk(sprite_.data(), side, local.x, local.y), "unbacked down");
        const auto ticket = play_.begin(*this, game(), frame_, local, side, last_, now_, clock(), clock(), doubleMs_);
        gesture_.down(local, clock(), {doubleMs_, 2, 2, 4, 4}, ticket);
        ready(false);
        tick(0);
    }
    void up() {
        tick(0);
        if (!claim()) return;
        if (play_.press.beat()) {
            check(!pv_commit_touch(ctx_.get(), gesture_.cancel()), "beat commit");
            play_.press = {};
            ready(!watching_);
        } else {
            check(gesture_.up() == Release::Pending, "offer up");
            play_.press.confirm = now_ + doubleMs_;
        }
        tick(0);
    }
    void restartWhileHeld() {
        PvIdentity before{}, after{};
        const auto ticket = claim(), token = game().token;
        check(ticket && token && !pv_identity(ctx_.get(), &before), "no pending receipt on exit");
        const auto when = 1704099600000LL + static_cast<std::int64_t>(now_ - start);
        check(!pv_life_sync(ctx_.get(), when, 0, PV_HOST_EXIT), "fixture exit while held");
        ctx_.reset();
        ctx_.reset(openSession(file_.path.string(), pack_.handle.get(), PV_OPEN_SINGLE));
        check(!pv_life_sync(ctx_.get(), when + 1000, 0, 0) && !pv_identity(ctx_.get(), &after) &&
              std::string(before.instance_id) == after.instance_id && !life().reward_left_ms,
              "lost adoption or awarded an unfinished round");
        const auto fresh = after.epoch;
        PvCompanionState s{};
        check(!companion(fresh, 0, PV_COMPANION_STATE, 0, nullptr, 0, 0, s) &&
              !s.enabled && !s.phase && !s.token && !s.ticket && rejected(ticket),
              "receipt, game or opt-in persisted across restart");
        GroundPlay games;
        games.enable(*this, fresh, companionOptions(pack_, false, true, doubleMs_));
        check(games.enabled() == bodyGames && !games.state(*this).phase &&
              companion(fresh, token, PV_COMPANION_CANCEL, 0, nullptr, 0, 0, s) == PV_PACK_REJECTED,
              "stale round reattached to a new binding");
    }
    void record(const char* label) {
        const auto s = game();
        draw(s);
        if (output_.empty()) return;
        const auto name = std::string(pack_.info.clip_count == 97 ? "qingya-" : "star-") + label +
            "-" + std::to_string(static_cast<int>(frame_.size)) + "-" +
            (frame_.facing_left ? "left" : "right") + "-" + std::to_string(scale_.dpi);
        std::cout << name << " t=" << now_ - start << " event=" << frame_.event << " tile="
                  << frame_.physical << " supported=" << support() << " phase=" << s.phase
                  << " left=" << s.left_ms << " count=" << s.count << " reward=" << life().reward_left_ms
                  << " verifies=" << verifies_ << '\n';
        for (std::size_t i = 0; i < sprite_.size(); ++i) sprite_[i] = chain_art::over(layer_[i], sprite_[i]);
        std::ofstream file(output_ / (name + ".bgra"), std::ios::binary);
        file.write(reinterpret_cast<const char*>(sprite_.data()), static_cast<std::streamsize>(sprite_.size() * 4));
        file.close();
        check(file.good(), "companion image output");
    }
};

inline void groundStreams(const Pack& star, const Pack& rain, const std::filesystem::path& folder,
                          const std::filesystem::path& art) {
    check(pv_companion_api_version() == 1, "companion API");
    for (const auto* pack : {&star, &rain}) {
        const std::string name = pack == &star ? "starmoon" : "qingya";
        const auto atlas = readAtlas(*pack, art / (name + ".bgra"));
        const auto file = [&](bool rhythm) { return folder / (name + (rhythm ? "-play-15.sqlite3" : "-play-4.sqlite3")); };
        for (unsigned dpi : {96u, 120u, 144u, 192u})
            check(companion_art::supported(atlas, pack->base, {dpi}), "unbacked pack at actual scale");
        for (bool rhythm : {false, true}) {
            GroundStream d(*pack, atlas, file(rhythm), {}, 96, 1000, 500, 96);
            reachOffer(d, rhythm, true);
            if (rhythm) {
                joinOffer(d, true, 0, 10, 500);
                beat(d, 240, 60);
            }
            d.down();
            d.restartWhileHeld();
        }
        std::cout << "PASS " << name << " PV18 reopen during HELD and LISTEN, stale tickets refused\n";
        for (bool point : {false, true}) {
            for (unsigned late : {0u, 150u, 151u}) {
                GroundStream d(*pack, atlas, file(false), {}, 104, 1000, 500, 96);
                lastSurvey(d, point, late, late == 0, late == 150, [] {});
            }
        }
        {
            GroundStream d(*pack, atlas, file(true), {}, 96, 1000, 500, 96);
            edgeBeats(d);
        }
        std::cout << "PASS " << name << " POINT and READY lost bank, 150/151, "
                     "beats 2999/179/180/1500 and reward 4999/5000\n";
        for (int size : {96, 104}) for (bool left : {false, true}) {
            {
                GroundStream d(*pack, atlas, file(false), art, size, 1000, 500, 96);
                automaticTrip(d, left);
            }
            for (bool rhythm : {false, true}) for (bool join : {false, true}) {
                GroundStream d(*pack, atlas, file(rhythm), art, size, left ? 1000 : 400, 500, 96);
                bodyShow(d, rhythm, left, join, 500, join);
            }
            for (bool rhythm : {false, true}) for (unsigned ms : {200u, 900u}) {
                // Run each interval at both scales. Only the 900 ms captures
                // correspond to the native scaled book of frames. A shorter
                // confirmation can legitimately show another pose.base cell.
                const auto captures = ms == 900 ? art : std::filesystem::path{};
                for (unsigned dpi : {120u, 144u}) {
                    GroundStream d(*pack, atlas, file(rhythm), captures, size, left ? 1000 : 400, ms, dpi);
                    bodyShow(d, rhythm, left, true, ms, false);
                }
            }
        }
    }
    std::cout << "PASS Companion, two directions, 96/104, double 200/500/900, DPI 96/120/144, debt 80, hold 600\n";
}
} // namespace pv::test
