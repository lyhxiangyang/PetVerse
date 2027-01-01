#pragma once

#include "desktop.hpp"

namespace pv {

// A lease is for the observed screen, scale, work area and binding together.
// Never cache an HWND or assume a later enumeration completed on the same screen.
struct DeskSpace {
    Epoch epoch{};
    std::uintptr_t monitor{};
    Area work{};
    Scale scale{};

    bool matches(const DeskSpace& other) const {
        return epoch && epoch == other.epoch && monitor && monitor == other.monitor &&
               scale.dpi && scale.dpi == other.scale.dpi &&
               work.left == other.work.left && work.right == other.work.right &&
               work.top == other.work.top && work.bottom == other.work.bottom;
    }
};

struct DeskSurvey {
    DeskSpace start{};
    Awake began{};
    Foreground cover{};
    bool clear = false;
    bool obstruction = false;

    bool fresh(const DeskSpace& live, Awake now) const {
        return clear && !obstruction && cover.reliable && start.matches(live) && now >= began && now - began <= 100;
    }

    // Prove that the *whole* rendered footprint fits. The same conversion is
    // used for fractional DPI, negative virtual origins and straddling frames.
    // A support window underneath the feet is allowed only at exact contact.
    bool free(const WindowSnapshot& list, Area pixels) const {
        const auto work = start.work;
        if (!clear || !start.scale.dpi || !list.reliable() ||
            pixels.left < work.left || pixels.top < work.top || pixels.right > work.right ||
            pixels.bottom > work.bottom || pixels.left >= pixels.right || pixels.top >= pixels.bottom)
            return false;
        const auto s = start.scale;
        for (std::uint32_t i = 0; i < list.count(); ++i) {
            const auto& w = list.data()[i];
            if (w.left < s.points(pixels.right) && w.right > s.points(pixels.left) &&
                w.top < s.points(pixels.bottom) && w.bottom > s.points(pixels.top)) return false;
        }
        return true;
    }
};

} // namespace pv
