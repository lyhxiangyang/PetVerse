#pragma once

#include "prompt.hpp"
#include "drum.hpp"
#include "blow_panel.hpp"
#include "menu_state.hpp"
#include "ledge.hpp"
#include "chain.hpp"
#include "companion.hpp"
#include "status.hpp"
#include "desk_dialog.hpp"
#include "exit_guard.hpp"
#include <wtsapi32.h>
#include <exception>
#include <tuple>

namespace pv {
constexpr auto petClass = L"PetVerse.Starmoon.Desktop";
constexpr UINT restoreMessage = WM_APP + 3;
constexpr UINT trayMessage = WM_APP + 4;
constexpr UINT syncMessage = WM_APP + 5;
constexpr UINT shellMessage = WM_APP + 6;
constexpr UINT foregroundMessage = WM_APP + 7;
constexpr UINT_PTR tickTimer = 1;
constexpr UINT_PTR clickTimer = 2;
constexpr UINT_PTR effectTimer = 3;
constexpr UINT_PTR displayTimer = 4;
constexpr UINT_PTR startupTimer = 0x10000;
constexpr Time effectDuration = 490;

class App {
    friend struct SelfTest;
    friend struct ManagementTest;
    friend struct KeyboardTest;
    friend struct AdoptionTest;
    friend struct PackReplay;
    friend struct PromptTest;
    friend struct DesktopTest;
    friend struct JournalTest;
    friend class Prompt;
    friend class Drum;
    friend class BlowPanel;
    friend struct BlowTest;
    friend struct PlayTest;
    friend struct RoamTest;
    friend struct LedgeTest;
    friend struct ChainTest;
    friend struct GroundPlayTest;
    Core& core_;
    Assets& assets_;
    const bool testing_;
    const bool preview_;
    Panel panel_;
    Prompt prompt_;
    Prompt deskPrompt_;
    std::optional<PromptLayout> deskLayout_;
    bool deskBusy_ = false;
    bool talkDesktop();
    void syncDeskPrompt();
    void deskAnswer(Epoch epoch, Ticket token, PromptAction action);
    Drum drum_;
    BlowPanel blow_;
    bool blowBusy_ = false;
    bool dismissedBlow_ = false;
    Awake menuStarted_ = 0;
    bool blowing() const { return blowBusy_ || blow_.window(); }
    bool testFocusDenied_ = false;
    std::optional<Time> testBlowMessage_;
    bool echoBusy_ = false;
    bool echoClosing_ = false;
    Deadline speech_;
    Deadline safety_;
    bool speechEnabled_ = false;
    bool speechBusy_ = false;
    bool speechBlocked_ = false;
    const wchar_t* speechSaveFailure_ = nullptr;
    Ticket scheduledTicket_ = 0;
    bool scheduledHold_ = false;
    Point speechAnchor_{};
    unsigned previewIndex_ = 0;
    struct SyntheticSignals {
        HRESULT result = S_OK;
        QUERY_USER_NOTIFICATION_STATE notifications = QUNS_ACCEPTS_NOTIFICATIONS;
        bool unlocked = true, sessionKnown = true, display = true;
        bool reading = false, sampleValid = true, deskAvailable = false;
        Time idleMs = 30000;
        unsigned gates = 0, reads = 0, readers = 0;
    } testSignals_;
    HWND pet_ = nullptr;
    HWND effect_ = nullptr;
    Surface sprite_;
    Surface sparkle_;
    GroundPlay play_;
    HWND cueWindow_ = nullptr;
    Surface cueArt_;
    bool discardedPlay_ = false;
    Limits testLimits_{500, 2, 2, 4, 4};
    std::optional<Time> testMessage_;
    ChainBridge chain_;
    HWND marker_ = nullptr;
    Point markerOrigin_{};
    Surface markerArt_;
    Monitor screen_{};
    Visibility visibility_{};
    bool awaitingDesktop_ = false;
    HPOWERNOTIFY displayNotification_ = nullptr;
    bool sessionNotification_ = false;
    bool shellNotification_ = false;
    bool shellFullscreen_ = false;
    Epoch epoch_ = 0, menuEpoch_ = 0;
    using Menu = std::unique_ptr<std::remove_pointer_t<HMENU>, decltype(&DestroyMenu)>;
    Menu management_{nullptr, DestroyMenu};
    bool menuInvalid_ = false;
    Menu testLastMenu_{nullptr, DestroyMenu};
    unsigned testMenuReturn_ = 0;
    const char* testHandoff_ = nullptr;
    UINT testInterruption_ = 0;
    bool testCaptured_ = false;
    unsigned testPlaySamples_ = 0;
    MenuTouch menuTouch_;
    struct Keyboard {
        HWND window = nullptr, focus = nullptr, manual = nullptr;
        HFONT font = nullptr;
        bool opening = false, cancelled = false, finishing = false, releasing = false;
        Ticket serial = 0;
        Epoch epoch = 0;
        unsigned first = 0;
        std::vector<unsigned> enabled;
    } keys_;
    bool releasingKeys_ = false;
    static LRESULT CALLBACK keysProcedure(HWND window, UINT msg, WPARAM wp, LPARAM lp);
    static LRESULT CALLBACK keyControl(HWND control, UINT msg, WPARAM wp, LPARAM lp,
                                       UINT_PTR serial, DWORD_PTR data);
    bool keyboardEligible() const;
    bool keyboardLive() const;
    bool keysFocused() const;
    void keyFocus(HWND control);
    void openKeyboard();
    bool populateKeyboard();
    void interruptMenu();
    void closeKeys();
    bool endKeyboard(Epoch epoch, Ticket serial, unsigned choice);
    bool activateKey(unsigned choice, Epoch epoch, Ticket serial, const MenuTouch& contact);
    bool hasInvite() const;
    bool manualAllowed() const { return preview_ || (testing_ && core_.multi()); }
    PreferenceNotices preferenceNotices_;
    std::vector<PvInstanceRow> roster_;
    bool changing_ = false;
    UINT_PTR timerBase_ = 0;
    UINT_PTR timerId(UINT_PTR kind) const { return timerBase_ + kind; }
    bool current(Epoch epoch) const { return !changing_ && epoch == epoch_; }
    bool changeCompanion(Epoch epoch, const char* target, const std::wstring& name = {});
    void resetCompanion();
    Frame frame_{};
    Point origin_{};
    Point lastHit_{};
    std::tuple<int, unsigned, bool, bool> painted_{};
    Gesture gesture_;
    Hover hover_;
    Hover body_; // local input also blocks departures without a greeting binding
    bool roamReady_ = false;
    bool contextPress_ = false;
    bool menuHandoff_ = false, trackingPopup_ = false;
    Ticket menuSerial_ = 0;
    JumpOffer jumpOffer_{};
    LedgeBridge ledge_;
    Awake stepDeadline_ = 0;
    unsigned testOpens_ = 0, testPicks_ = 0, testVerifies_ = 0, testCross_ = 0, testCorners_ = 0;
    Velocity speed_;
    WindowWatch windows_;
    Deadline animation_;
    Deadline timer_;
    bool preciseTimer_ = false;
    const MSG* dispatched_ = nullptr;
    const WindowSnapshot* testWindows_ = nullptr;
    unsigned testReads_ = 0;
    unsigned testGround_ = 0, testAir_ = 0, testLate_ = 0, testFailed_ = 0;
    Time testCaptureMs_ = 0;
    std::optional<Point> testPointer_;
    bool testCovered_ = false;
    DesktopBridge desk_;
    bool deskRefresh_ = false, deskCollect_ = false;
    std::unique_ptr<DeskBatch> deskBatch_;
    bool desktopReady() const;
    void bindDesktop();
    void resetDesktop();
    void updateDesktop();
    void readDesktop();
    bool syncLive(Calendar clock, unsigned mask) {
        return desk_.privacyPending() ? desk_.syncAndRead(core_, clock, mask, lastTick_) : core_.sync(clock, mask);
    }
    void hideDesktop();
    void openJournal(HWND previous);
    void journalAction(Command code);
    Foreground testForeground_{{}, false, false, false, true};
    Calendar testCalendar_{1704067200000LL, 480};
    double grabX_ = 0;
    double grabY_ = 0;
    Awake testTime_ = 1000;
    Awake lastTick_ = 0;
    Time effectStart_ = 0;
    HCURSOR hand_ = LoadCursorW(nullptr, IDC_HAND);
    HCURSOR previousCursor_ = nullptr;
    bool handActive_ = false;
    bool tracking_ = false;
    bool releasing_ = false;
    int feedback_ = PV_EFFECT_NONE;
    bool tray_ = false;
    // NOTIFYICON_VERSION_4 returns the 16-bit icon ID in HIWORD(lParam).
    // Re-register on binding changes and drain old callbacks before reuse.
    UINT trayId() const { return static_cast<UINT>((epoch_ % 65535) + 1); }
    bool syncing_ = false;
    bool exitSaved_ = false;
    bool exitStarted_ = false;
    ExitGuard exitGuard_;
    HWND exitDialog_ = nullptr;
    void requestQuit();
    int confirmQuit();
    bool inMenu_ = false;
    bool quitting_ = false;
    UINT taskbarCreated_ = 0;
    std::exception_ptr fault_;

