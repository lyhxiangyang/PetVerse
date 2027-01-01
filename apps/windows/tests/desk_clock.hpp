#pragma once

#include "../src/desktop_bridge.hpp"
#include <cstring>

namespace pv::test {

// The scripted endpoint supplies receipts, never behavior. This unit test
// checks the transport and clocks independently of Rust scene selection.
struct DeskEndpoint {
    PvDesktopState receipt{};
    PvDesktopInput delivered{};
    unsigned submissions = 0, resets = 0;
    bool fail = false;
    int desktop(Epoch epoch, unsigned op, const PvDesktopInput* input,
                const WindowSnapshot* rows, PvDesktopState& output) {
        if (epoch != 12) return PV_STALE_EPOCH;
        if (op == PV_DESK_SAMPLE) {
            if (!input || !rows || rows->count() != 1) throw std::runtime_error("missing desk row");
            delivered = *input;
            ++submissions;
            if (fail) return PV_PACK_REJECTED;
        } else if (input || rows) throw std::runtime_error("unexpected desktop parameters");
        if (op == PV_DESK_RESET) ++resets;
        output = receipt;
        return PV_PACK_OK;
    }
};

inline void deskClock() {
    const auto check = [](bool value) {
        if (!value) throw std::runtime_error("desktop clock or binding");
    };
    DeskEndpoint endpoint;
    endpoint.receipt.flags = PV_DESK_ENABLED;
    DesktopBridge bridge;
    constexpr Awake start = 0xfffffff0ULL;
    bridge.bind(endpoint, 12, start);
    check(bridge.enabled() && !bridge.remaining(start) && !bridge.hidden());
    const DeskSpace desk{12, 2, {-3000,-1650,-1200,-450}, {144}};
    DeskBatch batch{};
    batch.survey = {desk, start, {{},false,false,false,true}, true};
    batch.windows.add(44, {-2250,-1500,100,-600}, desk.work, desk.scale);
    check(batch.windows.data()->left == -1500 && batch.windows.data()->top == -1000);
    endpoint.receipt.flags |= PV_DESK_HIDE;
    endpoint.receipt.next_ms = 150;
    check(bridge.submit(endpoint, start + 100, batch, desk, start + 100));
    PvDesktopInput expected{};
    expected.flags = PV_DESK_FRESH | PV_DESK_READY;
    expected.gate = PV_PRO_UNAVAILABLE;
    expected.age_ms = 100;
    expected.front = 44;
    check(!std::memcmp(&expected, &endpoint.delivered, sizeof(expected)));
    check(bridge.hidden() && bridge.remaining(start + 249) == 1 && !bridge.due(start + 249) &&
          bridge.due(start + 250) && !bridge.expired(start + 499) && bridge.expired(start + 500));
    check(!bridge.issue(endpoint, start + 100, PV_DESK_STATE) && bridge.expired(start + 500));
    check(!bridge.submit(endpoint, start + 101, batch, desk, start + 101) && !bridge.sampled());
    auto moved = desk;
    moved.scale.dpi = 120;
    check(!bridge.submit(endpoint, start, batch, moved, start));
    moved = desk;
    ++moved.monitor;
    check(!bridge.submit(endpoint, start, batch, moved, start));
    batch.survey.obstruction = true;
    check(!bridge.submit(endpoint, start, batch, desk, start));
    batch.survey.obstruction = false;
    batch.survey.clear = false;
    check(!bridge.submit(endpoint, start, batch, desk, start));
    check(endpoint.submissions == 1 && endpoint.resets == 5 && bridge.hidden());
    batch.survey.clear = true;
    endpoint.fail = true;
    check(!bridge.submit(endpoint, start, batch, desk, start) && endpoint.submissions == 2 &&
          endpoint.resets == 6 && bridge.hidden());
    endpoint.fail = false;
    endpoint.receipt.flags = PV_DESK_ENABLED;
    endpoint.receipt.next_ms = 0;
    check(bridge.submit(endpoint, start, batch, desk, start) && !bridge.hidden() &&
          !bridge.remaining(start) && !bridge.due(start + 500));

    // Isolate failure receipts that a real SQLite lock cannot manufacture.
    struct Receipt {
        PvDesktopState state{};
        Epoch bound = 12;
        bool ok = false;
        bool sync(Calendar, unsigned) const { return ok; }
        int desktop(Epoch epoch, unsigned op, const PvDesktopInput*, const WindowSnapshot*, PvDesktopState& out) {
            out = {};
            if (epoch != bound) return PV_STALE_EPOCH;
            if (op == PV_DESK_FORGET) return PV_LIFE_STORAGE;
            out = state;
            return PV_PACK_OK;
        }
    } storage;
    storage.state.flags = PV_DESK_ENABLED;
    storage.state.options = PV_DESK_DEFAULT | PV_DESK_MEMORY;
    storage.state.calm = 1;
    check(!bridge.issue(storage, start, PV_DESK_STATE));
    storage.state.flags |= PV_DESK_DIRTY;
    storage.state.calm = 0;
    check(bridge.issue(storage, start, PV_DESK_FORGET) == PV_LIFE_STORAGE && bridge.privacyPending());
    storage.state.flags = PV_DESK_ENABLED;
    check(!bridge.syncAndRead(storage, {}, 0, start) && bridge.privacyPending());
    storage.ok = true;
    storage.state.calm = 1;
    check(bridge.syncAndRead(storage, {}, 0, start) && bridge.privacyPending()); // readback disagrees
    ++storage.bound;
    check(!bridge.syncAndRead(storage, {}, 0, start) && !bridge.enabled() && bridge.privacyPending());
    bridge.bind(storage, storage.bound, start);
    check(bridge.enabled() && !bridge.privacyPending());

    struct Unreadable {
        PvDesktopState last{};
        int desktop(Epoch, unsigned op, const PvDesktopInput*, const WindowSnapshot*, PvDesktopState& out) {
            out = {};
            if (op == PV_DESK_ENABLE) { out = last; return PV_PACK_OK; }
            return op == PV_DESK_STATE ? PV_STALE_EPOCH : PV_LIFE_STORAGE;
        }
    } broken;
    const auto unread = [&](unsigned before, unsigned op, unsigned after, unsigned count, bool pending) {
        DesktopBridge view;
        broken.last.flags = PV_DESK_ENABLED;
        broken.last.options = before;
        broken.last.calm = count;
        view.bind(broken, 15, start);
        PvDesktopInput edit{};
        edit.arg = after;
        check(view.issue(broken, start, op, op == PV_DESK_SET ? &edit : nullptr) == PV_LIFE_STORAGE &&
              !view.enabled() && !view.state().flags && view.privacyPending() == pending);
        view.bind(broken, 16, start);
        check(view.enabled() && !view.privacyPending());
    };
    unread(63, PV_DESK_SET, 31, 0, true);
    unread(63, PV_DESK_SET, 15, 0, true);
    unread(31, PV_DESK_FORGET, 0, 1, true);
    unread(31, PV_DESK_FORGET, 0, 0, true); // -9 can mean an unseen anniversary
    unread(15, PV_DESK_FORGET, 0, 0, false);
    unread(31, PV_DESK_SET, 63, 0, false);
    unread(31, PV_DESK_SET, 31, 0, false);
    unread(15, PV_DESK_SET, 7, 0, false);
    unread(15, PV_DESK_EXPLORE, 0, 0, false);
}

} // namespace pv::test
