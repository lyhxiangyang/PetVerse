#pragma once
#include "fixtures.hpp"
#include "../ledge_failures.hpp"
#include <chrono>

namespace pv::test {

class LedgeStream {
    const Pack& pack_;
    FixedProfile profile_;
    std::unique_ptr<void, decltype(&pv_close)> ctx_;
    Epoch epoch_;
    Awake now_ = 1000;
    WindowWatch watch_;
    LedgeBridge bridge_;
    Frame frame_;
    unsigned reads_ = 0, corners_ = 0, verifies_ = 0;
    const Atlas* atlas_;
    std::filesystem::path output_;

    void ready(bool value) {
        check(!pv_roam_scene(ctx_.get(), epoch_, value ? PV_ROAM_READY : PV_ROAM_BUSY, nullptr, 0),
              "ledge availability");
    }
    Time clock() const { return static_cast<Time>(now_); }
    void refresh(Sample type, Awake deadline) {
        const auto s = status();
        if (type == Sample::Verify) {
            if (s.phase == PV_LEDGE_PHASE_CORNER) ++corners_;
            else { ++reads_; ++verifies_; watch_.sampled(clock()); }
            bridge_.verify(*this, s, list, now_, deadline);
            return;
        }
        if (type != Sample::CrossLate) ++reads_;
        if (type == Sample::Passive) {
            if (support() && list.reliable()) {
                check(bridge_.send(*this, PV_LEDGE_SAMPLE, 0, &list), "ledge sample");
            } else {
                if (!list.reliable()) bridge_.send(*this, PV_LEDGE_MISS, s.token);
                if (!support()) pv_windows(ctx_.get(), list.reliable() ? list.data() : nullptr,
                                           list.reliable() ? list.count() : 0);
            }
            return;
        }
        check(type == Sample::Cross || type == Sample::CrossLate, "unexpected survey during placement");
        if (type == Sample::CrossLate || !list.reliable()) bridge_.send(*this, PV_LEDGE_MISS, s.token);
        else check(bridge_.send(*this, PV_LEDGE_AIR, s.token, &list), "pre-step cross sample");
    }

public:
    WindowSnapshot list;
    bool rain;
    LedgeStream(const Pack& pack, int size, const std::filesystem::path& path, const Atlas* atlas,
                const std::filesystem::path& output)
        : pack_(pack), profile_(path, "ledge"),
          ctx_(openSession(profile_.path.string(), pack.handle.get(), PV_OPEN_SINGLE), pv_close),
          epoch_(epochOf(ctx_.get())), atlas_(atlas), output_(output), rain(pack.info.clip_count == 95) {
        check(!pv_life_sync(ctx_.get(), 1704099600000LL, 0, 0), "ledge clock");
        check(!pv_command(ctx_.get(), epoch_, id(size == 96 ? Command::Small : Command::Large)), "ledge size");
        pv_bounds(ctx_.get(), 0, 0, 1000, 720);
        bridge_.enable(*this, epoch_);
        ready(true);
        frame_ = step(0);
    }
    int ledge(Epoch binding, Ticket token, unsigned op, const WindowSnapshot* rows, PvLedgeState& out) {
        return pv_ledge(ctx_.get(), binding, token, op, rows ? rows->data() : nullptr, rows ? rows->count() : 0, &out);
    }
    PvLedgeState status() { return bridge_.state(*this); }
    std::array<unsigned, 2> pair(unsigned code) const {
        std::array<unsigned, 2> pairCells{};
        check(!pv_ledge_pair(pack_.handle.get(), code, pairCells.data()), "ledge pair API");
        return pairCells;
    }
    const Frame& frame() const { return frame_; }
    unsigned reads() const { return reads_; }
    unsigned corners() const { return corners_; }
    unsigned verifies() const { return verifies_; }
    std::uint64_t support() const { return pv_support(ctx_.get()); }
    PvLifeSnapshot life() const { return snapshotOf(ctx_.get()); }
    Time delay() const {
        return watch_.delay(clock(), frame_.next_ms, support() != 0, frame_.has(PV_FLAG_AIRBORNE));
    }
    Frame step(Time dt) {
        PvFrameEx raw{};
        check(!pv_step_v2(ctx_.get(), dt, &raw) && Frame(raw).valid(pack_.info), "ledge stream frame");
        return Frame(raw);
    }
    void tick(Time dt) {
        const auto deadline = now_ + frame_.next_ms;
        now_ += dt;
        frame_ = watch_.advance(*this, frame_, clock(), dt,
            [&](Sample type) { refresh(type, deadline); }, status().contact_ms);
    }
    void begin(int x, int y) {
        ready(false);
        check(!pv_play_reset(ctx_.get(), epoch_), "placement reset");
        pv_drag(ctx_.get(), x, y);
        frame_ = step(0);
    }
    void move(int x, int y, Time dt, bool up) {
        check(up, "expected release");
        now_ += dt;
        step(dt);
        pv_drag(ctx_.get(), x, y);
        ++reads_;
        pv_windows(ctx_.get(), list.data(), list.count());
        watch_.sampled(clock());
        pv_release_2d(ctx_.get(), 0, 0);
        ready(true);
        frame_ = step(0);
    }
    JumpOffer offer() {
        ready(false);
        bridge_.cancel(*this);
        check(!pv_play_reset(ctx_.get(), epoch_), "menu reset");
        ++reads_;
        const auto offer = bridge_.open(*this, list, now_);
        frame_ = step(0);
        return offer;
    }
    bool pick(JumpOffer offer, bool left, Time delayMs) {
        now_ += delayMs;
        ++reads_;
        const bool picked = bridge_.pick(*this, offer, id(left ? Command::JumpLeft : Command::JumpRight),
                                         list, now_);
        watch_.sampled(clock());
        ready(true);
        frame_ = step(0);
        return picked;
    }
    std::vector<Pixel> pixels() const {
        if (!atlas_) return {};
        const int size = static_cast<int>(frame_.size);
        std::vector<Pixel> bitmap(size * size);
        rasterize(*atlas_, frame_.physical, bitmap.data(), size, frame_.facing_left != 0, false);
        check(!hasInk(bitmap.data(), size, 0, 0) &&
              std::count_if(bitmap.begin(), bitmap.end(), [](Pixel p) { return p.a >= 220; }) > size * size / 12,
              "opaque corner or blank ledge image");
        return bitmap;
    }
    void feature(const char* name, bool left) const {
        if (!atlas_ || left || frame_.size != 96) return;
        const auto image = pixels();
        const auto path = output_ / (std::string(rain ? "qingya-" : "star-") + name + ".bgra");
        std::ofstream file(path, std::ios::binary);
        file.write(reinterpret_cast<const char*>(image.data()), static_cast<std::streamsize>(image.size() * sizeof(Pixel)));
        file.close();
        check(file.good(), "save ledge raster");
    }
};

inline Atlas readAtlas(const Pack& pack, const std::filesystem::path& file) {
    const auto& info = pack.info;
    const auto stride = info.cell * info.columns;
    std::vector<Pixel> data(static_cast<std::size_t>(stride) * info.cell * info.rows);
    std::ifstream in(file, std::ios::binary);
    in.read(reinterpret_cast<char*>(data.data()), static_cast<std::streamsize>(data.size() * sizeof(Pixel)));
    check(in.good() && in.peek() == EOF, "portable atlas byte count");
    Atlas atlas;
    atlas.decode(data.data(), stride, info, [&](unsigned i) { return pv_pack_uses_tile(pack.handle.get(), i) == 1; });
    return atlas;
}

inline Atlas loadAtlas(const Pack& pack, const std::filesystem::path& file) {
    auto atlas = readAtlas(pack, file);
    for (const auto event : ledgeEvents) {
        unsigned pair[2]{};
        check(!pv_ledge_pair(pack.handle.get(), event, pair), "portable ledge pair");
        checkLedgePair(atlas, pair[0], pair[1]);
    }
    return atlas;
}

inline void fullWindowTable(LedgeStream& d) {
    atBank(d, false);
    const auto before = d.reads();
    constexpr unsigned rounds = 500;
    const auto start = std::chrono::steady_clock::now();
    for (unsigned n = 0; n < rounds; ++n) {
        d.list = banks(false);
        for (unsigned i = 0; i < 253; ++i) {
            const int x = 710 + static_cast<int>(i);
            d.list.add(1000 + i, {x,480,x + 12,620}, room, {96});
        }
        check(d.list.reliable() && d.list.count() == 255, "full window table");
        d.tick(200);
        check(d.support() == ledgeId, "255 windows lost support");
    }
    const auto duration = std::chrono::steady_clock::now() - start;
    check(d.reads() == before + rounds, "255 windows changed support sampling rate");
    std::cout << "PASS 255 synthetic windows x " << rounds << ", "
              << std::chrono::duration_cast<std::chrono::microseconds>(duration).count()
              << " us total (assemble + step, no OS capture)" << std::endl;
}

inline std::bitset<actionCount> ledgeStreams(const Pack& star, const Pack& rain,
        const std::filesystem::path& root, const std::filesystem::path& artwork) {
    check(pv_ledge_api_version() == 1, "ledge API version");
    std::bitset<actionCount> seen;
    for (const auto* pack : {&star, &rain}) {
        const auto name = pack == &star ? "starmoon" : "qingya";
        std::optional<Atlas> atlas;
        if (!artwork.empty()) atlas.emplace(loadAtlas(*pack, artwork / (std::string(name) + ".bgra")));
        for (const int size : {96, 104}) {
            LedgeChecks result;
            const auto run = [&](auto scenario, bool tiredPet = false) {
                const auto fixture = root / (std::string(name) + (tiredPet ? "-tired.sqlite3" : "-19.sqlite3"));
                LedgeStream d(*pack, size, fixture, atlas ? &*atlas : nullptr, artwork);
                scenario(d);
            };
            for (const bool left : {false, true}) {
                for (const auto slot : {3u,4u,5u})
                    run([&](auto& d) { visit(d, result, left, slot); }, slot == 4);
                for (const bool both : {false,true})
                    run([&](auto& d) { shelter(d, result, left, both); });
                run([&](auto& d) { jump(d, result, left); });
            }
            for (const bool late : {false,true}) run([&](auto& d) { missedBank(d, result, late); });
            for (const auto scenario : denials) run([&](auto& d) { denial(d, scenario); });
            for (const auto gap : {299u,300u,400u,401u})
                run([gap](auto& d) { bankAge(d, gap); });
            run(fullWindowTable);
            check(result.poses[0].all() && result.poses[1].all() && result.jump && result.menu &&
                  result.protectedVisit && result.caught, "incomplete portable ledge coverage");
            seen |= result.actions;
            std::cout << "PASS " << name << " " << size << "pt ledge, 10 events both ways, menu, 420/490/350, "
                      << "miss to 1117, no corner scans, 300000 ms protection, 14 rejection/lease cases, "
                      << "299/300/400/401 ms banks"
                      << (atlas ? ", real raster pairs" : "") << std::endl;
        }
    }
    return seen;
}
} // namespace pv::test
