#pragma once

#include "ledge.hpp"

namespace pv::test {

inline void checkBubbleVariant(const Pack& pack, bool present) {
    std::unique_ptr<void, decltype(&pv_close)> ctx(
        openSession(":memory:", pack.handle.get(), PV_OPEN_PREVIEW), pv_close);
    syncLife(ctx.get());
    pv_bounds(ctx.get(), 0, 0, 1000, 720);
    check(!pv_adopt(ctx.get(), ""), "bubble fixture adoption");
    const auto epoch = epochOf(ctx.get());
    check(!pv_command(ctx.get(), epoch, id(Command::Find)), "bubble fixture setup");
    for (const auto event : {PV_EVT_BUBBLE_LIFT, PV_EVT_BUBBLE_POP, PV_EVT_CROSS_POINT, PV_EVT_ECHO_FIRST}) {
        unsigned capability = 0;
        const bool expected = present && (event == PV_EVT_BUBBLE_LIFT || event == PV_EVT_BUBBLE_POP);
        check(!pv_pack_capability(pack.handle.get(), event, &capability) &&
              (capability == PV_CAP_DIRECT) == expected, "unrelated game capability");
    }
    PvBubbleState s{};
    const auto send = [&](unsigned op) {
        const auto token = op == PV_BUBBLE_OPEN || op == PV_BUBBLE_STATE ? 0 : s.token;
        const auto round = op == PV_BUBBLE_CLOSE ? 0 : s.round;
        return pv_bubble(ctx.get(), epoch, token, round, op, &s);
    };
    const auto step = [&](Time ms) {
        PvFrameEx raw{};
        check(!pv_step_v2(ctx.get(), ms, &raw) && Frame(raw).valid(pack.info), "bubble fixture frame");
        return Frame(raw);
    };
    step(0);
    check(!send(PV_BUBBLE_STATE) && !!(s.flags & PV_BUBBLE_AVAILABLE) == present &&
          !!(s.flags & PV_BUBBLE_CAN_OPEN) == present && !s.token, "no-group gating");
    if (!present) {
        check(send(PV_BUBBLE_OPEN) == PV_PACK_REJECTED && !s.token, "no-group panel opened");
        return;
    }
    check(!send(PV_BUBBLE_OPEN) && s.token && !send(PV_BUBBLE_FIXED) &&
          s.phase == PV_BUBBLE_WAIT_WIND && !send(PV_BUBBLE_WIND) &&
          step(0).event == PV_EVT_BUBBLE_LIFT, "bubble-only wind");
    step(300);
    check(!send(PV_BUBBLE_FIXED) && step(2400).event == PV_EVT_BUBBLE_POP &&
          !send(PV_BUBBLE_CLOSE) && !s.token, "bubble-only timeout");
}

inline void blowVariants(const std::filesystem::path& folder) {
    const auto path = [&](const std::string& name) { return (folder / name / "manifest.json").string(); };
    for (const std::string name : {"oldBubble","partialBubble","defaultBubble","sharedBubble",
            "loopBubble","fastBubble","aliasBubble","shortBubble","longBubble","menuBubble",
            "zoneBubble","reactBubble","poseBubble","eventBubble"}) {
        std::ifstream file(path(name), std::ios::binary);
        const std::string bytes((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
        PvPack* result = nullptr;
        PvPackInfo info{};
        char error[PV_PACK_ERROR_CAPACITY]{};
        check(!bytes.empty() && pv_pack_create(reinterpret_cast<const uint8_t*>(bytes.data()),
              static_cast<unsigned>(bytes.size()), &result, &info, error, sizeof(error)) != PV_PACK_OK &&
              !result && *error, "invalid bubble manifest accepted");
        std::cout << "PASS manifest reject " << name << ' ' << error << '\n';
    }
    for (const std::string name : {"sameBubble","mirrorBubble","nearBubble","emptyBubble","stillBubble",
            "sameOutcome","sameStill","bubbleOnly","noBubble","lateSplit"}) {
        const Pack pack(path(name).c_str());
        const bool valid = name == "bubbleOnly" || name == "noBubble" || name == "lateSplit";
        check(pack.blow.available == (name != "noBubble"), "bubble geometry gate");
        try {
            const auto atlas = readAtlas(pack, folder / (name + ".bgra"));
            pack.blow.validate(atlas);
        } catch (const std::runtime_error& e) {
            const std::string reason(e.what());
            check(!valid && (reason.find("bubble") != std::string::npos ||
                  reason.find("invisible referenced atlas tile") != std::string::npos),
                  "unexpected bubble rejection");
            std::cout << "PASS raster reject " << name << ' ' << reason << '\n';
            continue;
        }
        check(valid, "pixel-negative bubble grid accepted");
        checkBubbleVariant(pack, name != "noBubble");
        std::cout << "PASS isolated capability and gameplay " << name << '\n';
    }
}

} // namespace pv::test
