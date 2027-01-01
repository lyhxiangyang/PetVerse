#pragma once

#include "../src/app.hpp"
#include <ostream>

namespace pv {

struct SpeechEvidence {
    unsigned variants = 0, lines = 0, invitations = 0;
    bool defaultOff = false, previewClean = false, focusKept = false, manualUntouched = false;
    bool pausedReading = false, interrupted = false, reopened = false, replyOnce = false;
    bool revoked = false, hidden = false;
    unsigned disabledIdle = 0, idle = 0;
    std::array<Time, 2> durations{};
    std::array<unsigned, 4> missed{};
    std::array<Time, 3> intervals{};
    void report(std::ostream& out) const;
};

struct PromptTest {
    App& app;
    fs::path folder;
    SpeechEvidence& proof;
    bool contextual = false;
    Prompt& surface() const { return contextual ? app.deskPrompt_ : app.prompt_; }
    void saveDesk(const std::string& name, std::ostream& positions) const;
    void catalogue();
    void checkControls() const;
    void save(const fs::path& path, const fs::path& dark = {}) const;
    void menu(Command choice);
    void directPat();
    HWND child(PromptAction key) const;
    void key(PromptAction action, UINT code);
    void click(PromptAction action);
    void examples(bool exportView);
    void advance(Time ms);
    void enable();
    void waitForDisplay();
    std::wstring doubleClick();
    void accept();
    void pause();
    void revoke();
    void environment();
    void interruption();
    void sequence();
    static SpeechEvidence run(Core& core, Assets& assets, const fs::path& root, const fs::path& output);
};

} // namespace pv
