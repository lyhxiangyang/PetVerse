#pragma once
#include "fixtures.hpp"
#include "../answers.hpp"
#include "../../src/proactive.hpp"

namespace pv::test {

class AnswerStream {
    const Pack& pack_;
    FixedProfile profile_;
    std::unique_ptr<void, decltype(&pv_close)> session_;
    Epoch epoch_;
    std::int64_t clock_;
    PvProactiveState state_{};
    Frame frame_;
    unsigned sample_ = PV_PRO_ACTIVE;

    void sync() {
        check(!pv_life_sync(session_.get(), clock_, 0, 0) &&
              !pv_proactive_state(session_.get(), &state_), "invitation clock");
    }
    void send(unsigned op) {
        sync();
        unsigned flags = PV_PRO_READY;
        if (op >= PV_PRO_SHOWN) flags |= PV_PRO_VISIBLE;
        if (op > PV_PRO_SHOWN) flags |= PV_PRO_CONTINUOUS;
        const auto idle = needsIdle(state_, op, PV_PRO_CLEAR) ? sample_ : PV_PRO_NO_SAMPLE;
        const PvProactiveInput event{state_.token, op, PV_PRO_CLEAR, flags, 0, idle, 0};
        check(!pv_proactive_event(session_.get(), &event, &state_), "invitation receipt");
    }
    void step(Time dt) {
        PvFrameEx raw{};
        check(!pv_step_v2(session_.get(), dt, &raw) && Frame(raw).valid(pack_.info), "answer step");
        frame_ = Frame(raw);
        if (frame_.has(PV_FLAG_SCENE_DUE)) {
            check(!pv_roam_scene(session_.get(), epoch_, PV_ROAM_FRESH, nullptr, 0) &&
                  !pv_step_v2(session_.get(), 0, &raw), "empty scene before speech");
            frame_ = Frame(raw);
        }
    }
public:
    AnswerStream(const Pack& pack, int size, const std::filesystem::path& path, Invitation invitation)
        : pack_(pack), profile_(path, "answer"),
          session_(openSession(profile_.path.string(), pack.handle.get(), PV_OPEN_SINGLE), pv_close),
          epoch_(epochOf(session_.get())), clock_(invitation.start()) {
        sync();
        pv_bounds(session_.get(), 0, 0, 1000, 720);
        PvChainState state{};
        check(!pv_chain(session_.get(), epoch_, 0, PV_CHAIN_ENABLE, nullptr, &state) && !state.token,
              "enable before invitations");
        command(size == 96 ? Command::Small : Command::Large);
        check(!pv_roam_scene(session_.get(), epoch_, PV_ROAM_READY, nullptr, 0) &&
              !pv_proactive_set(session_.get(), epoch_, PV_PRO_ON | PV_PRO_IDLE), "enable invitations");
        send(PV_PRO_ENV);
        step(0);
    }
    const Frame& frame() const { return frame_; }
    void painted() const {
        PvChainState state{};
        check(pv_pack_uses_tile(pack_.handle.get(), frame_.physical) == 1 &&
              !pv_chain(session_.get(), epoch_, 0, PV_CHAIN_STATE, nullptr, &state) && !state.token,
              "missing answer tile or spurious chain");
    }
    Time delay() const { return frame_.next_ms; }
    void command(Command cmd) {
        check(!pv_command(session_.get(), epoch_, id(cmd)), "invitation pose");
        step(0);
    }
    void idle(bool pause) { sample_ = pause ? PV_PRO_PAUSE : PV_PRO_ACTIVE; }
    unsigned asking() const {
        return state_.phase == PV_PRO_SHOWING && state_.kind == PV_PRO_ASK ? state_.line_id : 0;
    }
    void advance(Time dt) {
        const bool due = state_.next_ms && dt >= state_.next_ms;
        step(dt);
        clock_ += dt;
        sync();
        if (due && !state_.token) {
            send(PV_PRO_POLL);
            if (state_.phase == PV_PRO_PREPARED) {
                send(PV_PRO_VERIFY);
                send(PV_PRO_SHOWN);
                check(!pv_roam_scene(session_.get(), epoch_, PV_ROAM_BUSY, nullptr, 0), "speech busy");
                step(0);
            }
        }
    }
    void accept() {
        advance(500);
        send(PV_PRO_YES);
        check(state_.phase == PV_PRO_ANSWERED && state_.kind == PV_PRO_REPLY, "answer acknowledgement");
        step(0);
    }
};

inline std::bitset<4> answerStreams(const Pack& star, const Pack& rain, const std::filesystem::path& root) {
    std::bitset<4> proof;
    unsigned index = 0;
    for (const auto* pack : {&star, &rain}) for (const int size : {96, 104}) {
        std::bitset<12> answers;
        for (const auto invitation : invitations) {
            const auto fixture = root / ((pack == &star ? "starmoon-" : "qingya-") +
                                         std::to_string(invitation.seed) + ".sqlite3");
            AnswerStream driver(*pack, size, fixture, invitation);
            awaitInvitation(driver, invitation);
            driver.accept();
            answerFrames(driver, invitation, pack == &rain);
            answers.set(invitation.event - PV_EVT_ANSWER_COZY);
        }
        check(answers.all(), "missing invitation answer");
        proof.set(index++, answers.all());
    }
    std::cout << "PASS both packs and sizes, 16 invitations and 12 animated answers each, key poses and no stray chain\n";
    return proof;
}
} // namespace pv::test
