#pragma once

#include "panel.hpp"
#include "echo_layout.hpp"

namespace pv {

class App;
enum class DrumTheme { Neutral, Moon, Rain };

// One temporary, focusable surface. Only the live epoch and panel token may
// route a native callback. No posted press, synthetic timer or beat history.
class Drum {
    friend class App;
    friend struct PlayTest;
    enum : int { Pad = 301, Close, Status };
    App* app_ = nullptr;
    Epoch epoch_ = 0;
    PvEchoState state_{};
    HWND window_ = nullptr, pad_ = nullptr, close_ = nullptr, status_ = nullptr;
    HWND hot_ = nullptr, focus_ = nullptr;
    Point origin_{};
    Scale scale_{};
    DrumTheme theme_ = DrumTheme::Neutral;
    Surface background_;
    DrumSpace space_;
    bool ready_ = false, releasing_ = false, pressed_ = false;
    int px(int value) const { return scale_.pixels(value); }
    void open(App& app, const PvEchoState& state, Point position);
    void update(const PvEchoState& state, Point position);
    void close();
    void focus(HWND button);
    void action(unsigned op);
    void fail();
    bool key(HWND target, UINT message, WPARAM wp, LPARAM lp, bool modified);
    void paint();
    void control(HWND child, HDC target, UINT flags);
    void print(HDC dc, bool children);
    LRESULT handle(HWND window, UINT message, WPARAM wp, LPARAM lp);
    static LRESULT CALLBACK procedure(HWND window, UINT message, WPARAM wp, LPARAM lp);
    static LRESULT CALLBACK childProcedure(HWND child, UINT message, WPARAM wp, LPARAM lp,
                                           UINT_PTR, DWORD_PTR ref);
public:
    ~Drum() { close(); }
    HWND window() const { return window_; }
};

} // namespace pv
