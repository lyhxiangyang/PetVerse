#pragma once

#include "desktop_bridge.hpp"
#include "proactive.hpp"

namespace pv {

inline std::optional<PromptLayout> deskPlacement(const DeskBatch& batch, const DeskSpace& live,
                                                  Awake now, Point pet, int side, bool choices) {
    if (!batch.survey.fresh(live, now)) return {};
    auto layout = promptLayout(live.work, live.scale, pet, side, false, choices);
    if (!layout) return {};
    auto& at = layout->place;
    const int width = live.scale.pixels(layout->width), height = live.scale.pixels(layout->height());
    for (int attempt = 0; attempt < 2; ++attempt) {
        if (batch.survey.free(batch.windows, {at.origin.x, at.origin.y,
                                               at.origin.x + width, at.origin.y + height})) return layout;
        at.below = !at.below;
        at.origin.y = at.below ? pet.y + side : pet.y - height;
    }
    return {};
}

inline bool validDeskChoice(const PvDesktopState& s, Ticket shown, Awake now,
                            const DesktopBridge& desk, bool answer) {
    return shown && s.token == shown && !(s.flags & PV_DESK_HIDE) && !desk.expired(now) &&
           (!answer || (s.flags & PV_DESK_CHOICES));
}

} // namespace pv
