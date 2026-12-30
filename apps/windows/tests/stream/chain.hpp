#pragma once
#include "ledge.hpp"
#include "../chain_cases.hpp"
#include "../play.hpp"
#include "../../src/chain_manifest.hpp"

namespace pv::test {

class ChainStream {
    const Pack& pack_;
    const Atlas* atlas_;
    std::filesystem::path output_;
    Scale scale_{};
    FixedProfile profile_;
    std::unique_ptr<void, decltype(&pv_close)> ctx_;
    Epoch epoch_;
    Awake now_ = 0xfffff100ULL, last_ = now_;
    std::int64_t wall_ = 1704099600000LL;
    Frame frame_;
    std::vector<Pixel> sprite_, layer_;
    ChainBridge bridge_;
    Gesture gesture_;

    Frame read(Time dt) const {
        PvFrameEx raw{};
        check(!pv_step_v2(ctx_.get(), dt, &raw) && Frame(raw).valid(pack_.info), "chain frame");
        return Frame(raw);
    }
    void sync(unsigned flags) {
        check(!pv_life_sync(ctx_.get(), wall_, 0, flags), "chain calendar");
    }
    Time messageTime() const { return static_cast<Time>(now_); }

public:
    unsigned stateReads = 0, presents = 0;
    bool rejectDrawing = false;
    ChainStream(const Pack& pack, int size, const std::filesystem::path& path,
                const Atlas* atlas, const std::filesystem::path& output, unsigned dpi, bool enable = true)
        : pack_(pack), atlas_(atlas), output_(output), scale_{dpi}, profile_(path, enable ? "chain" : "inert"),
          ctx_(openSession(profile_.path.string(), pack.handle.get(), PV_OPEN_SINGLE), pv_close),
          epoch_(epochOf(ctx_.get())) {
        sync(0);
        pv_bounds(ctx_.get(), 0, 0, 1000, 720);
        if (enable) bridge_.enable(*this, epoch_);
        command(size == 96 ? Command::Small : Command::Large);
        command(Command::Find);
        check(!stateReads && !presents, "idle chain polling");
    }
    int chain(Epoch binding, Ticket token, unsigned op, const PvFrameEx* f, PvChainState& out) {
        if (op == PV_CHAIN_STATE) ++stateReads;
        if (op == PV_CHAIN_PRESENT) ++presents;
        return pv_chain(ctx_.get(), binding, token, op, f, &out);
    }
    void command(Command c) {
        bridge_.reset(*this);
        check(!pv_command(ctx_.get(), epoch_, id(c)), "chain command");
        tick(0);
    }
    int side() const { return scale_.pixels(frame_.size); }
    const Frame& frame() const { return frame_; }
    Time delay() const { return earlier(frame_.next_ms, bridge_.delay(now_)); }
    PvChainState hint() { return bridge_.state(*this); }
    Ticket shown() const { return bridge_.visible(); }
    PvLifeSnapshot life() const { return snapshotOf(ctx_.get()); }
    void elapse(Time dt) { now_ += dt; wall_ += dt; }

