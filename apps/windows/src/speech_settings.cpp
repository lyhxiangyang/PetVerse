#include "app.hpp"

namespace pv {
namespace {
unsigned option(Command command) {
    switch (command) {
    case Command::Speak: return PV_PRO_ON;
    case Command::IdleTime: return PV_PRO_IDLE;
    case Command::Goodnight: return PV_PRO_NIGHT;
    case Command::Mute: return PV_PRO_MUTED;
    default: return 0;
    }
}
}

void App::speechMenu(HMENU settings) const {
    const auto state = core_.proactive();
    const bool journal = formal() && desk_.enabled();
    if (!journal && !(state.flags & (PV_PRO_AVAILABLE | PV_PRO_HAS_EXAMPLES))) return;
    bool example = false;
    for (const auto theme : exampleOrder) {
        if (core_.example(theme).line_id) {
            example = true;
            break;
        }
    }
    const bool available = (state.flags & PV_PRO_AVAILABLE) && !preview_ && !core_.transient();
    if (!available && !example && !journal) return;
    const auto list = CreatePopupMenu();
    if (!list || !AppendMenuW(settings, MF_POPUP, reinterpret_cast<UINT_PTR>(list), L"主动交流(&D)")) {
        if (list) DestroyMenu(list);
        throw std::runtime_error("speech settings");
    }
    const auto info = [list](const wchar_t* text) {
        require(AppendMenuW(list, MF_STRING | MF_GRAYED, 0, text) != FALSE, "speech note");
    };
    const auto item = [list, &state](Command cmd, const wchar_t* text, bool enabled) {
        const UINT flags = MF_STRING | (enabled ? MF_ENABLED : MF_GRAYED) |
                           (state.options & option(cmd) ? MF_CHECKED : MF_UNCHECKED);
        require(AppendMenuW(list, flags, id(cmd), text) != FALSE, "speech setting");
    };
    const auto entry = journal ? example ? L"示例、收藏与记忆…(&E)" : L"收藏与记忆…(&E)" : L"看看示例(&E)";
    const bool canShow = (example || journal) && !visibility_.hidden() && panel_.view() == View::Hidden;
    if (!available) {
        item(Command::Examples, entry, canShow);
        return;
    }
    const bool enabled = (state.options & PV_PRO_ON) != 0;
    if (speechSaveFailure_) info(speechSaveFailure_);
    if (const auto pending = speechPending(state)) info(pending);
    info(L"仅在本机判断，系统专注可能不同步");
    item(Command::Speak, L"允许主动说话(&S)", available);
    info(L"默认只在互动后接一句");
    item(Command::IdleTime, L"参考本机空闲时长(&I)", enabled);
    info(L"允许后，输入短暂停顿时也可能开口");
    info(L"只看距上次输入的时长，不记录、不上传");
    item(Command::Goodnight, L"允许晚安（21–23 点）(&N)", enabled);
    item(Command::Mute, L"保持静音（直到手动取消）(&M)", enabled);
    AppendMenuW(list, MF_SEPARATOR, 0, nullptr);
    item(Command::Examples, entry, canShow);
}

void App::changeSpeech(Epoch epoch, Command command) {
    if (!current(epoch)) return;
    if (command == Command::Examples) {
        showExample(false);
        if (formal() && !prompt_.window()) openJournal(nullptr);
        return;
    }
    const auto state = core_.proactive();
    const auto flag = option(command);
    if (!flag || preview_ || core_.transient() || !(state.flags & PV_PRO_AVAILABLE) ||
        (flag != PV_PRO_ON && !(state.options & PV_PRO_ON))) return;
    withdrawSpeech();
    const auto next = flag == PV_PRO_ON && (state.options & flag) ? 0u : (state.options ^ flag);
    const bool saved = core_.configureSpeech(epoch, next) == PV_PACK_OK;
    const auto after = core_.proactive();
    speechSaveFailure_ = speechSaveFailure(command, saved, next, after.options);
    speechEnabled_ = canSpeak(after);
    if (!saved && !testing_) {
        std::wstring warning;
        if (speechSaveFailure_) warning = std::wstring(speechSaveFailure_) + L"。请稍后再试。";
        if (const auto pending = speechPending(after)) {
            if (!warning.empty()) warning += L"\n";
            warning += pending;
            if (after.options != after.saved_options) warning += L"。重启后可能恢复上次的设置。";
        }
        if (warning.empty()) warning = L"未能保存设置。请稍后再试。";
        MessageBoxW(pet_, warning.c_str(), L"主动交流", MB_OK | MB_ICONWARNING);
    }
    updateSpeech(saved);
    schedule();
}

void App::showExample(bool next) {
    if (blowing() || drum_.window() || echoBusy_ || visibility_.hidden() || panel_.view() != View::Hidden || inMenu_ || !frame_.adopted ||
        gesture_.held() || gesture_.waiting() || prompt_.ticket()) return;
    if (!next) previewIndex_ = 0;
    for (unsigned attempt = 0; attempt < std::size(exampleOrder); ++attempt) {
        const auto theme = exampleOrder[previewIndex_];
        previewIndex_ = (previewIndex_ + 1) % static_cast<unsigned>(std::size(exampleOrder));
        const auto entry = core_.example(theme);
        if (!entry.line_id) continue;
        const auto layout = promptLayout(screen_.work, screen_.scale, origin_, sprite_.width(),
                                         true, entry.kind == PV_PRO_ASK);
        setRoam(false);
        if (!layout || !prompt_.prepare(entry, 0, *layout) || !prompt_.present()) prompt_.close();
        step();
        updateSpeech();
        schedule();
        return;
    }
}

} // namespace pv
