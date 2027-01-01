#pragma once

#include "panel.hpp"
#include "proactive.hpp"

namespace pv {

class App;
enum class PromptAction { Close = 1, Accept, Later, Another, Body, Journal, Reading };

// A single compact native popup. Opening the examples explicitly is the
// only way this surface can ask for keyboard focus.
class Prompt {
    friend class App;
    friend struct PromptTest;
    struct Child {
        HWND window = nullptr;
        Area rect{};
        std::wstring label;
        std::unique_ptr<Surface> resting;
    };
    App* owner_ = nullptr;
    HWND window_ = nullptr;
    HWND hovered_ = nullptr;
    HWND pressed_ = nullptr;
    HWND focused_ = nullptr;
    PromptLayout layout_{};
    PvProactiveExample entry_{};
    Epoch epoch_ = 0;
    Ticket ticket_ = 0;
    Surface background_;
    std::array<Child, 6> controls_{};
    unsigned painted_ = 0;
    bool contextual_ = false;
    bool changing_ = false;
    bool presented_ = false;
    bool failed_ = false;
    bool assist_ = false;
    bool inside_ = false;
    static LRESULT CALLBACK procedure(HWND, UINT, WPARAM, LPARAM);
    static LRESULT CALLBACK childProcedure(HWND, UINT, WPARAM, LPARAM, UINT_PTR, DWORD_PTR);
    LRESULT handle(HWND window, UINT message, WPARAM wp, LPARAM lp);
    LRESULT child(HWND window, UINT message, WPARAM wp, LPARAM lp);
    Child& control(PromptAction key) { return controls_[static_cast<unsigned>(key) - 1]; }
    void clearChildren();
    void add(PromptAction key, Area rect, const std::wstring& label);
    void configure();
    bool paint(HWND window, HDC dc);
    bool paintAll(HDC dc);
    void reading(unsigned before);
    void activate(PromptAction key, std::optional<Point> released = {});
    void hover(HWND window);
    void resumeHover(Point released);
    void release();
    void fail();

public:
    ~Prompt() { close(); }
    HWND window() const { return window_; }
    Ticket ticket() const { return ticket_; }
    bool preview() const { return window_ && layout_.preview; }
    PvProactiveExample entry() const { return entry_; }
    unsigned hold() const {
        return (inside_ ? PV_PRO_HOVER : 0u) | (pressed_ ? PV_PRO_PRESS : 0u) |
               (focused_ ? PV_PRO_FOCUS : 0u) | (assist_ ? PV_PRO_ASSIST : 0u);
    }
    bool prepare(PvProactiveExample entry, Ticket token, PromptLayout layout);
    bool present();
    bool visible() const;
    bool translate(const MSG& message);
    void close();
};

} // namespace pv
