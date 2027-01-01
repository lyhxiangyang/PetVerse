#pragma once
#include "desk_single.hpp"
#include "../../src/journal_page.hpp"

namespace pv::test {

// No simulated settings, RECOVER, EXPLORE, TALK or precise observation.
// This path starts with the actual first adoption and an ordinary Win32 batch.
inline void automaticDesk(const Pack& pack, const std::filesystem::path& root) {
    const auto path = root / "just-adopted.sqlite3";
    check(!std::filesystem::exists(path), "stale automatic fixture");
    constexpr auto noon = DeskCase<DeskSingle>::noon;
    std::string who;
    unsigned gift = 0;
    Time daily = 0, reaction = 0, away = 0, bank = 0, done = 0;
    const auto quiet = [](DeskSingle& session, const PvDesktopState& s) {
        PvProactiveState speech{};
        check(!pv_proactive_state(session.ctx(), &speech) && !speech.options && !speech.saved_options &&
              !speech.token && !speech.phase && s.options == PV_DESK_DEFAULT && !s.token &&
              !(s.flags & (PV_DESK_EXACT | PV_DESK_CHOICES)) && !s.calm && !s.play && !s.correction,
              "unsolicited speech, memory or precision");
    };
    {
        DeskSingle session(pack, path);
        const auto identity = session.identity();
        who = identity.instance_id;
        const DeskSpace screen{identity.epoch, 1, {0,0,1200,800}, {96}};
        DesktopBridge host;
        host.bind(session, identity.epoch, 1000);
        check(!who.empty() && session.step(0).adopted, "adoption");
        quiet(session,host.state());
        bool gave = false, kept = false;
        for (Time ms = 0; ms <= 3600000; ms += 200) {
            const Awake now = 1000 + ms;
            if (ms && ms % 30000 == 0) check(session.sync({noon + ms,0},0), "automatic calendar");
            if (ms) session.step(200);
            DeskBatch batch;
            batch.survey = {screen,now,{{},false,false,false,true},true};
            if (ms < 4000) {
                const int x = ms < 3000 ? 175 : 270;
                batch.windows.add(1, {x,20,x + 560,630}, screen.work, screen.scale);
            }
            check(host.submit(session, now, batch, screen, now), "ordinary batch");
            session.step(0);
            check(!host.issue(session, now, PV_DESK_STATE), "read automatic");
            const auto& s = host.state();
            quiet(session,s);
            if (!reaction && s.phase == PV_DESK_REACT && s.scene == PV_DESK_GONE) reaction = ms;
            if (!daily && s.phase == PV_DESK_ACTIVITY && s.scene >= PV_DESK_TIDY &&
                s.scene <= PV_DESK_MISHAP && session.supports(s.event)) daily = ms;
            if (!away && s.phase == PV_DESK_AWAY && (s.flags & PV_DESK_PENDING)) away = ms;
            if (s.phase == PV_DESK_RETURN && !bank) {
                check(away && ms - away == 12000 && !(s.flags & PV_DESK_PENDING) &&
                      s.gift >= PV_DESK_STAR && s.gift <= PV_DESK_LETTER, "automatic settlement");
                gift = s.gift;
                bank = ms;
            }
            check(s.stars == (gift == PV_DESK_STAR) && s.leaves == (gift == PV_DESK_LEAF) &&
                  s.letters == (gift == PV_DESK_LETTER), "wrong or duplicate autonomous gift");
            if (bank && s.phase == PV_DESK_GIFT) gave = true;
            if (gave && s.phase == PV_DESK_KEEP) kept = true;
            if (kept && s.phase == PV_DESK_IDLE) { done = ms; break; }
        }
        check(daily && reaction && done && done - bank == 6000, "incomplete autonomous day");
        check(session.sync({noon + done,0},PV_HOST_EXIT), "save automatic");
    }
    {
        DeskSingle session(pack, path, done + 15000);
        check(session.identity().instance_id == who, "different companion on restart");
        DesktopBridge host;
        host.bind(session, session.identity().epoch, 1000);
        const auto& s = host.state();
        quiet(session,s);
        check(s.stars == (gift == PV_DESK_STAR) && s.leaves == (gift == PV_DESK_LEAF) &&
              s.letters == (gift == PV_DESK_LETTER) && !s.gift && !(s.flags & PV_DESK_PENDING),
              "autonomous gift replayed after restart");
        std::cout << "PASS fresh adoption " << pack.text(PV_TEXT_DISPLAY_NAME,0)
                  << " reaction=" << reaction << " daily=" << daily << " away=" << away << " bank=" << bank
                  << " kept=" << done << " gift=" << gift << " reopened options=" << s.options
                  << " calm=" << s.calm << " play=" << s.play << " no permission or dialogue\n";
    }
    check(std::filesystem::remove(path), "auto fixture cleanup");

    // Saved non-default options are still respected by both the library and
    // individual memory controls, even though they have no UI of their own.
    {
        DeskSingle session(pack,path);
        DeskEvidence proof;
        DeskCase<DeskSingle> trial(session,104,proof);
        check(!trial.edit(PV_DESK_SET, 0), "legacy opt-out");
        trial.sample();
        check(trial.host.issue(session,trial.now,PV_DESK_EXPLORE) == PV_PACK_REJECTED &&
              !journalAllows(JournalPage::Collection,Command::Explore,trial.state(),false),
              "trip enabled after legacy opt-out");
        trial.advance(30000);
        check(!trial.state().phase && !trial.state().options, "autonomy overwrote opt-out");
        for (auto code : {Command::Remember,Command::Share,Command::Remember}) {
            const auto next = journalOptions(trial.state().options,code);
            check(!trial.edit(PV_DESK_SET,next) && !(trial.state().options & PV_DESK_DEFAULT),
                  "memory changed legacy options");
        }
    }
    check(std::filesystem::remove(path), "legacy option fixture cleanup");
}
} // namespace pv::test
