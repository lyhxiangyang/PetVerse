// Standalone off-screen replay. PREVIEW + FIXTURE is the only path that
// can request precise geometry. Never load a real user profile or desktop.
#include "fixtures.hpp"
#include "desk_single.hpp"
#include "desk_automatic.hpp"
#ifndef _WIN32
#include "desk_lock.hpp"
#endif
#include "../../src/desktop_bridge.hpp"
#include <set>

namespace pv::test {
namespace {
struct DeskReplay {
    const Pack& pack;
    std::unique_ptr<void, decltype(&pv_close)> ctx{nullptr, pv_close};
    Epoch epoch{};
    Awake time{};
    Frame frame{};
    PvDesktopState state{};
    const PvWindow front{1, 200, 50, 950, 680};

    explicit DeskReplay(const Pack& model) : pack(model) {
        ctx.reset(openSession(":memory:", pack.handle.get(), PV_OPEN_PREVIEW));
        syncLife(ctx.get());
        pv_bounds(ctx.get(), 0, 0, 1200, 800);
        check(!pv_adopt(ctx.get(), ""), "desk adoption");
        epoch = epochOf(ctx.get());
        check(op(PV_DESK_ENABLE) == PV_PACK_REJECTED, "preview enabled live sampling");
        check(!op(PV_DESK_FIXTURE), "desk synthetic capability");
        check(state.options == PV_DESK_DEFAULT && !state.token, "desktop default consent");
        check(!pv_command(ctx.get(), epoch, PV_CMD_RECOVER), "fixture recovery");
        step(0);
    }
    int op(unsigned code, const PvDesktopInput* input = nullptr, const PvWindow* row = nullptr) {
        return pv_desktop(ctx.get(), epoch, code, input, row, row ? 1u : 0u, &state);
    }
    void step(Time elapsed) {
        time += elapsed;
        PvFrameEx visible{};
        check(!pv_step_v2(ctx.get(), elapsed, &visible), "desk tick");
        frame = Frame(visible);
        check(frame.valid(pack.info) && !op(PV_DESK_STATE), "desk output");
    }
    void observe(PvDesktopInput in, Time elapsed = 250, const PvWindow* row = nullptr) {
        step(elapsed);
        in.front = row ? row->id : 0;
        const auto result = op(PV_DESK_SAMPLE, &in, row);
        check(!result || result == PV_PACK_REJECTED || result == PV_PACK_INVALID_ARG, "desk sample");
        step(0);
    }
    static PvDesktopInput general() {
        PvDesktopInput in{};
        in.flags = PV_DESK_FRESH | PV_DESK_READY;
        in.gate = PV_PRO_UNAVAILABLE;
        return in;
    }
    static PvDesktopInput writing() {
        auto in = general();
        in.gate = PV_PRO_CLEAR;
        in.flags |= PV_DESK_PRECISE | PV_DESK_TYPING;
        in.editor = {250,100,900,660};
        in.caret = {810,635,812,655};
        return in;
    }
    void writingFor(int samples) {
        for (int i = 0; i < samples; ++i) observe(writing(), 250, &front);
    }
    void withdrawn() const {
        check(!state.token && !(state.flags & (PV_DESK_EXACT | PV_DESK_CHOICES | PV_DESK_CONTEXT)) &&
              state.phase != PV_DESK_WALK, "desk still approaching after interruption");
    }
};

void avoidance(const Pack& pack) {
    DeskReplay run(pack);
    run.writingFor(12);
    auto moved = DeskReplay::writing();
    moved.caret = {252,612,254,632};
    // K07. Moving a caret never authorizes entering a window.
    run.observe(moved, 0, &run.front);
    check(!run.state.token && (run.frame.y >= 680 || run.frame.x + run.frame.size <= 200 ||
          run.frame.x >= 950 || (run.state.flags & PV_DESK_HIDE)), "newline entered editing surface");
    // K08. Composition, other occlusion, password, failed gate and stale
    // capture arrive while prior samples are still in their lifetime.
    for (const unsigned flag : {PV_DESK_IME, PV_DESK_RISK, PV_DESK_SECURE}) {
        run.writingFor(12);
        auto unsafe = DeskReplay::writing();
        unsafe.flags |= flag;
        if (flag == PV_DESK_IME) unsafe.candidate = {620,650,1200,800};
        run.observe(unsafe, 10, &run.front);
        run.withdrawn();
    }
    for (unsigned gate : {PV_PRO_UNKNOWN, PV_PRO_BLOCKED}) {
        run.writingFor(12);
        auto blocked = DeskReplay::writing();
        blocked.gate = gate;
        run.observe(blocked, 10, &run.front);
        run.withdrawn();
    }
    auto delayed = DeskReplay::writing();
    delayed.age_ms = 101;
    run.observe(delayed, 250, &run.front);
    run.withdrawn();
    delayed.age_ms = 100;
    check(!pv_command(run.ctx.get(), run.epoch, PV_CMD_RECOVER), "age recovery");
    run.observe(delayed, 0, &run.front);
    run.step(399);
    check(run.state.flags & PV_DESK_EXACT, "valid sample expired at 499");
    run.step(1);
    run.withdrawn();
    run.writingFor(12);
    check(!run.op(PV_DESK_RESET), "desk boundary");
    syncLife(run.ctx.get(), PV_HOST_ASLEEP);
    syncLife(run.ctx.get(), PV_HOST_ASLEEP | PV_HOST_LOCKED);
    syncLife(run.ctx.get(), PV_HOST_LOCKED);
    syncLife(run.ctx.get());
    run.step(0);
    run.withdrawn();
    run.observe(DeskReplay::general(), 0);
    check(!(run.state.flags & PV_DESK_EXACT), "general recovery guessed caret");
    // K09. A manual move and the existing five-minute protection outlive
    // any observation, even if the old front becomes available again.
    pv_drag(run.ctx.get(), 52, 704);
    pv_release_2d(run.ctx.get(), 0, 0);
    run.step(0);
    check(!run.op(PV_DESK_RESET), "reset after release");
    run.writingFor(8);
    check(run.state.quiet_ms && !run.state.token && run.state.phase != PV_DESK_WALK,
          "desktop ignored manual placement");
    std::cout << "PASS K07/K08/K09 newline, synthetic IME, risk, secure, blocked, 100/101, 499/500, resume, drag\n";
}

void windowFixture(const Pack& pack) {
    DeskReplay run(pack);
    auto activity = DeskReplay::general();
    activity.gate = PV_PRO_CLEAR;
    for (unsigned flag : {PV_DESK_MINIMIZED, PV_DESK_CLOSED}) {
        for (int i = 0; i < 6; ++i) run.observe(activity, 200, &run.front);
        auto gone = activity;
        gone.flags |= flag;
        run.observe(gone, 200);
        check(!run.state.token && !(run.state.flags & PV_DESK_EXACT), "window state inferred typing");
        run.step(500);
        run.withdrawn();
    }
    std::cout << "PASS simulated PREVIEW minimize and close, no inferred typing\n";
}

void approach(const Pack& pack) {
    DeskReplay run(pack);
    auto in = DeskReplay::writing();
    // K01. A brief sample is never a jump.
    run.observe(in, 0, &run.front);
    check(run.state.phase != PV_DESK_WALK && !run.state.token, "approached short input");
    std::set<unsigned> phases;
    for (int i = 0; i < 480; ++i) {
        auto next = in;
        if (i % 12 == 5) next.flags |= PV_DESK_BEAT;
        run.observe(next, 250, &run.front);
        check(!run.state.token && !(run.state.flags & PV_DESK_CHOICES), "uninvited typing conversation");
        if (run.state.scene == PV_DESK_WRITING) phases.insert(run.state.phase);
    }
    check(phases.count(PV_DESK_LOOK) && phases.count(PV_DESK_WALK) && phases.count(PV_DESK_REST), "missing natural writing sequence");
    auto pause = in;
    pause.flags = (pause.flags & ~PV_DESK_TYPING) | PV_DESK_PAUSE;
    run.observe(pause, 250, &run.front);
    check(!run.state.token, "pause asked question");
    run.observe(in, 250, &run.front);
    check(!run.state.token, "resume left invitation");
    // Missing and stale versions of the same input sequence, including
    // changes of caret, IME and end boundaries, must never promote a sample.
    auto beat = in;
    beat.flags |= PV_DESK_BEAT;
    auto newline = in;
    newline.caret = {270,622,272,642};
    auto composition = newline;
    composition.flags |= PV_DESK_IME;
    composition.candidate = {250,642,700,730};
    for (const auto& sample : {in, in, beat, in, pause, in, newline, composition, DeskReplay::general()}) {
        auto missing = sample;
        missing.gate = PV_PRO_UNKNOWN;
        run.observe(missing, 250, &run.front);
        run.withdrawn();
        auto stale = sample;
        stale.age_ms = 101;
        run.observe(stale, 0, &run.front);
        run.withdrawn();
    }
    std::cout << "PASS K01..K06 synthetic writing, rhythm, pause, resume. Writing phases";
    for (const auto stage : phases) std::cout << ' ' << stage;
    std::cout << '\n';
}
}
} // namespace pv::test

int main(int argc, char** argv) {
    using namespace pv::test;
    try {
        check((argc == 2 || argc == 3) && pv_desktop_api_version() == PV_DESKTOP_API_VERSION, "desktop arguments or ABI");
        const Pack star("assets/starmoon/manifest.json");
        const Pack rain("assets/qingya/manifest.json");
        const unsigned stage = argc == 3 ? static_cast<unsigned>(std::stoul(argv[2])) : 6u;
        for (const auto* pack : {&star, &rain}) ordinaryDesk(*pack, argv[1], stage);
        if (stage >= 6) for (const auto* pack : {&star, &rain}) automaticDesk(*pack, argv[1]);
#ifndef _WIN32
        if (stage >= 6) for (const auto* pack : {&star, &rain}) deskLock(*pack, argv[1]);
#endif
        if (!stage) return 0; // safety-only against the early S1-guard ABI
        for (const auto* pack : {&star, &rain}) avoidance(*pack);
        for (const auto* pack : {&star, &rain}) approach(*pack);
        if (stage >= 3) for (const auto* pack : {&star, &rain}) windowFixture(*pack);
        std::cout << "PASS desktop host off-screen replay in " << argv[1] << '\n';
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAIL " << error.what() << '\n';
        return 1;
    }
}
