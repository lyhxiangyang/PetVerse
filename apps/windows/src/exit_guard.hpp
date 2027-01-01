#pragma once

namespace pv {

// The only affirmative result is the second custom TaskDialog button.
// Enter on the default, Esc, the close box and creation failure all stay.
struct ExitGuard {
    static constexpr auto warning = L"这次更改还没保存。现在退出，重开时可能恢复之前的记忆和授权。";
    static constexpr auto stay = L"暂不退出";
    static constexpr auto leave = L"仍然退出";
    static constexpr int leaveId = 1001;
    bool confirming = false;
    bool endingSession = false;
    bool interrupted = false;

    void session(bool ending) {
        endingSession = ending;
        if (ending && confirming) interrupted = true;
    }

    template<class Retry, class Confirm>
    bool allow(bool interactive, bool pending, Retry retry, Confirm confirm) {
        if (confirming || endingSession) return false;
        if (!interactive || !pending) return true;
        confirming = true;
        interrupted = false;
        const bool saved = retry(); // ordinary sync only, no EXIT boundary
        const bool accepted = saved || (!interrupted && confirm() == leaveId);
        confirming = false;
        return accepted && !interrupted;
    }
};

} // namespace pv
