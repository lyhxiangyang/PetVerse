#pragma once

#include "../motion.hpp"
#include "../../src/chain_manifest.hpp"
#include "../../src/menu_state.hpp"
#include <fstream>
#include <filesystem>
#include <iostream>
#include <memory>
#include <string>

namespace pv::test {

constexpr std::int64_t adoption = 1704067200000LL;

inline void syncLife(void* session, unsigned mask = 0, std::int64_t when = adoption) {
    check(pv_life_api_version() == PV_LIFE_API_VERSION && sizeof(PvLifeSnapshot) == 48 &&
          pv_life_sync(session, when, 480, mask) == PV_PACK_OK, "Life API");
}

inline PvLifeSnapshot snapshotOf(void* session) {
    PvLifeSnapshot life{};
    check(!pv_life_snapshot(session, &life) && life.days && life.play_habit + life.calm_habit <= 20 &&
          life.mood <= 100 && life.energy <= 100 && life.mind <= PV_MIND_RESTING, "life snapshot");
    return life;
}

inline void* openSession(const std::string& path, PvPack* pack, unsigned mode = PV_OPEN_LOCAL) {
    void* handle = nullptr;
    check(!pv_open_pack_ex(path.c_str(), pack, mode, &handle) && handle, "open v5 session");
    return handle;
}

inline Epoch epochOf(void* session) {
    PvIdentity identity{};
    check(!pv_identity(session, &identity) && identity.epoch, "active epoch");
    return identity.epoch;
}

// Every run starts from a new private copy. The input remains unchanged.
struct FixedProfile {
    std::filesystem::path path;
    explicit FixedProfile(const std::filesystem::path& input, const char* prefix) {
        path = input.parent_path() / (std::string(prefix) + "-stream.sqlite3");
        check(std::filesystem::copy_file(input, path), "fixed seed profile");
    }
    ~FixedProfile() {
        std::error_code ignored;
        std::filesystem::remove(path, ignored);
    }
};

struct Pack {
    std::unique_ptr<PvPack, decltype(&pv_pack_close)> handle{nullptr, pv_pack_close};
    PvPackInfo info{};
    ChainGeometry geometry;
    BlowGeometry blow;
    std::vector<unsigned> base;
    unsigned capability(unsigned event) const {
        unsigned kind = 0;
        check(pv_pack_capability(handle.get(), event, &kind) == PV_PACK_OK, "portable capability");
        return kind;
    }
    bool supports(unsigned event) const {
        const auto kind = capability(event);
        return kind == PV_CAP_DIRECT || kind == PV_CAP_DEFAULT;
    }
    explicit Pack(const char* path) {
        std::ifstream in(path, std::ios::binary);
        std::string bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        check(pv_pack_api_version() == PV_PACK_API_VERSION && !bytes.empty() &&
              bytes.size() <= PV_PACK_MAX_JSON, "pack manifest or API version");
        char error[PV_PACK_ERROR_CAPACITY]{};
        PvPack* pack = nullptr;
        check(!pv_pack_create(reinterpret_cast<const uint8_t*>(bytes.data()),
                              static_cast<uint32_t>(bytes.size()), &pack, &info, error, sizeof(error)), error);
        handle.reset(pack);
        base = chain_art::baseCells(bytes);
        unsigned cap = 0;
        check(!pv_pack_capability(pack, PV_EVT_BUBBLE_LIFT, &cap), "bubble capability");
        if (cap == PV_CAP_DIRECT) blow = chain_art::projectBubbles(bytes);
        for (unsigned event : {PV_EVT_CHAIN_PAIR, PV_EVT_CHAIN_REPEAT}) {
            check(!pv_pack_capability(pack, event, &cap), "chain capability");
            if (cap == PV_CAP_DIRECT) { geometry = chain_art::project(bytes); break; }
        }
    }
    std::string text(unsigned field, unsigned index) const {
        char buffer[PV_PACK_TEXT_CAPACITY]{};
        check(pv_pack_text(handle.get(), field, index, buffer, sizeof(buffer)) > 0, "pack text");
        return buffer;
    }
};

// The portable checks exercise the actual C++ gesture and Rust timing path.
// Only the Windows test constructs native menus and decodes the PNGs.
inline void fixture(const Pack& pack, bool expanded) {
    check(pack.text(PV_TEXT_ID, 0).size() == 36 && pack.info.schema == 6 &&
          pack.text(PV_TEXT_DEFAULT_NAME, 0) == "校验", "grid metadata");
    check(pack.info.menu_count == (expanded ? 2U : 1U) && pack.info.cell == 128 &&
          pack.info.baseline == 112 && pack.info.columns == 3 && pack.info.rows == (expanded ? 3U : 2U),
          "fixture dimensions");
    for (unsigned i = 0; i < pack.info.physical_count; ++i)
        check(pv_pack_uses_tile(pack.handle.get(), i) == 1, "missing fixture reference");
    check(!pv_pack_uses_tile(pack.handle.get(), pack.info.physical_count), "reference overrun");
    std::unique_ptr<void, decltype(&pv_close)> session{nullptr, pv_close};
    const auto step = [&](Time delta) {
        PvFrameEx raw{};
        check(!pv_step_v2(session.get(), delta, &raw), "fixture step");
        const Frame f(raw);
        check(f.valid(pack.info), "fixture frame bounds");
        return f;
    };
    const auto sit = [&] {
        if (session) syncLife(session.get(), PV_HOST_EXIT);
        session.reset(openSession(":memory:", pack.handle.get(), PV_OPEN_PREVIEW));
        syncLife(session.get());
        check(session && !step(0).adopted, "fixture pre-adoption");
        pv_bounds(session.get(), 0, 0, 1000, 720);
        check(!pv_adopt(session.get(), ""), "fixture adoption");
        PvEchoState absent{};
        check(!pv_echo(session.get(), epochOf(session.get()), 0, PV_ECHO_STATE, &absent) &&
              !(absent.flags & (PV_ECHO_CAN_OPEN | PV_ECHO_AVAILABLE)) &&
              pv_echo(session.get(), epochOf(session.get()), 0, PV_ECHO_OPEN, &absent) == PV_PACK_REJECTED &&
              !absent.token && !absent.flags, "grid gained echo from physical fallback");
        PvProactiveState quiet{};
        PvProactiveExample example{};
        check(!pv_proactive_state(session.get(), &quiet) && !(quiet.flags & PV_PRO_AVAILABLE) &&
              !quiet.options && !quiet.next_ms &&
              (quiet.flags & PV_PRO_HAS_EXAMPLES) &&
              !pv_proactive_preview(session.get(), PV_BUBBLE_NOTE, 0, &example) &&
              example.line_id == 24 && example.kind == PV_PRO_SAY &&
              pv_proactive_preview(session.get(), 0, 19, &example) == PV_PACK_REJECTED &&
              pv_proactive_set(session.get(), epochOf(session.get()), PV_PRO_ON) != PV_PACK_OK,
              "preview capability filter");
        pv_command(session.get(), epochOf(session.get()), id(Command::Find));
        const auto f = step(0);
        check(snapshotOf(session.get()).mood == f.mood, "grid status");
        check(f.physical == 0 && f.has(PV_FLAG_IDLE) && f.has(PV_FLAG_CAN_SIT) && !showSit(f) &&
              !f.has(PV_FLAG_CAN_WALK | PV_FLAG_CAN_RUN) &&
              f.has(PV_FLAG_TAPPABLE) && f.has(PV_FLAG_CAN_PERFORM), "idle fallback flags");
        return f;
    };
    constexpr Time ms[]{0, 59, 60, 69, 70, 179, 180, 199, 200, 289, 290, 319, 320, 399, 400};
    constexpr unsigned blink[]{4, 4, 1, 1, 1, 1, 5, 5, 5, 5, 5, 5, 0, 0, 0};
    constexpr unsigned flash[]{6, 6, 6, 6, 1, 1, 1, 1, 8, 8, 6, 6, 6, 6, 0};
    constexpr unsigned tap[]{3, 3, 3, 3, 3, 2, 2, 2, 2, 3, 3, 3, 3, 0, 0};
    const auto verify = [&](const std::string& name, const unsigned* tiles, unsigned reduced = 0) {
        for (unsigned i = 0; i < std::size(ms); ++i) {
            const auto f = step(i ? ms[i] - ms[i - 1] : 0);
            const bool done = ms[i] == 400 && name != "tap";
            check(pack.text(PV_TEXT_CLIP_ID, f.clip) == (done ? "sit" : name) &&
                  f.physical == (reduced && !done ? reduced : tiles[i]), "fixture replay boundary");
        }
    };
    for (unsigned i = 0; i < pack.info.menu_count; ++i) {
        check(pack.text(PV_TEXT_MENU_LABEL, i) == (i ? "变色" : "闪烁"), "fixture label");
        for (bool reduced : {false, true}) {
            const auto f = sit();
            if (reduced) pv_command(session.get(), epochOf(session.get()), id(Command::Reduce));
            check(!pv_perform(session.get(), epochOf(session.get()), i) && step(0).mood == f.mood &&
                  showSit(step(0)), "menu permission, sit or reward");
            verify(i ? "flash" : "blink", i ? flash : blink, reduced ? (i ? 8 : 5) : 0);
        }
    }
    for (bool left : {false, true}) {
        for (const auto u : {.43, .32, .68}) {
            sit();
            pv_drag(session.get(), left ? 904 : 0, 300);
            const auto held = step(0);
            check(held.has(PV_FLAG_HELD) && held.physical == (expanded ? 7U : 0U) &&
                  pv_perform(session.get(), epochOf(session.get()), 0) == PV_PACK_REJECTED, "fixture hold");
            // Neither grid grants edge.peek. Turn by throwing toward the centre.
            pv_release_2d(session.get(), left ? -400 : 400, 0);
            check(step(0).has(PV_FLAG_AIRBORNE), "grid edge acquired an unsupported skill");
            pv_drag(session.get(), 400, 624);
            pv_release_2d(session.get(), 0, 0);
            const auto shown = step(350).displayed();
            check(shown.base.facing_left == unsigned(left), "missing fixture mirror");
            const int x = static_cast<int>(u * 96);
            const Point local{left ? 95 - x : x, u == .43 ? 40 : 69};
            const auto probe = [&] {
                return pv_probe_touch_v2(session.get(), &shown, (local.x + .5) / 96, (local.y + .5) / 96);
            };
            const auto cancelled = probe();
            pv_cancel_touch(session.get(), cancelled);
            check(cancelled && pv_commit_touch(session.get(), cancelled) == PV_PACK_REJECTED,
                  "cancelled fixture touch");
            Gesture gesture;
            check(!gesture.down(local, 0, {500, 2, 2, 4, 4}, probe()) && gesture.ticket() &&
                  gesture.up() == Release::Pending && !gesture.flush(500), "fixture click scheduling");
            step(501);
            const auto ticket = gesture.flush(501);
            const bool pat = u == .68 || (!expanded && u == .32);
            check(pv_commit_touch(session.get(), ticket) == PV_EFFECT_NONE &&
                  pv_commit_touch(session.get(), ticket) == PV_PACK_REJECTED, "fixture one-shot touch");
            verify(pat ? "tap" : expanded ? "flash" : "blink", pat ? tap : expanded ? flash : blink);
        }
    }
    const auto mood = sit().mood;
    pv_command(session.get(), epochOf(session.get()), id(Command::Open));
    char reply[512]{};
    uint32_t theme = 0;
    check(pv_speech_text(session.get(), PV_SPEECH_WELCOME, 0, reply, sizeof(reply), &theme) &&
          theme == PV_BUBBLE_CLOUD, "grid welcome");
    const std::string welcome(reply);
    check(pv_reply_ex(session.get(), epochOf(session.get()), 0, reply, sizeof(reply), &theme) &&
          theme == PV_BUBBLE_CLOUD && step(0).mood == mood && welcome != reply,
          "grid greeting or reward");
    verify(expanded ? "flash" : "blink", expanded ? flash : blink);
    sit();
    const PvWindow fixtureLedge{7, 40, 360, 920, 600};
    pv_windows(session.get(), &fixtureLedge, 1);
    pv_drag(session.get(), 400, 180);
    pv_release_2d(session.get(), 0, 0);
    const auto perched = step(1500);
    check(perched.y == 276 && pv_support(session.get()) == 7, "fixture baseline");
    pv_command(session.get(), epochOf(session.get()), id(Command::Large));
    check(step(0).y == 269 && pv_support(session.get()) == 7, "fixture resize");
    const auto home = sit();
    std::set<unsigned> activities;
    for (unsigned age = 0; age < 60000; age += 100) {
        const auto f = step(100);
        check(f.x == home.x && f.y == home.y && f.next_ms && !f.has(PV_FLAG_INVITING),
              "fixture autonomous movement or timer");
        if (!f.has(PV_FLAG_IDLE)) activities.insert(f.clip);
    }
    check(activities.size() == (expanded ? 2U : 1U), "fixture autonomy");
    syncLife(session.get(), PV_HOST_EXIT);
    std::cout << "PASS grid " << pack.text(PV_TEXT_VERSION, 0)
              << " menus, touch mirrors, reduced motion, replies, support, autonomy and hold\n";
}

} // namespace pv::test
