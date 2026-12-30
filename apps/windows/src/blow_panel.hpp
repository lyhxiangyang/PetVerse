#pragma once

#include "panel.hpp"
#include "blow_input.hpp"

namespace pv {
class App;

class BlowPanel {
    friend class App;
    friend struct BlowTest;
    App* app_ = nullptr;
    Epoch epoch_ = 0;
    PvBubbleState state_{};
    Ticket sequence_ = 0;
    Time phaseTime_ = 0;
    WindFilter filter_;
    BlowPress press_;
    HWND window_ = nullptr, blow_ = nullptr, wind_ = nullptr, close_ = nullptr, status_ = nullptr;
    HWND focus_ = nullptr, hot_ = nullptr;
    bool ready_ = false, releasing_ = false, inside_ = false, contrast_ = false;
    BlowLayout layout_{};
    Scale scale_{};
    Surface backdrop_;

    int px(int value) const { return scale_.pixels(value); }
    HWND button(BlowKey key) const {
        return key == BlowKey::Blow ? blow_ : key == BlowKey::Wind ? wind_ : close_;
    }
    BlowKey target(HWND child) const {
        return child == blow_ ? BlowKey::Blow : child == wind_ ? BlowKey::Wind : BlowKey::Close;
    }
    BlowStamp stamp() const { return {epoch_, state_.token, state_.round, state_.phase, sequence_}; }
    bool precise() const {
        return state_.phase >= PV_BUBBLE_BLOWING && state_.phase <= PV_BUBBLE_POPPING;
    }
    bool open(App& app, const PvBubbleState& state, BlowLayout layout);
    void update(const PvBubbleState& state, Point origin);
    void close();
    void dismiss(bool lostFocus = false);
    bool focused() const;
    void focus(HWND child);
    void fail();
    void clearPress();
    void abortPress();
    bool down(BlowSource source, BlowKey key, Time sent);
    void up(BlowSource source, BlowKey key, Time sent, bool inside);
    void activate(BlowKey key);
    bool key(HWND child, UINT message, WPARAM wp, LPARAM lp, bool modified, bool shift);
    bool wheel(HWND receiver, WPARAM wp, LPARAM lp);
    bool contains(Point screen) const;
    bool insideButton(HWND child, LPARAM lp) const;
    void paint();
    void control(HWND child, HDC dc);
    void print(HDC dc, bool children);
    static LRESULT CALLBACK procedure(HWND window, UINT message, WPARAM wp, LPARAM lp);
    static LRESULT CALLBACK childProcedure(HWND child, UINT message, WPARAM wp, LPARAM lp,
                                            UINT_PTR, DWORD_PTR ref);
    LRESULT handle(HWND window, UINT message, WPARAM wp, LPARAM lp);
    LRESULT handleChild(HWND child, UINT message, WPARAM wp, LPARAM lp);
public:
    ~BlowPanel() { close(); }
    HWND window() const { return window_; }
};
} // namespace pv
