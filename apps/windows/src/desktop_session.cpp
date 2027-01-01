#include "app.hpp"

namespace pv {

void App::bindDesktop() {
    if (!formal() || !epoch_) return;
    desk_.bind(core_, epoch_, awake());
    deskRefresh_ = true;
}

bool App::desktopReady() const {
    return desk_.enabled() && frame_.adopted && !frame_.paused && !frame_.reduced &&
           !changing_ && !syncing_ && !visibility_.hidden() && !quitting_ && !exitStarted_ &&
           !inMenu_ && !menuHandoff_ && !contextPress_ && !gesture_.held() &&
           !play_.active() && !drum_.window() && !blowing() && !echoBusy_ &&
           !prompt_.window() && !feedback_ && panel_.view() == View::Hidden;
}

void App::readDesktop() {
    if (desk_.enabled()) desk_.issue(core_, lastTick_, PV_DESK_STATE);
}

void App::resetDesktop() {
    if (deskPrompt_.window()) deskPrompt_.close();
    deskLayout_.reset();
    if (deskMark_) hideCue();
    deskBatch_.reset();
    deskCollect_ = false;
    if (!desk_.enabled() || exitStarted_) return;
    desk_.issue(core_, lastTick_, PV_DESK_RESET);
    deskRefresh_ = true;
}

void App::updateDesktop() {
    if (!desk_.enabled()) return;
    auto captured = std::move(deskBatch_);
    const bool due = desk_.due(awake());
    readDesktop();
    if (!desktopReady()) {
        // Keep the click pair intact. Probe and commit still belong to the
        // displayed frame, even if the second click opens a conversation.
        if (!gesture_.held() && !gesture_.waiting() && desk_.sampled()) {
            resetDesktop();
            frame_ = core_.step();
            readDesktop();
        }
        return;
    }
    if (desk_.expired(awake())) resetDesktop();
    const auto question = desk_.state().token;
    if (!captured && !deskRefresh_ && !due && !desk_.due(awake()) &&
        (!question || question == deskPrompt_.ticket())) return;
    if (!testing_ && !IsWindowVisible(pet_) && !desk_.hidden()) return;
    deskRefresh_ = false;
    if (!captured) {
        captured = std::make_unique<DeskBatch>();
        if (!testing_ || testSignals_.deskAvailable)
            captured->windows = sampleWindows(false, nullptr, &captured->survey);
    }
    if (!desktopReady()) return;
    desk_.submit(core_, lastTick_, *captured, deskSpace(), awake());
    // A zero read is the only frame that may be displayed after SAMPLE.
    frame_ = core_.step();
    readDesktop();
    deskLayout_.reset();
    if (desk_.state().token) {
        const auto k = screen_.scale;
        deskLayout_ = deskPlacement(*captured, deskSpace(), awake(), {k.pixels(frame_.x), k.pixels(frame_.y)},
                                    k.pixels(frame_.size), (desk_.state().flags & PV_DESK_CHOICES) != 0);
    }
}

void App::hideDesktop() {
    setHand(false);
    if (!gesture_.dragging() && (gesture_.waiting() || gesture_.held())) {
        core_.cancel(gesture_.cancel());
        if (!testing_) KillTimer(pet_, timerId(clickTimer));
        speed_ = {};
        releaseCapture();
    }
    hideChain();
    hideCue();
    stopFeedback();
    if (prompt_.window()) withdrawSpeech();
    if (!testing_ && IsWindowVisible(pet_)) ShowWindow(pet_, SW_HIDE);
    // Do not write HOST_HIDDEN. The next desktop deadline must stay live.
}

} // namespace pv
