#pragma once
#include "../blow_cases.hpp"
#include "ledge.hpp"

namespace pv::test {

class BlowStream {
    const Pack& pack_;
    const Atlas* atlas_;
    std::filesystem::path output_;
    FixedProfile profile_;
    std::unique_ptr<void, decltype(&pv_close)> ctx_;
    Epoch epoch_;
    Frame frame_;
    std::vector<Pixel> image_;

    void send(unsigned op) {
        const auto s = bubbleState();
        PvBubbleState result{};
        check(!pv_bubble(ctx_.get(), epoch_, op == PV_BUBBLE_OPEN ? 0 : s.token,
              op == PV_BUBBLE_CLOSE || op == PV_BUBBLE_OPEN ? 0 : s.round, op, &result), "bubble input");
        tick(0);
        const auto live = bubbleState();
        check(!std::memcmp(&live, &result, sizeof(live)), "bubble command result diverged from STATE");
    }
    void reject(PvBubbleState source, unsigned op, int expected = PV_PACK_REJECTED, bool stale = false) {
        PvBubbleState out{1,2,3,4,5}, empty{};
        const auto before = bubbleState();
        check(pv_bubble(ctx_.get(), epoch_ + static_cast<unsigned>(stale), source.token, source.round, op, &out)
              == expected && !std::memcmp(&out, &empty, sizeof(out)), "bubble rejection or output");
        const auto after = bubbleState();
        check(!std::memcmp(&after, &before, sizeof(before)), "bubble rejection changed state");
    }
public:
    BlowStream(const Pack& pack, const std::filesystem::path& file, const Atlas* atlas,
               const std::filesystem::path& output, int size, bool flip, bool reduced)
        : pack_(pack), atlas_(atlas), output_(output), profile_(file, "bubble"),
          ctx_(openSession(profile_.path.string(), pack.handle.get(), PV_OPEN_SINGLE), pv_close),
          epoch_(epochOf(ctx_.get())) {
        check(!pv_life_sync(ctx_.get(), 1704099600000LL, 0, 0), "bubble clock");
        pv_bounds(ctx_.get(), 0, 0, 1000, 720);
        PvChainState hint{};
        check(!pv_chain(ctx_.get(), epoch_, 0, PV_CHAIN_ENABLE, nullptr, &hint), "enable chain");
        check(!pv_command(ctx_.get(), epoch_, id(size == 96 ? Command::Small : Command::Large)) &&
              !pv_command(ctx_.get(), epoch_, id(Command::Find)), "bubble size");
        pv_drag(ctx_.get(), 420, 720 - size);
        pv_release_2d(ctx_.get(), flip ? -320 : 320, 0);
        tick(800);
        if (reduced) check(!pv_command(ctx_.get(), epoch_, id(Command::Reduce)), "reduce bubble");
        tick(0);
        check(frame_.facing_left == unsigned(flip) && frame_.size == size &&
              frame_.event == PV_EVT_POSE_BASE && life().quiet_left_ms, "bubble setup");
    }
    const Frame& frame() const { return frame_; }
    Time delay() const { return frame_.next_ms; }
    PvLifeSnapshot life() const { return snapshotOf(ctx_.get()); }
    void tick(Time dt) {
        PvFrameEx raw{};
        check(!pv_step_v2(ctx_.get(), dt, &raw) && Frame(raw).valid(pack_.info), "bubble step");
        frame_ = Frame(raw);
    }
    PvBubbleState bubbleState() const {
        PvBubbleState s{};
        check(!pv_bubble(ctx_.get(), epoch_, 0, 0, PV_BUBBLE_STATE, &s), "bubble state");
        return s;
    }
    void openPanel() { send(PV_BUBBLE_OPEN); }
    void dismissPanel() { send(PV_BUBBLE_CLOSE); }
    void fixed() { send(PV_BUBBLE_FIXED); }
    void wind() { send(PV_BUBBLE_WIND); }
    void beginBlow() { send(PV_BUBBLE_BEGIN); }
    void releaseBlow() { send(PV_BUBBLE_RELEASE); }
    void lostUp() { reject(bubbleState(), PV_BUBBLE_RELEASE); }

