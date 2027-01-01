#pragma once
#include "fixtures.hpp"
#include "../desktop_cases.hpp"

namespace pv::test {

struct DeskSingle {
    const Pack& pack;
    std::unique_ptr<void, decltype(&pv_close)> session{nullptr, pv_close};
    void* ctx() const { return session.get(); }
    DeskSingle(const Pack& model, const std::filesystem::path& path) : pack(model) {
        session.reset(openSession(path.string(), pack.handle.get(), PV_OPEN_SINGLE));
        check(sync({1704099600000LL,0}, 0), "desk calendar");
        if (!identity().epoch) check(!pv_adopt(ctx(), ""), "new desk profile");
        pv_bounds(ctx(), 0, 0, 1200, 800);
    }
    bool sync(Calendar c, unsigned mask) {
        return !pv_life_sync(ctx(), c.unixMs, c.offsetMin, mask);
    }
    PvIdentity identity() const {
        PvIdentity who{};
        check(!pv_identity(ctx(), &who), "desk identity");
        return who;
    }
    bool supports(unsigned event) const { return pack.supports(event); }
    int desktop(Epoch binding, unsigned op, const PvDesktopInput* input,
                const WindowSnapshot* list, PvDesktopState& out) {
        return pv_desktop(ctx(), binding, op, input, list ? list->data() : nullptr,
                          list ? list->count() : 0, &out);
    }
    int event(Epoch epoch, Command choice) { return pv_command(ctx(), epoch, id(choice)); }
    Frame step(Time elapsed) {
        PvFrameEx raw{};
        check(!pv_step_v2(ctx(), elapsed, &raw) && Frame(raw).valid(pack.info), "SINGLE desktop frame");
        return Frame(raw);
    }
    Ticket probe(const Frame& f, Point p, int side) {
        const auto shown = f.displayed();
        return pv_probe_touch_v2(ctx(), &shown, (p.x + .5) / side, (p.y + .5) / side);
    }
    int commit(Ticket ticket) { return pv_commit_touch(ctx(), ticket); }
    void drag(double x, double y) { pv_drag(ctx(), x, y); }
    void release(Vector v) { pv_release_2d(ctx(), v.x, v.y); }
};

inline void ordinaryDesk(const Pack& pack, const std::filesystem::path& root, unsigned stage) {
    for (int size : {96,104}) {
        const auto path = root / "single-desk.sqlite3";
        check(!std::filesystem::exists(path), "stale desk fixture");
        DeskEvidence proof;
        {
            DeskSingle library(pack, path);
            DeskCase<DeskSingle> run(library, size, proof);
            run.safety();
            if (stage >= 3) run.environment();
            if (stage >= 2) run.daily();
            else run.protect();
        }
        check(std::filesystem::remove(path), "desk cleanup");
        std::cout << "PASS ENABLE " << pack.text(PV_TEXT_DISPLAY_NAME, 0) << ' ' << size
                  << " SAFE";
        for (const auto& s : proof.safety) std::cout << ' ' << s.age << '+' << s.elapsed << '=' << s.safe;
        std::cout << " exact=" << proof.exact << " protected=" << proof.protectedMove
                  << " daily=" << proof.daily << " touch=" << proof.touch << " drag=" << proof.drag << '\n';
    }
}

} // namespace pv::test
