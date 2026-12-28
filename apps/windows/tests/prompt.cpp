#include "prompt.hpp"
#include "upgrade.hpp"

namespace pv {
namespace {
using Action = PromptAction;

bool enabledItem(HMENU menu, UINT command) {
    for (int i = 0; i < GetMenuItemCount(menu); ++i) {
        if (const auto child = GetSubMenu(menu, i)) {
            if (enabledItem(child, command)) return true;
        } else if (GetMenuItemID(menu, i) == command) {
            return !(GetMenuState(menu, static_cast<UINT>(i), MF_BYPOSITION) & (MF_DISABLED | MF_GRAYED));
        }
    }
    return false;
}
}

void PromptTest::menu(Command choice) {
    app.beginMenu();
    const auto root = app.menu();
    const bool enabled = enabledItem(root, static_cast<UINT>(id(choice)));
    DestroyMenu(root);
    require(enabled && app.endMenu(id(choice)), "missing or disabled speech menu command");
    app.check();
}

void PromptTest::key(Action action, UINT code) {
    MSG message{};
    message.hwnd = child(action);
    message.message = WM_KEYDOWN;
    message.wParam = code;
    require(message.hwnd && app.prompt_.translate(message), "speech keyboard input");
    app.check();
}

void PromptTest::click(Action action) {
    const auto button = child(action);
    require(button != nullptr, "missing clickable speech button");
    SendMessageW(button, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(12, 12));
    app.check();
    require(app.prompt_.pressed_ == button, "button failed to track press");
    SendMessageW(button, WM_LBUTTONUP, 0, MAKELPARAM(12, 12));
    app.check();
}

void PromptTest::examples(bool exportView) {
    const auto before = app.core_.proactive();
    const auto life = app.core_.life();
    const auto frame = app.frame_.displayed();
    const auto reads = app.testSignals_.reads, gates = app.testSignals_.gates;
    menu(Command::Examples);
    for (const auto theme : exampleOrder) {
        auto& prompt = app.prompt_;
        checkControls();
        const auto entry = app.core_.example(theme);
        require(prompt.preview() && !prompt.ticket() && prompt.entry().line_id == entry.line_id &&
                prompt.entry().kind == entry.kind, "wrong preview order");
        if (theme == exampleOrder[0] && exportView) save(folder / L"preview.png");
        key(Action::Another, VK_TAB);
        if (entry.kind == PV_PRO_ASK) {
            key(Action::Accept, VK_RETURN);
            checkControls();
            require(prompt.entry().kind == PV_PRO_REPLY && prompt.entry().line_id == entry.line_id,
                    "preview did not show an answer");
        }
        key(Action::Another, VK_SPACE);
    }
    key(Action::Another, VK_ESCAPE);
    require(!app.prompt_.window(), "Esc left example open");
    menu(Command::Examples);
    click(Action::Later);
    require(!app.prompt_.window(), "deferred preview stayed open");
    menu(Command::Examples);
    click(Action::Close);
    const auto after = app.core_.proactive();
    const auto lifeAfter = app.core_.life();
    const auto frameAfter = app.frame_.displayed();
    require(!app.prompt_.window() && !std::memcmp(&before, &after, sizeof(before)) &&
            !std::memcmp(&life, &lifeAfter, sizeof(life)) && !std::memcmp(&frame, &frameAfter, sizeof(frame)) &&
            app.testSignals_.reads == reads && app.testSignals_.gates == gates, "preview changed real state");
    proof.previewClean = true;
}

SpeechEvidence PromptTest::run(Core& core, Assets& assets, const fs::path& root, const fs::path& output) {
    SpeechEvidence proof;
    test::fixedProfile(core, root / L"试读.sqlite3");
    App app(core, assets, true);
    app.start();
    PromptTest test{app, output / L"proactive", proof};
    test.catalogue();
    test.examples(true);
    return proof;
}

} // namespace pv
