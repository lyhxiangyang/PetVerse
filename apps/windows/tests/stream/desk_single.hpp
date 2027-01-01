#pragma once
#include "fixtures.hpp"
#include "../desktop_cases.hpp"

namespace pv::test {

struct DeskSingle {
    const Pack& pack;
    std::unique_ptr<void, decltype(&pv_close)> session{nullptr, pv_close};
    void* ctx() const { return session.get(); }
    DeskSingle(const Pack& model, const std::filesystem::path& path, Time elapsed = 0) : pack(model) {
        session.reset(openSession(path.string(), pack.handle.get(), PV_OPEN_SINGLE));
        check(sync({1704099600000LL + elapsed,0}, 0), "desk calendar");
        if (!identity().epoch) check(!pv_adopt(ctx(), ""), "new desk profile");
        pv_bounds(ctx(), 0, 0, 1200, 800);
    }
    int lastSync = PV_PACK_OK;
    bool sync(Calendar c, unsigned mask) {
        lastSync = pv_life_sync(ctx(), c.unixMs, c.offsetMin, mask);
        return lastSync == PV_PACK_OK;
    }
    PvIdentity identity() const {
        PvIdentity who{};
        check(!pv_identity(ctx(), &who), "desk identity");
        return who;
    }
    struct Display { void* id; Area work; Scale scale; Area bounds; };
    void bounds(const Display& m) {
        const auto a = m.work;
        pv_bounds(ctx(), m.scale.points(a.left), m.scale.points(a.top), m.scale.points(a.right), m.scale.points(a.bottom));
    }
    bool supports(unsigned event) const { return pack.supports(event); }
    int desktop(Epoch binding, unsigned op, const PvDesktopInput* input,
                const WindowSnapshot* list, PvDesktopState& out) {
        return pv_desktop(ctx(), binding, op, input, list ? list->data() : nullptr,
                          list ? list->count() : 0, &out);
    }
    std::string deskText(Epoch epoch, Ticket ticket, unsigned field, unsigned index = 0) {
        char text[PV_DESK_TEXT_CAPACITY]{};
        const auto n = pv_desktop_text(ctx(), epoch, ticket, field, index, text, sizeof(text));
        check(n < sizeof(text) && !text[n], "desktop text capacity");
        return {text, n};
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
    void cancel(Ticket ticket) { pv_cancel_touch(ctx(), ticket); }
    int commit(Ticket ticket) { return pv_commit_touch(ctx(), ticket); }
    void drag(double x, double y) { pv_drag(ctx(), x, y); }
    void release(Vector v) { pv_release_2d(ctx(), v.x, v.y); }
};

inline void ordinaryDesk(const Pack& pack, const std::filesystem::path& root, unsigned stage) {
    for (int size : {96,104}) {
        const auto path = root / "single-desk.sqlite3";
        check(!std::filesystem::exists(path), "stale desk fixture");
        DeskEvidence proof;
        for (auto part : {DeskPart::Safety, DeskPart::Daily, DeskPart::Move, DeskPart::Gone, DeskPart::Shrink,
                          DeskPart::Switch, DeskPart::Stroke, DeskPart::Repeat, DeskPart::Dialogue, DeskPart::Space}) {
            if ((part == DeskPart::Daily && stage < 2) || (part >= DeskPart::Move && stage < 3) ||
                (part >= DeskPart::Dialogue && stage < 4)) continue;
            {
                DeskSingle library(pack, path);
                DeskCase<DeskSingle> run(library, size, proof);
                run.part(part);
                if (stage < 2) run.protect();
            }
            check(std::filesystem::remove(path), "desk cleanup");
        }
        const auto run = [&](const char* key, Time elapsed, auto body) {
            const auto file = root / (std::string(key) + ".sqlite3");
            check(std::filesystem::exists(file) == (elapsed != 0), "stale or missing fictional profile");
            DeskSingle library(pack, file, elapsed);
            DeskCase<DeskSingle> trial(library, size, proof);
            body(trial);
        };
        if (stage >= 5) {
            journeys(run, proof);
            if (stage >= 6) {
                memories(run, proof);
                check(std::filesystem::remove(root / "other.sqlite3"), "other cleanup");
                std::cout << "PASS memory options,calm,play,correction";
                for (const auto& row : proof.memory)
                    std::cout << " [" << row[0] << ',' << row[1] << ',' << row[2] << ',' << row[3] << ']';
                std::cout << " forget=" << proof.forget << " isolated=" << proof.isolated
                          << " 4999/5000ms, threshold, correction, revoke, collection preserved\n";
            }
            for (const auto* name : {"trip", "interrupted"})
                check(std::filesystem::remove(root / (std::string(name) + ".sqlite3")), "journey cleanup");
            std::cout << "PASS trip gift=" << proof.gift << " pending,stars,leaves,letters";
            for (const auto& row : proof.trip) std::cout << " [" << row.pending << ',' << row.items[0] << ','
                                                       << row.items[1] << ',' << row.items[2] << ']';
            std::cout << " reset and reopened 11999/12000/60000ms\n";
        }
        std::cout << "PASS ENABLE " << pack.text(PV_TEXT_DISPLAY_NAME, 0) << ' ' << size
                  << " SAFE";
        for (const auto& s : proof.safety) std::cout << ' ' << s.age << '+' << s.elapsed << '=' << s.safe;
        std::cout << " exact=" << proof.exact << " protected=" << proof.protectedMove
                  << " windows=" << proof.windows << " switch=" << proof.switched
                  << " expired=" << proof.timeout << " interrupted=" << proof.interrupted
                  << " daily=" << proof.daily << " touch=" << proof.touch << " drag=" << proof.drag << '\n';
    }
}

} // namespace pv::test
