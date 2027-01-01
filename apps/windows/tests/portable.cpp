#include "../src/desktop.hpp"
#include "../src/journal_page.hpp"
#include "../src/echo_layout.hpp"
#include "../src/menu_state.hpp"
#include "../src/proactive.hpp"
#include "../src/sprite.hpp"
#include "../src/status.hpp"
#include "sample_clock.hpp"
#include "desk_space.hpp"
#include "desk_clock.hpp"
#include "desk_art.hpp"
#include "desk_dialog.hpp"
#include "ledge_clock.hpp"
#include "chain_clock.hpp"
#include "companion_clock.hpp"

#include <array>
#include <cstring>
#include <limits>
#include <stdexcept>
#include <vector>

namespace pv {

void checkPortable() {
    test::deskSpace();
    test::deskClock();
    test::deskArt();
    test::deskDialog();
    test::sampleClock();
    test::ledgeClock();
    test::chainClock();
    test::companionClock();
    test::rejectDuplicateBeats();
    const auto check = [](bool ok, const char* reason) {
        if (!ok) throw std::runtime_error(reason);
    };
    {
        for (int code = 80; code <= 83; ++code)
            check(!journalCommand(static_cast<Command>(code)) &&
                  !managementCommand(static_cast<unsigned>(code), false), "retired journal command");
        for (unsigned saved = 0; saved <= PV_DESK_DEFAULT; ++saved) {
            PvDesktopState state{};
            state.flags = PV_DESK_ENABLED;
            state.options = saved;
            const auto allows = [&](JournalPage page, Command code, bool confirm = false) {
                return journalAllows(page, code, state, confirm);
            };
            constexpr auto shelf = JournalPage::Collection, off = JournalPage::Consent, on = JournalPage::Memory;
            check(journalPage(false, state) == shelf && journalPage(true, state) == off &&
                  allows(shelf, Command::MemoryPage) && allows(off, Command::Remember) &&
                  allows(off, Command::CollectionPage) && !allows(shelf, Command::Remember) &&
                  allows(shelf, Command::Explore) == !!(saved & PV_DESK_TRIPS), "journal first use");
            for (auto code : {Command::Share, Command::Playful, Command::Calm, Command::Automatic, Command::Forget})
                check(!allows(shelf,code) && !allows(off,code) && !allows(on,code), "stale memory callback");
            check(journalOptions(saved, Command::Share) == saved, "combined grant");
            state.options = journalOptions(saved, Command::Remember);
            check(state.options == (saved | PV_DESK_MEMORY) && journalPage(true, state) == on &&
                  !allows(shelf, Command::Share) && allows(on, Command::Share) &&
                  allows(on, Command::Automatic,true) && !allows(on, Command::Playful,true), "grant or clear");
            state.options = journalOptions(state.options, Command::Share);
            state.flags |= PV_DESK_DIRTY;
            check(allows(on, Command::Share) && allows(on, Command::Remember) && allows(on, Command::Forget) &&
                  !allows(on, Command::Calm) && !allows(shelf, Command::Explore), "busy privacy controls");
            state.options = journalOptions(state.options, Command::Remember);
            check(state.options == saved && journalPage(true,state) == off && !allows(off,Command::Remember) &&
                  !allows(on, Command::Forget,true) && allows(off, Command::CollectionPage), "collapse on revoke");
            state.flags = PV_DESK_ENABLED | PV_DESK_PENDING;
            check(!allows(shelf,Command::Explore) && allows(off,Command::Remember), "pending trip");
        }
    }
    {
        Awake last = 0xfffffff0ULL;
        check(keyboardLifetime == 12000 && keyboardCurrent(last, last + 11999) &&
              !keyboardCurrent(last, last + 12000) && !keyboardCurrent(last, last - 1),
              "keyboard session clock");
        for (const auto code : {Command::Open, Command::Pat, Command::Accept, Command::Walk,
                Command::Run, Command::Sit, Command::Stand, Command::Blow, Command::Echo,
                Command::JumpLeft, Command::JumpRight, Command::Keyboard, Command::Save})
            check(!managementCommand(id(code), false) && !managementCommand(id(code), true),
                  "interaction allowed through management");
        check(managementCommand(id(Command::Help), false) && !managementCommand(performanceBase, true) &&
              !managementCommand(companionBase, false) && managementCommand(companionBase, true),
              "management scope");
        check(!consumeAwake(last, 0x100000080ULL, false) &&
              consumeAwake(last, 0x100000100ULL, true) == 128 &&
              !consumeAwake(last, 0xfffffff0ULL, true) &&
              !consumeAwake(last, 0x100000100ULL, true) &&
              consumeAwake(last, 0x100000808ULL, true) == 1800,
              "awake time freeze, wrap, backward, duplicate or delayed input");
        DrumSpace space;
        check(space.down(true, false, false) && !space.down(true, false, true) &&
              !space.down(true, false, false), "repeated space submitted a beat");
        space.up();
        check(!space.down(true, true, false), "modified space submitted a beat");
        space.up();
        check(!space.down(false, false, false), "unfocused space submitted a beat");
        space.up();
        check(!space.down(true, false, true), "space held before focus submitted a beat");
        space.up();
        check(space.down(true, false, false), "space release did not re-arm");
        const Area bounds{-1590, -895, -10, -30};
        for (const unsigned dpi : {96u, 120u, 144u, 192u}) {
            const Scale k{dpi};
            const int w = k.pixels(drumWidth), h = k.pixels(drumHeight);
            for (const int size : {96, 104}) {
                const int side = k.pixels(size);
                for (const int x : {bounds.left, -700, bounds.right - side}) {
                    for (const int y : {bounds.top, -536, bounds.bottom - side}) {
                        const auto point = drumPosition(bounds, k, {x, y}, side);
                        check(point && point->x >= bounds.left && point->x + w <= bounds.right &&
                              point->y >= bounds.top && point->y + h <= bounds.bottom &&
                              (point->x + w <= x || point->x >= x + side ||
                               point->y + h <= y || point->y >= y + side), "drum obscures pet or overflows");
                    }
                }
            }
        }
        check(!drumPosition({0, 0, 350, 310}, {96}, {127, 100}, 96) &&
              !drumPosition({0, 0, 220, 720}, {96}, {0, 0}, 96), "invalid drum placement");
    }
    const Area desktop{-2400, -1080, -480, 0};
    {
        Frame idle;
        idle.event = PV_EVT_POSE_BASE;
        idle.flags = PV_FLAG_CAN_SIT | PV_FLAG_IDLE;
        check(!showSit(idle), "unnecessary base pose command");
        idle.event = PV_EVT_POSE_REST;
        check(showSit(idle), "no return from a resting pose");
        idle.event = PV_EVT_POSE_BASE;
        idle.flags |= PV_FLAG_CAN_STAND;
        check(showSit(idle), "changed standing-capable menu");
        idle.flags = PV_FLAG_CAN_SIT;
        check(showSit(idle), "no return from a performance");
        idle.flags = PV_FLAG_AIRBORNE;
        check(!showSit(idle), "airborne menu gained sit");
        idle.adopted = 1;
        idle.stamp = 0x100000005ULL;
        idle.flags = PV_FLAG_TAPPABLE | PV_FLAG_CAN_PAT;
        const MenuTouch pat(idle, 1, true);
        check(pat.matches(id(Command::Pat), idle, 1) && !pat.matches(id(Command::Accept), idle, 1) &&
              !pat.matches(id(Command::Pat), idle, 2) && !MenuTouch(idle, 1, false).intent,
              "wrong or hidden contact item");
        idle.flags = PV_FLAG_TAPPABLE | PV_FLAG_CAN_ACCEPT;
        const MenuTouch highFive(idle, 1, true);
        check(!pat.matches(id(Command::Pat), idle, 1) && highFive.matches(id(Command::Accept), idle, 1) &&
              !highFive.matches(id(Command::Pat), idle, 1), "pat upgraded to a high five");
        idle.stamp = 5;
        check(!highFive.matches(id(Command::Accept), idle, 1), "stamp truncated to 32 bits");
        idle.stamp = 0;
        check(!MenuTouch(idle, 1, true).intent, "zero stamp accepted");
    }
    PreferenceNotices failures;
    for (const auto code : {Command::Pause, Command::Resume, Command::Small, Command::Large,
                            Command::Reduce, Command::Normal}) {
        failures.record(code, PV_STORE_BUSY);
        failures.record(Command::Walk, PV_PACK_OK);
        check(std::wstring(failures.message()) == L"档案正忙，偏好未保存，请稍后重试", "busy preference");
        failures.record(code, PV_STALE_EPOCH);
        check(std::wstring(failures.message()) == L"档案已更改，偏好未保存，请重启应用", "stale preference");
        failures.record(code, PV_PACK_OK);
        check(!failures.message(), "preference warning survived retry");
    }
    check(!nameError(PV_PACK_OK) && std::wstring(nameError(PV_STORE_BUSY)) == L"档案正忙，未保存，请稍后重试" &&
          std::wstring(nameError(PV_STALE_EPOCH)) == L"档案已更改，未保存，请重启应用", "rename warning");
    PvProactiveState pendingSave{};
    check(!speechPending(pendingSave), "false write warning");
    pendingSave.flags = PV_PRO_DIRTY;
    check(std::wstring(speechPending(pendingSave)) == L"记录待保存，暂不主动说话", "wrong record warning");
    pendingSave.saved_options = PV_PRO_ON;
    check(std::wstring(speechPending(pendingSave)) == L"本次已停，设置待保存", "wrong settings warning");
    check(idleBand(20000, 1) == PV_PRO_ACTIVE && idleBand(20000, 0) == PV_PRO_PAUSE &&
          idleBand(90000, 0) == PV_PRO_PAUSE && idleBand(90001, 0) == PV_PRO_AWAY &&
          idleBand(101, 102) == PV_PRO_BAD_SAMPLE && idleBand(20, 20u - 20000u) == PV_PRO_PAUSE,
          "idle permission thresholds, invalid clock or tick wrap");
    for (unsigned flags = 0; flags < 8; ++flags) {
        for (unsigned options = 0; options < 16; ++options) {
            PvProactiveState pro{};
            pro.flags = flags;
            pro.options = options;
            for (unsigned op = PV_PRO_ENV; op <= PV_PRO_CANCEL; ++op)
                for (unsigned gate = PV_PRO_UNKNOWN; gate <= PV_PRO_UNAVAILABLE; ++gate)
                    check(needsIdle(pro, op, gate) == ((options == 3 || options == 7) &&
                          flags == 5 && (op == 2 || op == 3) && gate >= 2),
                          "idle read outside a viable, authorized poll / verify");
        }
    }
    for (const auto dpi : {96u, 144u, 192u}) {
        const Scale unit{dpi};
        for (const auto size : {96, 104}) {
            const int side = unit.pixels(size);
            for (const bool preview : {true, false}) for (const bool asking : {true, false}) {
                const auto above = promptLayout(desktop, unit, {desktop.right - side, -side}, side, preview, asking);
                const auto below = promptLayout(desktop, unit, {desktop.left, desktop.top}, side, preview, asking);
                check(above && below && !above->place.below && below->place.below &&
                      above->place.origin.y + unit.pixels(above->height()) == -side &&
                      above->place.origin.x + unit.pixels(above->width) == desktop.right &&
                      below->place.origin.y == desktop.top + side && below->place.origin.x == desktop.left &&
                      below->physical(PromptLayout::body).top == unit.pixels(66) &&
                      above->place.tailX == unit.pixels(above->width) - side / 2 &&
                      below->place.tailX == side / 2, "speech anchor crossed monitors");
            }
        }
    }
    check(!promptLayout({0, 0, 319, 500}, {96}, {0, 0}, 96, false, false) &&
          !promptLayout({0, 0, 640, 551}, {192}, {0, 0}, 192, false, true) &&
          !promptLayout({0, 0, 500, 300}, {96}, {0, 110}, 96, false, false),
          "speech overlapped pet or escaped a small display");
    PvLifeSnapshot life{};
    check(statusLine(life).empty(), "made up status before adoption");
    life.days = 1;
    life.activity = 35;
    life.mood = 74;
    check(statusLine(life) == L"相伴第 1 天 · 慢性子 · 悠闲自在", "calm status");
    life.activity = 36;
    life.mood = 75;
    check(statusLine(life) == L"相伴第 1 天 · 温和 · 心情很好", "mood threshold");
    life.curiosity = 60;
    life.mind = PV_MIND_PLAYFUL;
    check(statusLine(life) == L"相伴第 1 天 · 爱观察 · 玩兴正浓", "curiosity threshold");
    life.days = 4000000;
    life.activity = 65;
    life.calm_habit = 3;
    check(statusLine(life) == L"相伴第 4000000 天 · 爱热闹 · 喜欢被摸摸", "long status");
    life.play_habit = 4;
    check(statusLine(life) == L"相伴第 4000000 天 · 爱热闹 · 最近爱击掌", "preferred high five");
    life.mind = PV_MIND_RESTING;
    check(statusLine(life) == L"相伴第 4000000 天 · 爱热闹 · 想打个盹", "rest priority");
    check(Foreground{desktop, true}.fullscreen(desktop), "borderless full monitor");
    check(!Foreground{desktop, false}.fullscreen(desktop) &&
          !Foreground{desktop, true, true}.fullscreen(desktop) &&
          !Foreground{desktop, true, false, true}.fullscreen(desktop) &&
          !Foreground{desktop, true}.fullscreen({}) &&
          !Foreground{{-2400, -1080, -480, -1}, true}.fullscreen(desktop) &&
          !Foreground{{-2400, -1080, -480, -40}, true}.fullscreen(desktop),
          "other monitor, caption, maximize, auto-hide taskbar or work area hid pet");
    Visibility state;
    state.asleep = state.locked = state.displayOff = state.fullscreen = true;
    check(state.mask() == (PV_HOST_ASLEEP | PV_HOST_LOCKED | PV_HOST_FULLSCREEN), "sleep lock mask");
    state.noScreen = true;
    check(state.mask() == (PV_HOST_ASLEEP | PV_HOST_LOCKED | PV_HOST_FULLSCREEN | PV_HOST_HIDDEN),
          "missing screen lost while locked");
    state.noScreen = false;
    state.asleep = false;
    check(state.sleeping() && state.mask() == (PV_HOST_LOCKED | PV_HOST_FULLSCREEN),
          "resume cleared lock");
    state.locked = false;
    check(state.sleeping() && state.mask() == (PV_HOST_HIDDEN | PV_HOST_FULLSCREEN),
          "unlock cleared display power");
    state.displayOff = false;
    check(state.hidden() && !state.sleeping(), "display wake cleared fullscreen");
    state.fullscreen = false;
    check(!state.hidden(), "missed final resume");
    WindowSnapshot list;
    check(!list.count() && !list.data(), "empty desktop clears support");
    for (const Area bad : {Area{1, -300, 50, 0}, Area{-800, -1079, -800, 100},
                           Area{-800, 0, -700, 30}, Area{-800, -1500, -600, -1080}}) {
        list.add(1, bad, desktop, {144});
    }
    list.add(0, desktop, desktop, {144});
    check(!list.count(), "invalid or out-of-monitor window");
    constexpr std::uint64_t front = 0x1020304050607080ULL;
    list.add(front, {-2700, -900, -1200, 300}, desktop, {144});
    list.add(2, {-1800, -780, 300, -45}, desktop, {144});
    check(list.count() == 2 && list.data()[0].id == front && list.data()[1].id == 2 &&
              list.data()[0].left == -1800 && list.data()[0].top == -600 &&
              list.data()[1].right == 200 && list.data()[0].bottom == 200,
          "unclipped front-to-back geometry at 150 percent");
    for (unsigned i = 3; i <= 300; ++i) list.add(i, desktop, desktop, {96});
    check(list.full() && list.count() == 256 && list.data()[255].id == 256, "front 256 windows");

    check(!list.reliable(), "truncated enumeration was trusted");
    WindowSnapshot duplicate;
    duplicate.add(1, desktop, desktop, {144});
    duplicate.add(1, desktop, desktop, {144});
    check(!duplicate.reliable() && duplicate.count() == 1, "duplicate id was trusted");
    duplicate = {};
    check(duplicate.reliable(), "complete empty list");
    duplicate.fail();
    check(!duplicate.reliable() && !duplicate.count(), "unknown occlusion reported as empty");

    WindowWatch watch;
    const Time epoch = 0xffffff90U;
    check(!watch.delay(epoch, 0, false, false) && watch.due(epoch, true, false),
          "idle and first flight");
    watch.sampled(epoch);
    for (Time t = 0; t < 96; t += 16)
        check(!watch.due(epoch + t, true, false), "enumerated at frame rate");
    check(watch.due(epoch + 96, true, false), "glide refresh");
    check(watch.delay(epoch, 0, true, false) == 200 && watch.delay(epoch, 42, true, false) == 42 &&
              watch.delay(epoch + 150, 250, true, false) == 50 &&
              !watch.due(epoch + 199, false, true) && watch.due(epoch + 200, false, true),
          "support deadline, animation and clock wrap");
    struct Session {
        Frame frame{};
        std::uint64_t ledge = 81;
        std::uint64_t support() const { return ledge; }
        Frame step(Time) const { return frame; }
    } fake;
    fake.frame.adopted = 1;
    fake.frame.flags = PV_FLAG_IDLE;
    fake.frame.action = 65536;
    int scans = 0;
    const auto refresh = [&] { ++scans; };
    watch.advance(fake, false, epoch, 0, refresh);
    fake.frame.flags = PV_FLAG_AIRBORNE;
    fake.ledge = 0;
    watch.advance(fake, true, epoch + 90, 90, refresh);
    check(!scans && watch.delay(epoch + 90, 42, false, true) == 6, "lost flight clock");
    watch.invalidate();
    watch.advance(fake, true, epoch + 91, 1, refresh);
    check(scans == 1, "closing the menu disabled midair scans");
    fake.frame.flags = PV_FLAG_IDLE;
    watch.advance(fake, true, epoch + 92, 1, refresh);
    check(!watch.due(epoch + 5000, false, false) && watch.due(epoch + 20, false, true),
          "screen change or floor scan");
    Frame resting;
    resting.next_ms = 250;
    resting.size = 96;
    resting.x = -800;
    resting.y = -360;
    resting.clip = 2;
    resting.physical = 0;
    Deadline animation;
    animation.frame(epoch, {}, resting);
    animation.frame(epoch + 180, resting, resting);
    check(animation.remaining(epoch + 180) == 70, "intermediate wake postponed idle frame");
    Frame pending = resting;
    pending.flags = PV_FLAG_HOVER_PENDING;
    pending.next_ms = 200;
    animation.frame(epoch + 190, resting, pending);
    check(animation.remaining(epoch + 190) == 60, "hover postponed earlier frame");
    animation.frame(epoch, {}, resting);
    animation.frame(epoch, resting, pending);
    check(animation.remaining(epoch) == 200, "hover gate did not shorten animation deadline");
    Frame turning = resting;
    turning.physical = 7;
    turning.next_ms = 42;
    animation.frame(epoch, resting, turning);
    animation.frame(epoch + 20, turning, turning);
    check(animation.remaining(epoch + 20) == 22, "intermediate wake postponed transition");
    auto reflected = turning;
    reflected.facing_left = 1;
    animation.frame(epoch + 32, turning, reflected);
    check(animation.remaining(epoch + 32) == 42, "missed a change in display direction");
    auto quiet = resting;
    quiet.next_ms = 0;
    animation.frame(epoch + 33, reflected, quiet);
    check(!animation.active(), "stale transition timer");
    watch.sampled(epoch);
    check(watch.delay(epoch + 180, earlier(70, 60), true, false) == 20 &&
              watch.delay(epoch + 180, earlier(70, 60), false, false) == 60 &&
              earlier(0, 180) == 180 && !earlier(0, 0), "independent desktop deadlines");

    for (const Scale scale : {Scale{96}, Scale{120}, Scale{144}, Scale{192}, Scale{240}}) {
        for (int pixel = -3840; pixel <= 3840; ++pixel) {
            check(scale.pixels(scale.points(pixel)) == pixel, "negative monitor conversion");
        }
        const Area work{-2560, -1400, 0, 0};
        const int side = scale.pixels(104), width = scale.pixels(bubbleWidth), height = scale.pixels(bubbleHeight);
        for (int x : {work.left, -1500, -side}) {
            for (int y : {work.top, -760, -side}) {
                const auto bubble = placeBubble(work, {x, y}, side, width, height, scale.pixels(bubbleMargin));
                check(bubble.origin.x >= work.left && bubble.origin.x + width <= work.right &&
                          bubble.origin.y >= work.top && bubble.origin.y + height <= work.bottom &&
                          bubble.origin.x + bubble.tailX == x + side / 2,
                      "bubble work area");
                check(bubble.below ? bubble.origin.y >= y + side : bubble.origin.y + height <= y,
                      "bubble overlap");
            }
        }
    }

    Hover hover;
    hover.ignore({-10, 30});
    check(!hover.enter({-10, 30}) && !hover.leave(), "walked under stationary pointer");
    check(hover.enter({-11, 30}) && !hover.enter({-12, 33}) && hover.inside(), "single hover");
    check(hover.leave() && !hover.leave() && hover.enter({-12, 33}), "hover leave and reentry");

    Gesture gesture;
    for (auto ms : {250U, 500U, 900U, 2000U}) {
        const Limits limits{ms, 3, 3, 6, 6};
        for (Time i = 0; i < 20; ++i) {
            const Time t = 0xffffff00U + i * 7000;
            check(!gesture.down({10, 20}, t, limits, 123), "down fired a pat");
            check(!gesture.move({14, 19}), "jitter dragged");
            check(gesture.up() == Release::Pending && !gesture.flush(t + ms), "early pat");
            check(!gesture.down({11, 20}, t + ms, limits, 123), "second press fired a pat");
            check(gesture.up() == Release::Chat && !gesture.flush(t + ms + 10), "double click");
            gesture.down({12, 15}, t + ms + 30, limits, 123);
            gesture.up();
            check(gesture.flush(t + 2 * ms + 31) && !gesture.flush(t + 2 * ms + 32), "single click");
            gesture.down({12, 15}, t + 2 * ms + 40, limits, 123);
            gesture.up();
            gesture.down({12, 15}, t + 2 * ms + 90, limits, 123);
            check(gesture.move({-15, 90}) && gesture.up() == Release::Drop &&
                      gesture.up() == Release::None && !gesture.waiting(),
                  "drag/double-click exclusion");
            gesture.down({-20, 80}, t + 2 * ms + 120, limits, 456);
            gesture.up();
            check(gesture.down({-30, 80}, t + 2 * ms + 150, limits, 789) == 456,
                  "separate tap distance");
            gesture.up();
            check(gesture.down({-30, 80}, t + 3 * ms + 151, limits, 321) == 789,
                  "late second press lost first zone");
            gesture.up();
            check(gesture.flush(t + 4 * ms + 152) == 321, "second zone overwritten");
            gesture.down({10, 20}, t + 4 * ms + 160, limits, 654);
            check(gesture.cancel() == 654 && !gesture.ticket(), "lost outstanding ticket");
            check(!gesture.held() && !gesture.waiting(), "capture loss");
        }
    }

    Velocity speed;
    const auto close = [](double actual, double expected) { return std::abs(actual - expected) < 1e-7; };
    const auto stopped = [&] { return speed.release().x == 0 && speed.release().y == 0; };
    for (int sign : {-1, 1}) {
        speed.reset(5, {100, 0});
        speed.add(80, {100 + sign * 5.0, 0});
        check(std::abs(speed.release().x - sign * 5000.0 / 75) < .001 && speed.release().y == 0,
              "slow drop raw speed");
        speed.add(210, {});
        speed.add(240, {sign * 15.0, -sign * 18.0});
        speed.add(260, {sign * 25.0, -sign * 30.0});
        check(close(speed.release().x, sign * 500) && close(speed.release().y, -sign * 600), "fast throw");
        speed.add(310, {sign * 25.0, -sign * 30.0});
        check(stopped(), "stopped throw");
        speed.add(500, {sign * 100.0, 100});
        speed.add(500, {sign * 200.0, 200});
        check(stopped(), "duplicate sample clock");
        speed.add(507, {sign * 210.0, 210});
        check(stopped(), "undersampled throw");
        speed.reset(600, {});
        speed.add(700, {0, sign * 34.0});
        check(speed.release().x == 0 && close(speed.release().y, sign * 340), "vertical velocity");
        speed.add(699, {300, 300});
        check(stopped(), "reversed sample clock");
    }
    const Scale scale{144};
    speed.reset(0xffffffe0U, {scale.points(-150), scale.points(-90)});
    speed.add(0x12U, {scale.points(-102), scale.points(-138)});
    check(close(speed.release().x, 640) && close(speed.release().y, -640), "DPI and clock wrap");
    speed.add(0x22U, {0, std::numeric_limits<double>::infinity()});
    check(stopped(), "non-finite sample");

    speed.reset(0, {});
    speed.add(40, {40, 0});
    speed.add(60, {80, 0});
    check(close(speed.release().x, 68 / .048), "48 ms interpolation at x=12");
    for (const auto target : {Vector{240, -115}, Vector{1800, -300}}) {
        speed.reset(0, {});
        speed.add(20, {target.x * .020, target.y * .020});
        check(close(speed.release().x, target.x) && close(speed.release().y, target.y),
              "short 20 ms flick or shallow release angle");
    }
    speed.reset(0, {});
    speed.add(8, {.3, -.3});
    check(stopped(), "subpixel jitter");
    speed.add(8, {.5, 0});
    check(close(speed.release().x, 62.5), "timestamp merge at noise threshold");
    speed.add(109, {150, 90});
    check(stopped(), "forgot to drop stale motion");
    for (const int sign : {-1, 1}) {
        speed.reset(0, {});
        speed.add(52, {sign * 100., -sign * 52.});
        speed.add(100, {sign * 106., -sign * 55.});
        const auto slow = speed.release();
        speed.reset(0, {});
        speed.add(52, {sign * 6., -sign * 3.});
        speed.add(100, {sign * 106., -sign * 55.});
        const auto fast = speed.release();
        check(close(slow.x, sign * 125) && close(slow.y, -sign * 62.5) &&
                  std::abs(fast.x) > std::abs(slow.x) * 10 && std::abs(fast.y) > 1000,
              "release ignored acceleration or clipped velocity");
        speed.reset(0, {});
        speed.add(40, {sign * 100., -sign * 60.});
        speed.add(88, {sign * 52., -sign * 36.});
        check(close(speed.release().x, -sign * 1000) && close(speed.release().y, sign * 500),
              "turnaround kept earlier direction");
    }
    for (const auto rate : {640., 800., 1100., 2100.}) {
        for (const Time period : {1U, 4U, 8U, 16U, 20U, 33U, 50U, 70U, 100U}) {
            speed.reset(epoch, {-765, -350});
            for (Time t = period; t < 205; t += period)
                speed.add(epoch + t, {-765 + rate * t / 1000, -350 - rate * t / 1000});
            speed.add(epoch + 205, {-765 + rate * .205, -350 - rate * .205});
            check(close(speed.release().x, rate) && close(speed.release().y, -rate),
                  "frequency-dependent velocity or missing interpolation endpoint");
        }
    }

    auto pose = resting;
    pose.adopted = 1;
    pose.clip = 0;
    pose.action = 1;
    pose.stamp = 0xfedcba9876543210ULL;
    pose.event = PV_EVT_POSE_BASE;
    pose.next_ms = 42;
    pose.flags = PV_FLAG_TRANSITION;
    PvPackInfo info{};
    info.clip_count = 1;
    info.logical_count = 3;
    info.physical_count = 2;
    check(pose.valid(info), "valid dynamic clip");
    const auto shown = pose.displayed();
    check(!shown.reserved && shown.input_stamp == pose.stamp && shown.event == pose.event &&
          Frame(shown).displayed().input_stamp == shown.input_stamp, "truncated v2 stamp");
    pose.reserved = 1;
    check(!pose.valid(info), "unknown frame extension");
    pose.reserved = 0;
    pose.stamp = 0;
    check(!pose.valid(info), "zero stamp");
    pose.stamp = shown.input_stamp;
    pose.physical = 2;
    check(!pose.valid(info), "physical bounds");
    pose.physical = 1;
    pose.reduced = 1;
    check(!pose.valid(info), "reduced transition");
    pose.reduced = 0;
    pose.next_ms = 0;
    check(!pose.valid(info), "transition without deadline");
    pose.next_ms = 41;
    pose.facing_left = 2;
    check(!pose.valid(info), "invalid display direction");
    pose.facing_left = 0;
    pose.clip = 1;
    check(!pose.valid(info), "clip bounds");
    pose.clip = 0;
    pose.zoneSet = 2;
    check(!pose.valid(info), "invalid zone");
    for (const int cell : {16, 127, 128, 256, 512}) {
        Atlas atlas;
        constexpr int columns = 3;
        constexpr int rows = 2;
        info.columns = columns;
        info.rows = rows;
        info.physical_count = columns * rows;
        info.cell = static_cast<unsigned>(cell);
        std::vector<Pixel> pixels(columns * rows * cell * cell);
        for (int y = 0; y < cell; ++y) {
            auto* line = pixels.data() + ((cell + y) * columns + 2) * cell;
            std::fill_n(line + cell / 2, cell - cell / 2, Pixel{9, 17, 110, 110});
        }
        pixels[0] = Pixel{7, 0, 0, 255};
        const auto used = [](unsigned tile) { return tile == 0 || tile == 5; };
        atlas.decode(pixels.data(), columns * cell, info, used);
        check(atlas[0].pixels.front().b == 7 && atlas[5].pixels.front().r == 110 &&
                  atlas.bytes() < pixels.size() * sizeof(Pixel), "physical crop or strip trimming");
        for (const auto invalid : {1U, 6U, UINT32_MAX}) {
            Pixel out[64]{};
            bool rejected = false;
            try { rasterize(atlas, invalid, out, 8, false, false); }
            catch (const std::exception&) { rejected = true; }
            check(rejected, "unused or invalid tile was read");
        }
        for (const int size : {96, 104, 120, 144, 156, 191, 208, 312}) {
            std::vector<Pixel> right(size * size), left(size * size);
            rasterize(atlas, 5, right.data(), size, false, false);
            rasterize(atlas, 5, left.data(), size, true, false);
            for (int y = 0; y < size; ++y) {
                for (int x = 0; x < size; ++x) {
                    const auto& pixel = right[y * size + x];
                    const auto& mirrored = left[y * size + size - 1 - x];
                    check(pixel.premultiplied() && pixel.a <= 110 &&
                              std::memcmp(&pixel, &mirrored, sizeof(Pixel)) == 0,
                          "premultiplication, cell clipping or mirror");
                }
            }
            check(!hasInk(right.data(), size, 0, 0) && hasInk(right.data(), size, size - 1, size - 1) &&
                      !hasInk(right.data(), size, size, -1), "transparent hit");
            rasterize(atlas, 5, left.data(), size, false, true);
            check(!hasInk(left.data(), size, size - 1, 0) && hasInk(left.data(), size, size - 1, size - 1),
                  "press keeps feet anchored");
        }
        bool rejected = false;
        try { atlas.decode(pixels.data(), columns * cell, info, [](unsigned) { return true; }); }
        catch (const std::runtime_error&) { rejected = true; }
        check(rejected, "accepted invisible referenced tile");
    }
}

} // namespace pv

#ifdef PV_PORTABLE_TEST
#include "blow_clock.hpp"
int main() { pv::checkPortable(); pv::test::blowClock(); }
#endif
