#pragma once

#include "graphics.hpp"
#include "journal_page.hpp"

namespace pv {

HFONT uiFont(int pixels, int weight);
bool drawLabel(HDC dc, Scale scale, const std::wstring& text, int x, int y, int width, int height,
               int points, COLORREF color, int weight, UINT align, int minimumPoints);
bool drawParagraph(HDC dc, Scale scale, unsigned theme, std::wstring& typeface,
                   const std::wstring& text, int x, int y, int w, int h, int pt, bool compact, int lift = 0);

constexpr UINT panelMessage = WM_APP + 8;
enum class View { Hidden, Adoption, Rename, Chat, Help, Identity, Another, Journal };

// One accessible, keyboard-navigable native popup. It only takes focus after
// explicit interaction (or first launch). The pet itself is always nonactivating.
constexpr auto keyboardName = L"键盘操作…";
constexpr auto keyboardHint = L"用键盘聊天、触碰或玩耍";
constexpr auto previewRename = L"仅本次预览生效，不写入本地档案";

// Native keyboard transfers only move activation within our own thread.
// Showing a destination may pump messages, so check ownership again after it.
inline bool transferActivation(HWND previous, HWND destination) {
    if (!previous || !destination || GetForegroundWindow() != previous || GetActiveWindow() != previous)
        return false;
    ShowWindow(destination, SW_SHOWNOACTIVATE);
    if (GetForegroundWindow() != previous || GetActiveWindow() != previous) return false;
    SetActiveWindow(destination);
    return GetForegroundWindow() == destination && GetActiveWindow() == destination;
}

class Panel {
    friend class App;
    friend struct ManagementTest;
    friend struct DesktopTest;
    friend struct JournalTest;
    std::array<std::wstring, 3> itemNames_{};
    PvDesktopState journal_{};
    bool privacyPending_ = false;
    JournalPage journalPage_ = JournalPage::Collection;
    std::wstring journalNotice_;
    bool confirmForget_ = false;
    void createJournal();
    void positionJournal();
    void journalArt();
    void refreshJournal(const PvDesktopState& state, bool privacyPending, bool navigate = false);
    void journalNotice(const wchar_t* message);
    Ticket generation_ = 0;
    int sending_ = 0;
    HWND focus_ = nullptr;
    bool preview_ = false;
    std::wstring renameTitle() const {
        return preview_ ? std::wstring(L"修改昵称 · ") + previewRename : L"修改昵称";
    }
    std::wstring guide() const {
        auto text = assets_.help;
        if (assets_.catchesLedges) text += L"窗沿也能接住它。";
        if (assets_.previewExamples) text += L"可在设置中看主动交流示例。";
        return text;
    }
    void focus(HWND control);
    bool consume(WPARAM code, LPARAM generation) {
        if (!window_ || generation_ != static_cast<Ticket>(generation) || !sending_ ||
            code != static_cast<WPARAM>(sending_)) return false;
        sending_ = 0;
        return true;
    }
    friend struct SelfTest;
    Assets& assets_;
    bool testing_;
    Epoch epoch_ = 0;
    HWND packId_ = nullptr;
    HWND instanceId_ = nullptr;
    HWND owner_ = nullptr;
    HWND window_ = nullptr;
    HWND edit_ = nullptr;
    HWND reading_ = nullptr;
    HWND hot_ = nullptr;
    HFONT editFont_ = nullptr;
    Scale scale_;
    View view_ = View::Hidden;
    Surface background_;
    std::wstring name_;
    std::wstring status_;
    bool nameFits_ = false;
    bool statusFits_ = false;
    bool textFits_ = false;
    unsigned bubble_ = 0;
    std::wstring typeface_;
    std::wstring text_;
    int choice_ = -1;
    int tailX_ = 0;
    bool below_ = false;
    const wchar_t* error_ = nullptr;
    bool layout_ = false;
    bool composing_ = false;
    bool failed_ = false;

    static LRESULT CALLBACK procedure(HWND window, UINT message, WPARAM wp, LPARAM lp);
    static LRESULT CALLBACK childProcedure(HWND window, UINT message, WPARAM wp, LPARAM lp,
                                           UINT_PTR, DWORD_PTR ref);
    LRESULT handle(HWND window, UINT message, WPARAM wp, LPARAM lp);
    int px(int points) const { return scale_.pixels(points); }
    int cardTop() const { return below_ ? bubbleTail : 0; }
    bool adopting() const { return view_ == View::Adoption || view_ == View::Another; }
    Command submit() const {
        return view_ == View::Adoption ? Command::Adopt :
               view_ == View::Another ? Command::ConfirmAnother :
               view_ == View::Rename ? Command::Save : Command::Close;
    }
    void send(Command command) {
        if (layout_ || sending_) return;
        sending_ = id(command);
        SendMessageW(owner_, panelMessage, sending_, static_cast<LPARAM>(generation_));
        sending_ = 0;
    }
    int fieldTop() const { return adopting() ? 296 : 137; }
    int fieldLeft() const { return adopting() ? 32 : 65; }
    bool label(HDC dc, const std::wstring& text, int x, int y, int width, int height,
               int points, COLORREF color, int weight = FW_NORMAL, UINT align = DT_CENTER,
               int minimumPoints = 0) const {
        return drawLabel(dc, scale_, text, x, y, width, height, points, color, weight, align, minimumPoints);
    }
    void paragraph(HDC dc, const std::wstring& text, int x, int y, int w, int h, int pt);
    void createNumbers(const PvIdentity& identity);
    void positionNumbers();
    void identityArt(g::Graphics& graphics);
    void identityLabels(HDC dc);
    void formArt(g::Graphics& graphics);
    void formLabels(HDC dc);
    void background();
    void button(HWND control, HDC target, UINT state);
    void addButton(Command command, const wchar_t* text);
    void refresh();
    void setShape();

public:
    explicit Panel(Assets& assets, bool testing, bool preview = false)
        : preview_(preview), assets_(assets), testing_(testing) {}
    ~Panel() { close(); }
    void open(HWND owner, View view, const std::wstring& name, Monitor screen, Point pet, int size,
              std::wstring status, const PvIdentity& identity, bool canInvite, HWND previous = nullptr,
              const PvDesktopState* journal = nullptr, bool privacyPending = false);
    void position(Monitor screen, Point pet, int size);
    void follow(Monitor screen, Point pet, int size);
    void close();
    bool activate(HWND previous = nullptr);
    bool translate(const MSG& message, bool reverse = false);
    std::wstring nickname() const;
    void invalid(int status);
    void reply(int category, Speech speech, std::wstring status);
    void updateStatus(std::wstring status);
    const std::wstring& text() const { return text_; }
    View view() const { return view_; }
    HWND window() const { return window_; }
    HWND edit() const { return edit_; }
    bool failed() const { return failed_; }
    bool hasError() const { return error_ != nullptr; }
    unsigned bubble() const { return bubble_; }
};

} // namespace pv
