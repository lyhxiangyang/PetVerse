#pragma once

#include "panel.hpp"
#include <exception>

namespace pv {
constexpr auto welcomeClass = L"PetVerse.Welcome";
struct BundledPack {
    const wchar_t* folder;
    const char* id;
    const wchar_t* version;
    const wchar_t* description;
    const wchar_t* shortText;
};
inline constexpr std::array<BundledPack, 2> bundledPacks{{
    {L"starmoon", "fb6c7cf4-b606-4283-8bf0-b0661dcdba05", L"0.13.0", L"展翅滑翔，窗边探头", L"窗边探头"},
    {L"qingya", "75e07656-3743-44e9-9d76-f0a1153be1d3", L"1.4.0", L"撑伞滑翔，踩小水花", L"撑伞滑翔"}
}};

// This object and the verified artwork outlive the chooser. No close/reopen
// between the winning adoption transaction and the first native frame.
struct Companion {
    Core core{executableDir() / L"pet_core.dll"};
    Assets assets;
    Companion(const fs::path& pack, const char* expectedId) : assets(core, pack, expectedId) {}
};

std::unique_ptr<Companion> openPreview(const fs::path& pack);

class Welcome {
    friend struct AdoptionTest;
    enum Control { Star = 101, Rain, NameLabel, Name, Confirm, Cancel };
    const fs::path root_, profile_;
    const bool testing_;
    std::array<Portrait, 2> portraits_;
    std::unique_ptr<Companion> ready_;
    HWND window_ = nullptr, edit_ = nullptr, hot_ = nullptr, focused_ = nullptr;
    HFONT font_ = nullptr;
    HPOWERNOTIFY power_ = nullptr;
    HWINEVENTHOOK foreground_ = nullptr;
    bool session_ = false;
    Visibility visibility_{};
    Monitor screen_{};
    Foreground testForeground_{};
    Calendar testClock_{1704067200000LL, 480};
    bool testInput_ = true;
    bool layout_ = false, compact_ = false, shown_ = false, keyboard_ = false;
    bool composing_ = false, committing_ = false, done_ = false;
    std::exception_ptr fault_;
    int choice_ = -1;
    const wchar_t* error_ = nullptr;
    Surface background_;
    Scale scale_{};
    int px(int point) const { return scale_.pixels(point); }
    HWND child(int code) const { return GetDlgItem(window_, code); }
    int width() const { return compact_ ? 318 : 500; }
    int height() const { return compact_ ? 406 : 480; }
    Area rect(int code) const;
    void position();
    void paint();
    void button(HWND control, HDC dc, UINT state);
    void print(HDC dc);
    void hint(HDC dc);
    std::wstring nickname() const;
    std::wstring cue() const;
    void update();
    void focus(HWND next);
    bool translate(const MSG& key, bool reverse);
    void submit();
    void create();
    void refresh(bool activate = false);
    int open(const BundledPack& pack, const PvIdentity& expected, const std::wstring& nickname);
    void begin();
    LRESULT handle(HWND window, UINT message, WPARAM wp, LPARAM lp);
    static LRESULT CALLBACK procedure(HWND window, UINT message, WPARAM wp, LPARAM lp);
    static LRESULT CALLBACK childProcedure(HWND control, UINT message, WPARAM wp, LPARAM lp,
                                           UINT_PTR, DWORD_PTR ref);
public:
    Welcome(fs::path root, fs::path profile, bool testing = false)
        : root_(std::move(root)), profile_(std::move(profile)), testing_(testing) {
        if (testing_) screen_ = {nullptr, {0, 0, 1000, 720}, {96}, {0, 0, 1000, 760}};
    }
    ~Welcome();
    std::unique_ptr<Companion> run();
};
} // namespace pv
