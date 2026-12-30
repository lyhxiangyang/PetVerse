#include "app.hpp"
#include "chain_art.hpp"

namespace pv {
void App::bindChain() {
    if (epoch_ && core_.chainGeometry().enabled()) chain_.enable(core_, epoch_);
    assets_.loadSpeech(core_); // Includes the two per-pack gestures only after ENABLE.
}

void App::hideChain() {
    if (marker_ && IsWindowVisible(marker_)) ShowWindow(marker_, SW_HIDE);
}

// For synchronous interruptions only. Never called from an old token callback.
void App::resetChain() {
    if (!chain_.enabled() || changing_ || exitStarted_) return;
    if (chain_.watching() || gesture_.ticket()) {
        const bool visible = chain_.visible() != 0;
        chain_.reset(core_);
        hideChain();
        if (visible) {
            frame_ = core_.step();
            animation_.set(now(), frame_.next_ms);
        }
    }
}

bool App::paintChain(const PvChainState& hint, bool initial) {
    const auto scale = screen_.scale;
    const int side = sprite_.width();
    if (!core_.chainGeometry().matches(frame_, hint, assets_.atlas, sprite_.pixels(), side, scale)) return false;
    if (!initial) {
        return marker_ && (testing_ || IsWindowVisible(marker_)) && markerArt_.width() == side &&
               markerOrigin_.x == origin_.x && markerOrigin_.y == origin_.y;
    }
    if (!marker_) {
        constexpr DWORD style = WS_EX_LAYERED | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT |
                                WS_EX_TOOLWINDOW | WS_EX_TOPMOST;
        marker_ = CreateWindowExW(style, L"STATIC", nullptr, WS_POPUP, 0, 0, 1, 1,
                                  pet_, nullptr, GetModuleHandleW(nullptr), nullptr);
        if (!marker_) return false;
    }
    markerOrigin_ = origin_;
    markerArt_.resize(side, side);
    chain_art::paint(markerArt_.pixels(), side, scale, hint);
    if (testing_) return true; // Explicit offscreen confirmation. Never show a test layer.
    if (!IsWindowVisible(pet_) || !markerArt_.tryPresent(marker_, origin_)) return false;
    ShowWindow(marker_, SW_SHOWNOACTIVATE);
    return IsWindowVisible(marker_) != FALSE;
}

void App::syncChain() {
    if (!chain_.watching()) return;
    const bool allowed = !changing_ && !syncing_ && !visibility_.hidden() && !quitting_ &&
        !exitStarted_ && !inMenu_ && !contextPress_ && !menuHandoff_ && !gesture_.held() &&
        !gesture_.waiting() && !blowing() && !drum_.window() && !prompt_.window() && panel_.view() == View::Hidden;
    if (chain_.sync(core_, frame_, lastTick_, allowed,
                    [this](const auto& hint, bool initial) { return paintChain(hint, initial); },
                    [this] { return awake(); }, [this] { return clickTime(); })) {
        if (!chain_.visible()) hideChain();
        animation_ = {};
        frame_ = core_.step();
    }
}
} // namespace pv
