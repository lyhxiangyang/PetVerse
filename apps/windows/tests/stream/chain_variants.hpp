#pragma once
#include "chain.hpp"

namespace pv::test {

// Authored facing is LEFT. Both inputs share the same physical first action,
// only tip emits sparks. The anchor is exactly on the closed right boundary
// of one tip. The opposite tip is a separate zone with the same part name.
inline void leftGrid(const Pack& pack, const Atlas& atlas, int side, bool flip,
                     bool repeat, bool hasRule, Command setting) {
    std::unique_ptr<void, decltype(&pv_close)> ctx(openSession(":memory:", pack.handle.get(), PV_OPEN_PREVIEW),
                                                 pv_close);
    syncLife(ctx.get());
    pv_bounds(ctx.get(), 0, 0, 1000, 720);
    check(!pv_adopt(ctx.get(), ""), "chain grid adoption");
    const auto epoch = epochOf(ctx.get());
    const auto op = [&](unsigned code, Ticket token = 0, const PvFrameEx* displayed = nullptr) {
        PvChainState state{};
        check(!pv_chain(ctx.get(), epoch, token, code, displayed, &state), "chain grid state");
        return state;
    };
    check(!op(PV_CHAIN_ENABLE).token && !pv_command(ctx.get(), epoch, id(Command::Find)) &&
          !pv_command(ctx.get(), epoch, id(side == 96 ? Command::Small : Command::Large)), "chain grid setup");
    std::vector<Pixel> body(side * side);
    const auto step = [&](Time ms) {
        PvFrameEx raw{};
        check(!pv_step_v2(ctx.get(), ms, &raw) && Frame(raw).valid(pack.info), "chain grid frame");
        rasterize(atlas, raw.physical, body.data(), side, raw.base.facing_left != 0, false);
        return Frame(raw);
    };
    pv_drag(ctx.get(), 420, 720 - side);
    pv_release_2d(ctx.get(), flip ? 320 : -320, 0);
    step(800);
    if (setting != Command::Normal) check(!pv_command(ctx.get(), epoch, id(setting)), "chain grid mode");
    const auto base = step(0);
    check(base.facing_left == unsigned(flip) && base.size == side && base.event == PV_EVT_POSE_BASE,
          "chain grid left-facing base");
    const auto orient = [&](double x) { return flip ? 1 - x : x; };
    const auto press = [&](const Frame& f, double u, double v, int expected) {
        const int x = static_cast<int>(u * side), y = static_cast<int>(v * side);
        check(hasInk(body.data(), side, x, y), "chain grid press missed ink");
        const auto displayed = f.displayed();
        const auto token = pv_probe_touch_v2(ctx.get(), &displayed, (x + .5) / side, (y + .5) / side);
        check(token && !op(PV_CHAIN_STATE).token, "chain grid ticket");
        step(501);
        check(pv_commit_touch(ctx.get(), token) == expected && pv_commit_touch(ctx.get(), token) == PV_PACK_REJECTED,
              "chain grid lost effect or replayed");
    };
    press(base, orient(repeat ? .30 : .43), repeat ? .72 : .42, repeat ? PV_EFFECT_SPARK : PV_EFFECT_NONE);
    check(step(399).event == PV_EVT_TOUCH_PART && !op(PV_CHAIN_STATE).token, "premature grid hint");
    const auto back = step(1);
    const auto hint = op(PV_CHAIN_STATE);
    check(back.event == PV_EVT_POSE_BASE && back.facing_left == unsigned(flip), "grid did not return");
    if (!hasRule) {
        check(!hint.token && (!back.paused || !back.next_ms), "non-source invented chain");
        return;
    }
    check(hint.phase == PV_CHAIN_PHASE_READY && hint.token && hint.left_ms == 250 &&
          hint.mark == (repeat ? PV_CHAIN_MARK_STAR : PV_CHAIN_MARK_RING) &&
          hint.u == orient(repeat ? .68 : 42.5 / 128) && hint.v == (repeat ? .7 : .72) &&
          pack.geometry.matches(back, hint, atlas, body.data(), side, {96}), "wrong left-facing grid anchor");
    std::vector<Pixel> layer(body.size());
    chain_art::paint(layer.data(), side, {96}, hint);
    checkMarker(body.data(), layer.data(), side, {96}, hint);
    if (!repeat) {
        unsigned clear = 0;
        for (int i = 0; i < side * side; ++i)
            if (layer[i].a && !body[i].a && !hasInk(body.data(), side, i % side, i / side)) ++clear;
        const auto at = static_cast<int>(side * hint.v) * side + static_cast<int>(side * hint.u);
        check(clear && body[at].a == 32, "ring slot or soft centre not tested");
    }
    const auto real = back.displayed();
    check(op(PV_CHAIN_PRESENT, hint.token, &real).left_ms == 6000, "chain grid not presented");
    const auto active = step(250);
    check(op(PV_CHAIN_STATE).left_ms == 5750, "chain grid early expiry");
    press(active, flip ? orient(repeat ? .3 : .68) : hint.u, hint.v, PV_EFFECT_SPARK);
    const auto end = step(0);
    check(end.event == (repeat ? PV_EVT_CHAIN_REPEAT : PV_EVT_CHAIN_PAIR) && !end.zoneSet &&
          step(599).event == end.event && step(1).event == PV_EVT_POSE_BASE && !op(PV_CHAIN_STATE).token,
          "chain grid wrong target or duration");
}

inline void chainVariants(const std::filesystem::path& folder) {
    const auto path = [&](const std::string& name) { return (folder / name / "manifest.json").string(); };
    for (const std::string name : {"wrong", "open", "occluded", "partial", "old", "fx-only"}) {
        std::ifstream file(path(name));
        const std::string bytes((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
        PvPack* value = nullptr;
        PvPackInfo info{};
        char error[PV_PACK_ERROR_CAPACITY]{};
        check(!bytes.empty() && pv_pack_create(reinterpret_cast<const uint8_t*>(bytes.data()),
              static_cast<unsigned>(bytes.size()), &value, &info, error, sizeof(error)) != PV_PACK_OK &&
              !value && *error, "invalid chain grid passed core");
        std::cout << "PASS manifest reject " << name << " " << error << '\n';
    }
    for (const std::string name : {"ordinary","reduced","thin","off","edge","duplicate","mirror",
                                    "left","repeat","none"}) {
        const Pack pack(path(name).c_str());
        const auto atlas = readAtlas(pack, folder / (name + ".bgra"));
        const bool valid = name == "left" || name == "repeat" || name == "none";
        if (!valid) {
            bool denied = false;
            try { pack.geometry.validate(atlas); }
            catch (const std::runtime_error& e) {
                denied = std::string(e.what()).find("chain") != std::string::npos;
                std::cout << "PASS raster reject " << name << " " << e.what() << '\n';
            }
            check(denied, "pixel-negative chain grid accepted");
            continue;
        }
        pack.geometry.validate(atlas);
        check(pack.geometry.enabled() == (name != "none"), "chain capability gate");
        for (const int side : {96,104}) for (bool flip : {false,true})
            for (const auto mode : {Command::Normal, Command::Pause, Command::Reduce}) {
                leftGrid(pack, atlas, side, flip, false, name == "left", mode);
                if (name != "none") leftGrid(pack, atlas, side, flip, true, true, mode);
            }
        std::cout << "PASS " << name << " grid, both sizes and directions, normal/paused/reduced\n";
    }
}

} // namespace pv::test