    Awake awake() const;
    Time now() const { return static_cast<Time>(awake()); }
    Time clickTime() const { return testing_ ? now() : GetTickCount(); }
    Calendar calendar() const { return testing_ ? testCalendar_ : systemCalendar(); }
    Time eventTime() const { return testing_ ? testMessage_.value_or(now()) : static_cast<Time>(GetMessageTime()); }
    Limits limits() const;
    Time doubleClickMs() const { return testing_ ? testLimits_.doubleMs : GetDoubleClickTime(); }
    static LRESULT CALLBACK procedure(HWND window, UINT message, WPARAM wp, LPARAM lp);
    static void CALLBACK onForeground(HWINEVENTHOOK, DWORD, HWND, LONG, LONG, DWORD, DWORD);
    LRESULT handle(HWND window, UINT message, WPARAM wp, LPARAM lp);
    void shellNotifications(bool enable);
    void foregroundNotifications(bool enable);
    void displayHint(bool foreground);
    std::optional<Monitor> monitorAt(Point point) const;
    bool fullscreen() const;
    void settleBoundary(bool freezing = false);
    void sync(bool find, Visibility target);
    void refreshVisibility();
    void setSource(bool Visibility::*source, bool on);
    void saveExit();
    void adoptPreview();
    void interruptReunion();
    bool canRoam() const;
    bool setRoam(bool ready);
    void retireRoam();
    bool formal() const;
    bool jumpBusy() const;
    void bindLedge();
    void bindGroundPlay();
    bool supportedBody();
    bool playAllowed();
    bool deskMark_ = false;
    bool ensureCueWindow();
    void syncDeskMark();
    void hideCue();
    bool paintCue(const PvCompanionState& s);
    void syncGroundPlay();
    bool cancelGroundPlay(bool keepGrip = false);
    void settlePlayPress(Awake sample);
    void releasePlay(Point point, Awake sample, Time sent);
    bool beginPlay(Point point, Awake sample, Time sent, Limits thresholds);
    void bindChain();
    void resetChain();
    void hideChain();
    void syncChain();
    bool paintChain(const PvChainState& hint, bool initial);
    bool cancelJump();
    void offerJump();
    bool chooseJump(unsigned choice);
    Frame advanceWindows(Time delta);
    DeskSpace deskSpace() const;
    WindowSnapshot sampleWindows(bool corner = false, bool* permitted = nullptr, DeskSurvey* survey = nullptr);
    bool refreshLedge(Sample reason);
    bool refreshWindows(Sample reason = Sample::Passive);
    void render();
    void advanceFrame(Awake sample, bool advance);
    void stepAt(Awake sample, bool advance = false);
    void step(bool advance = false) { stepAt(awake(), advance); }
    bool canOpenBlow() const;
    bool openBlow(Epoch epoch, Ticket serial);
    bool blowInput(BlowStamp stamp, unsigned op);
    void closeBlow(bool lostFocus = false);
    void syncBlow();
    bool canOpenEcho() const;
    bool echoInput(Epoch epoch, Ticket token, unsigned op);
    void syncEcho();
    void closeEcho();
    void resetPlay();
    bool pendingHighFive() const;
    Time nextWake(Time current) const;
    void schedule();
    void serviceTimer();
    void speechMenu(HMENU settings) const;
    void changeSpeech(Epoch epoch, Command command);
    void showExample(bool next);
    bool canPresent() const;
    unsigned notificationGate();
    unsigned sampleIdle();
    bool screenReader();
    void updateSpeech(bool refreshGate = false);
    void withdrawSpeech();
    void serviceSpeech(bool due, bool recheck);
    void promptAction(Epoch epoch, Ticket token, PromptAction action, std::optional<Point> released = {});
    bool decision(PvProactiveState& state, unsigned op);
    void deliver(PvProactiveState state);
    Time settleIdle();
    void feedback();
    void stopFeedback();
    void startFeedback(int effect);
    bool touch(Ticket ticket);
    bool resolveClick();
    bool trackLeave();
    bool cursorHit() const;
    void setHand(bool active);
    void releaseCapture();
    bool hit(Point point) const;
    void hover(Point point, WPARAM buttons);
    void leaveHover(bool resume = false);
    void press(Point point);
    void move(Point point, bool finalSample = false);
    void release(Point point);
    void cancel();
    void show(Epoch epoch, View view);
    void dismiss();
    void command(Epoch epoch, Command code);
    HMENU menu() const;
    void beginMenu();
    bool endMenu(Epoch epoch, Ticket serial, unsigned choice);
    void popup(Point point, bool fromTray);
    void tray(bool enable);
    void quit();

public:
    App(Core& core, Assets& assets, bool testing, bool preview = false)
        : core_(core), assets_(assets), testing_(testing), preview_(preview), panel_(assets, testing, preview) {
        if (testing_) screen_ = {nullptr, {0, 0, 1000, 720}, {96}, {0, 0, 1000, 760}};
    }
    ~App();
    void start();
    void check() const;
    int run();
};

void checkPortable();
void selfTest(Core& core, Assets& assets, const fs::path& output);
void selfTestPack(Core& core, Assets& assets, const fs::path& output);
} // namespace pv