    void tick(Time dt) {
        elapse(dt);
        frame_ = read(consumeAwake(last_, now_, true));
        const auto count = static_cast<std::size_t>(side() * side());
        if (atlas_) {
            sprite_.resize(count);
            rasterize(*atlas_, frame_.physical, sprite_.data(), side(), frame_.facing_left != 0, false);
        }
        const auto paint = [&](const PvChainState& s, bool fresh) {
            if (rejectDrawing || (atlas_ && !pack_.geometry.matches(frame_, s, *atlas_, sprite_.data(), side(), scale_)))
                return false;
            if (fresh) {
                layer_.resize(count);
                chain_art::paint(layer_.data(), side(), scale_, s);
            }
            return true;
        };
        if (bridge_.sync(*this, frame_, now_, true, paint, [&] { return now_; }, [&] { return messageTime(); }))
            frame_ = read(0);
    }
    void setup(bool flip, Command setting) {
        pv_drag(ctx_.get(), 420, 720 - frame_.size);
        pv_release_2d(ctx_.get(), flip ? -320 : 320, 0);
        tick(800);
        if (setting != Command::Normal) command(setting);
        check(frame_.facing_left == unsigned(flip) && frame_.event == PV_EVT_POSE_BASE &&
              life().quiet_left_ms && !stateReads && !presents, "chain orientation or hold");
    }
    void click(Point point) {
        check(!atlas_ || hasInk(sprite_.data(), side(), point.x, point.y), "transparent chain input");
        const auto before = frame_.displayed();
        bridge_.beforeProbe(*this, now_, messageTime());
        const auto ticket = pv_probe_touch_v2(ctx_.get(), &before, (point.x + .5) / side(), (point.y + .5) / side());
        check(ticket && !gesture_.down(point, messageTime(), {500,2,2,4,4}, ticket), "chain press");
        bridge_.clear();
        last_ = now_; // the native press freezes the displayed frame
        check(!hint().token && gesture_.up() == Release::Pending, "hint survived probe");
        tick(500);
        check(gesture_.delay(messageTime()) == 1 && !gesture_.flush(messageTime()), "early single click");
        tick(1);
        check(gesture_.flush(messageTime()) == ticket && pv_commit_touch(ctx_.get(), ticket) >= 0 &&
              pv_commit_touch(ctx_.get(), ticket) == PV_PACK_REJECTED, "chain commit or replay");
        bridge_.committed();
        tick(0);
    }
    void hoverAt(Point) {
        check(!pv_command(ctx_.get(), epoch_, id(Command::Hover)), "chain hover");
        tick(0);
    }
    void checkPixels(Point target) {
        if (atlas_) {
            check(hasInk(sprite_.data(), side(), target.x, target.y) && !hasInk(sprite_.data(), side(), 0, 0),
                  "chain target or transparent corner");
            checkMarker(sprite_.data(), layer_.data(), side(), scale_, hint());
        }
        check(presents == 1, "chain confirmation count");
    }
    void capture(const ChainCase& c, bool marker) {
        if (!atlas_) return;
        auto image = sprite_;
        if (marker) {
            check(shown() && hint().phase == PV_CHAIN_PHASE_SHOWN, "unconfirmed chain evidence");
            for (size_t i = 0; i < image.size(); ++i) image[i] = chain_art::over(layer_[i], image[i]);
        }
        const auto name = std::string(c.rain ? "qingya-" : "star-") + c.label() +
                          (marker ? "-hint" : "-end") + "-" + std::to_string(side()) +
                          (frame_.facing_left ? "-left.bgra" : "-right.bgra");
        std::ofstream out(output_ / name, std::ios::binary);
        out.write(reinterpret_cast<const char*>(image.data()), static_cast<std::streamsize>(image.size() * sizeof(Pixel)));
        out.close();
        check(out.good(), "chain offscreen write");
    }
    void away() {
        bridge_.reset(*this);
        sync(PV_HOST_ASLEEP);
        check(!read(0).next_ms && (life().flags & PV_LIFE_SILENT), "chain sleep timer");
        wall_ += 4 * 3600000;
        sync(0);
        tick(0);
    }
    void interrupt(const ChainCase& c, ChainChecks& result) {
        startChain(*this, c);
        const auto original = hint();
        PvChainState denied = original;
        check(chain(epoch_ + 1, original.token, PV_CHAIN_DISMISS, nullptr, denied) == PV_STALE_EPOCH &&
              !denied.token && hint().token == original.token, "old epoch cleared marker");
        bridge_.dismiss(*this, original.token + 1);
        check(shown() == original.token && hint().token == original.token && presents == 1,
              "old callback consumed replacement");
        away();
        check(!shown() && !hint().token, "sleep retained chain");
        result.interrupt = true;
    }
    bool privateSession() const {
        PvProactiveState state{};
        return !pv_proactive_state(ctx_.get(), &state) && !state.token && !state.options &&
               !state.saved_options && !state.next_ms;
    }
};

// Same fictional profile and same input sequence with the API disabled
// and enabled. Compare next_ms, flags, geometry and life byte for byte.
// input_stamp is unique per binding, compare its changes at each sample.
inline void untouchedTimelines(const Pack& pack, int size, const std::filesystem::path& fixture) {
    ChainStream old(pack, size, fixture, nullptr, {}, 96, false);
    ChainStream current(pack, size, fixture, nullptr, {}, 96);
    Ticket previousA = 0, previousB = 0;
    const auto compare = [&] {
        const auto a = old.frame().displayed(), b = current.frame().displayed();
        const auto x = old.life(), y = current.life();
        check(a.input_stamp && b.input_stamp && (a.input_stamp == previousA) == (b.input_stamp == previousB) &&
              !std::memcmp(&a, &b, offsetof(PvFrameEx, input_stamp)) && !std::memcmp(&x, &y, sizeof(x)) &&
              old.delay() == current.delay() && !current.stateReads && !current.presents,
              "chain altered untouched profile, schedule or input eligibility");
        previousA = a.input_stamp;
        previousB = b.input_stamp;
    };
    compare();
    for (unsigned i = 0; i < 9600; ++i) {
        old.tick(125);
        current.tick(125);
        compare();
    }
    for (auto command : {Command::Find, Command::Pause, Command::Reduce}) {
        old.command(command);
        current.command(command);
        compare();
    }
    check(!current.delay() && old.privateSession() && current.privateSession(), "idle chain or speech clock");
    std::cout << "PASS untouched ENABLE vs disabled, 9600 identical frame/life samples and zero chain reads or wakes\n";
}

inline std::bitset<actionCount> chainStreams(const Pack& star, const Pack& rain,
        const std::filesystem::path& root, const std::filesystem::path& artwork, std::bitset<4> answers) {
    ChainEvidence proof;
    proof.api = pv_chain_api_version();
    proof.answers = answers;
    check(proof.api == 1, "chain API version");
    unsigned index = 0;
    for (const auto* pack : {&star, &rain}) {
        const bool wet = pack == &rain;
        const auto name = std::string(wet ? "qingya" : "starmoon");
        proof.packs.push_back(name);
        proof.events = eventCount([&](unsigned code) {
            unsigned kind = 0;
            check(!pv_pack_capability(pack->handle.get(), code, &kind), "chain event lookup");
            return kind;
        });
        const auto fixture = root / (name + "-19.sqlite3");
        std::optional<Atlas> atlas;
        if (!artwork.empty()) {
            atlas.emplace(loadAtlas(*pack, artwork / (name + ".bgra")));
            pack->geometry.validate(*atlas);
            // Independent contact sheet of key poses. Timed verification of
            // the actions themselves uses chainReunions and answerStreams.
            struct Still { const char* tag; unsigned star, rain; };
            constexpr Still poses[]{{"calm",99,208}, {"play",138,209}, {"cozy",21,210},
                                    {"look",46,212}, {"tap",6,213}, {"stretch",162,53}};
            for (const auto& pose : poses) for (const int size : {96,104}) for (bool flip : {false,true}) {
                std::vector<Pixel> pixels(size * size);
                rasterize(*atlas, wet ? pose.rain : pose.star, pixels.data(), size, flip, false);
                const auto file = std::string(wet ? "qingya-" : "star-") + pose.tag + "-" +
                                  std::to_string(size) + (flip ? "-left.bgra" : "-right.bgra");
                std::ofstream out(artwork / file, std::ios::binary);
                out.write(reinterpret_cast<const char*>(pixels.data()),
                          static_cast<std::streamsize>(pixels.size() * sizeof(Pixel)));
                out.close();
                check(out.good(), "write pose sheet input");
            }
        }
        for (const int size : {96, 104}) {
            untouchedTimelines(*pack, size, fixture);
            auto& result = proof.checks.at(index++);
            const auto run = [&](auto scenario, unsigned dpi = 96) {
                ChainStream driver(*pack, size, fixture, atlas ? &*atlas : nullptr, artwork, dpi);
                check(driver.frame().size == size, "wrong portable chain size");
                proof.sizes.insert(size);
                scenario(driver);
                check(driver.privateSession(), "chain activated speech");
                result.privacy = true;
            };
            for (const auto& c : chainCases) if (c.rain == wet) {
                for (const auto dpi : {96u,120u,144u,192u}) for (const bool flip : {false,true}) {
                    for (const auto mode : {Command::Normal, Command::Reduce, Command::Pause}) {
                        run([&](auto& d) {
                            d.setup(flip, mode);
                            finishChain(d, c, result, dpi == 96 && mode == Command::Reduce);
                        }, dpi);
                    }
                }
                for (const Time ms : {4999u,5000u}) run([&](auto& d) { chainReward(d, c, result, ms); });
            }
            const auto& c = chainCases[wet ? 2 : 0];
            for (const Time ms : {6000u,6001u}) for (bool queued : {false,true})
                run([&](auto& d) { lateChain(d, c, result, ms, queued); });
            run([&](auto& d) { d.interrupt(c, result); });
            run([&](auto& d) {
                d.rejectDrawing = true;
                d.click(chainPoint(d.side(), d.frame().facing_left != 0, c.x, c.y));
                d.tick(c.duration);
                check(!d.shown() && !d.hint().token && !d.presents, "failed drawing confirmed");
            });
            run([&](auto& d) { chainReunions(d, result, wet); });
            check(result.complete(), "missing portable chain checks");
            proof.actions |= result.actions;
            std::cout << "PASS " << name << " " << size << "pt chain pair, repeat, both flips, "
                      << "96/120/144/192dpi, pause, reduced, held, hover, 4999/5000, 5999/6000/6001, "
                      << "stale, missed drawing, silent, both reunions" << (atlas ? ", real pixels" : "") << std::endl;
        }
    }
    if (!artwork.empty()) {
        std::ofstream out(artwork / "chain.json");
        proof.report(out, false);
        out.close();
        check(out.good(), "write portable chain report");
    }
    return proof.actions;
}

} // namespace pv::test