    void verifyPixels() {
        if (!atlas_) return;
        const auto side = static_cast<int>(frame_.size);
        image_.resize(side * side);
        rasterize(*atlas_, frame_.physical, image_.data(), side, frame_.facing_left != 0, false);
        std::vector<Pixel> opposite(image_.size());
        rasterize(*atlas_, frame_.physical, opposite.data(), side, !frame_.facing_left, false);
        int ink = 0, clear = 0;
        for (int y = 0; y < side; ++y) for (int x = 0; x < side; ++x) {
            const auto p = image_[y * side + x];
            check(!std::memcmp(&p, &opposite[y * side + side - x - 1], sizeof(p)), "bubble mirror");
            if (!p.a) ++clear;
            else if (p.a >= 160) ++ink;
        }
        check(clear > 800 && ink > 800, "missing bubble artwork");
    }
    void record(const EndingCase& e, unsigned beat) {
        if (!atlas_) return;
        const std::string prefix = pack_.info.clip_count == actionCount ? "star-" : "qingya-";
        const auto file = prefix + e.label + "-" + std::to_string(beat) + "-" +
                          std::to_string(static_cast<int>(frame_.size)) + (frame_.facing_left ? "-left" : "-right");
        std::ofstream out(output_ / (file + ".bgra"), std::ios::binary);
        out.write(reinterpret_cast<const char*>(image_.data()), static_cast<std::streamsize>(image_.size() * sizeof(Pixel)));
        out.close();
        check(out.good(), "write bubble art");
    }
    void staleAndInterrupted() {
        openPanel();
        const auto first = bubbleState();
        PvEchoState drum{};
        check(pv_echo(ctx_.get(), epoch_, 0, PV_ECHO_OPEN, &drum) == PV_PACK_REJECTED && !drum.token,
              "opened echo over bubble");
        beginBlow();
        const auto prior = bubbleState();
        reject(prior, PV_BUBBLE_CLOSE, PV_PACK_INVALID_ARG);
        reject(prior, PV_BUBBLE_RELEASE, PV_STALE_EPOCH, true);
        send(PV_BUBBLE_RESET);
        beginBlow();
        reject(prior, PV_BUBBLE_RELEASE);
        reject(prior, PV_BUBBLE_RESET);
        releaseBlow();
        reject(prior, PV_BUBBLE_WIND);
        reject(bubbleState(), PV_BUBBLE_RELEASE);
        send(PV_BUBBLE_RESET);
        fixed();
        const auto wait = bubbleState();
        tick(2400);
        reject(wait, PV_BUBBLE_WIND);
        reject(wait, PV_BUBBLE_BEGIN);
        check(frame_.event == PV_EVT_BUBBLE_POP, "late wind replaced pop");
        dismissPanel();
        openPanel();
        check(first.token != bubbleState().token, "bubble token reuse");
        reject(first, PV_BUBBLE_CLOSE);
        reject(wait, PV_BUBBLE_WIND);
        check(!pv_play_reset(ctx_.get(), epoch_) && !bubbleState().token, "reset left a bubble");
        check(!pv_echo(ctx_.get(), epoch_, 0, PV_ECHO_OPEN, &drum), "open drum after bubble");
        reject({}, PV_BUBBLE_OPEN);
        check(!pv_echo(ctx_.get(), epoch_, drum.token, PV_ECHO_CLOSE, &drum), "close drum");
        for (const bool lost : {false, true}) {
            openPanel();
            fixed();
            wind();
            const auto shown = frame_.displayed();
            if (lost) dismissPanel();
            const auto ticket = pv_probe_touch_v2(ctx_.get(), &shown, .5, .6);
            check(ticket != 0, "lost closing frame probe");
            if (!lost) dismissPanel();
            check(!pv_play_reset(ctx_.get(), epoch_), "press reset");
            tick(501);
            check(pv_commit_touch(ctx_.get(), ticket) >= PV_PACK_OK &&
                  pv_commit_touch(ctx_.get(), ticket) == PV_PACK_REJECTED, "lost or duplicated press");
            check(!pv_command(ctx_.get(), epoch_, id(Command::Find)), "reset pet");
            tick(0);
        }
        openPanel();
        beginBlow();
        tick(17000);
        check(!bubbleState().token, "hold and idle deadlines renewed by late step");
    }
};

inline std::bitset<actionCount> blowStreams(const Pack& star, const Pack& rain,
        const std::filesystem::path& root, const std::filesystem::path& artwork) {
    check(pv_bubble_api_version() == 1, "bubble API version");
    std::bitset<actionCount> seen;
    for (const auto* pack : {&star, &rain}) {
        const bool wet = pack == &rain;
        const auto name = std::string(wet ? "qingya" : "starmoon");
        std::optional<Atlas> atlas;
        if (!artwork.empty()) {
            atlas.emplace(readAtlas(*pack, artwork / (name + ".bgra")));
            check(pack->blow.available, "missing bubble geometry");
            pack->blow.validate(*atlas);
        }
        for (int size : {96,104}) for (bool flip : {false,true}) {
            for (bool reduced : {false,true}) {
                BlowStream d(*pack, root / (name + "-19.sqlite3"), atlas ? &*atlas : nullptr,
                             artwork, size, flip, reduced);
                blowEndings(d, wet, flip, reduced, seen);
                holdBoundaries(d, reduced);
                d.staleAndInterrupted();
                std::cout << "PASS bubble " << name << ' ' << size << (flip ? " left " : " right ")
                          << (reduced ? "reduced" : "normal")
                          << " 1901/1902, hold, expiry, deadlines, both press orders, stale, exclusive"
                          << (atlas ? ", actual raster" : "") << std::endl;
            }
        }
    }
    return seen;
}
} // namespace pv::test
