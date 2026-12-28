import AppKit
import SQLite3

extension SelfTest {
    /// Deliver the same notifications as the workspace observers. AppKit's
    /// real session and display state are never consulted by these hosts.
    func testLockedWake(in temp: URL, report: inout [String: Any]) throws {
        enum Scenario: String, CaseIterable {
            case wakeFirst, unlockFirst, deadline, late, longLock, lockOnly, shortSleep, rollback
            case darkUnlock, hidden, hideAfterWake, fullscreen, fullscreenOnUnlock, noDisplay
            case paused, reduced, sleepAgain, writeFailure
        }
        let lock = NSWorkspace.sessionDidResignActiveNotification
        let unlock = NSWorkspace.sessionDidBecomeActiveNotification
        let off = NSWorkspace.screensDidSleepNotification, on = NSWorkspace.screensDidWakeNotification
        let sleep = NSWorkspace.willSleepNotification, wake = NSWorkspace.didWakeNotification
        let locked = PV_HOST_LOCKED, asleep = PV_HOST_ASLEEP
        let hidden = PV_HOST_HIDDEN, full = PV_HOST_FULLSCREEN
        var greetings: [String: Bool] = [:]
        for scenario in Scenario.allCases {
            let clock = Clock()
            let file = try legacyFile(in: temp, seed: 4)
            var windows: [PvWindow] = []
            let app = try lifeHost(clock, storage: .file(file), coverage: { _ in windows })
            defer { app.stop() }
            let engine = app.engine
            let start = try require(engine.life, "锁屏前没有快照")
            let origin = engine.frame.rect
            func checkMask(_ mask: UInt32) throws {
                try expect(engine.hostFlags == mask && app.dormant == (mask != 0) &&
                           (mask == 0 || (app.nextWake == nil && engine.frame.next_ms == 0)),
                           "组合静默掩码或停表错误 \(scenario) \(mask)")
            }
            func signal(_ name: Notification.Name, _ mask: UInt32) throws {
                app.environmentChanged(Notification(name: name))
                try checkMask(mask)
            }
            let player = PvWindow(id: 1, rect: base.flip(base.displays[0].frame))
            var extra: UInt32 = 0
            switch scenario {
            case .paused: app.trigger(.pause)
            case .reduced: app.trigger(.reduceMotion)
            case .fullscreen:
                windows = [player]
                app.checkCoverage()
                extra = full
            case .hidden:
                try signal(NSApplication.didHideNotification, hidden)
                extra = hidden
            case .noDisplay:
                app.updateDisplays(Desktop(top: 0, displays: []))
                extra = hidden
            default: break
            }
            if scenario == .unlockFirst {
                try signal(sleep, asleep)
                try signal(off, asleep | hidden)
                try signal(lock, asleep | locked)
            } else {
                try signal(lock, locked | extra)
                try signal(off, locked | extra)
                if scenario != .lockOnly { try signal(sleep, asleep | locked | extra) }
            }
            let duration = scenario == .shortSleep ? 1_799_000 : scenario == .longLock ? 3_600_000 : 14_400_000
            clock.advance(duration)
            app.advanceFrame()
            try expect(engine.life?.energy == start.energy, "尚未唤醒就结算了精力")
            if scenario == .unlockFirst {
                try signal(on, asleep | locked)
                try signal(unlock, asleep)
                try signal(wake, 0)
            } else {
                var writer: OpaquePointer?
                defer { sqlite3_close(writer) }
                if scenario == .writeFailure {
                    try expect(sqlite3_open(file.path, &writer) == SQLITE_OK &&
                               sqlite3_exec(writer, "BEGIN IMMEDIATE", nil, nil, nil) == SQLITE_OK, "锁屏测试写锁失败")
                }
                if scenario != .lockOnly { try signal(wake, locked | extra) }
                if scenario == .writeFailure {
                    try expect(engine.savePending && sqlite3_exec(writer, "ROLLBACK", nil, nil, nil) == SQLITE_OK,
                               "锁屏唤醒写入失败后没有保留待存状态")
                }
                if scenario == .longLock {
                    try expect(engine.life?.energy == start.energy + 20, "没有立即结算实际睡眠")
                }
                if scenario != .darkUnlock { try signal(on, locked | extra) }
                if scenario == .deadline || scenario == .late {
                    clock.advance(20_000)
                    let samples = clock.samples
                    try signal(wake, locked)
                    try signal(lock, locked)
                    try signal(on, locked)
                    try expect(clock.samples == samples, "重复通知刷新了解锁期限")
                    clock.advance(scenario == .deadline ? 10_000 : 10_001)
                } else if scenario == .rollback {
                    clock.unixMS -= 1
                } else {
                    clock.advance(scenario == .longLock ? 14_400_000 : 3_000)
                }
                switch scenario {
                case .darkUnlock: extra = hidden
                case .hideAfterWake:
                    try signal(NSApplication.didHideNotification, locked | hidden)
                    try signal(NSApplication.didUnhideNotification, locked)
                case .fullscreenOnUnlock:
                    windows = [player]
                    extra = full
                case .sleepAgain:
                    try signal(sleep, asleep | locked)
                    clock.advance(500)
                    try signal(wake, locked)
                default: break
                }
                try signal(unlock, extra)
                switch scenario {
                case .darkUnlock: try signal(on, 0)
                case .hidden: try signal(NSApplication.didUnhideNotification, 0)
                case .noDisplay: app.updateDisplays(base)
                case .fullscreen, .fullscreenOnUnlock:
                    windows = []
                    app.checkCoverage()
                default: break
                }
            }
            try checkMask(0)
            let resumed = try require(engine.life, "解锁后没有快照")
            let shouldGreet = [.wakeFirst, .unlockFirst, .deadline].contains(scenario)
            try expect(!engine.savePending && (resumed.flags & PV_LIFE_REUNION_PENDING != 0) == shouldGreet &&
                       resumed.mood == start.mood && engine.frame.rect == origin, "解锁资格或恢复时钟错误 \(scenario)")
            if scenario == .lockOnly || scenario == .longLock {
                try expect(resumed.energy == start.energy + (scenario == .lockOnly ? 0 : 20), "误把锁屏等待算作睡眠")
            }
            if scenario == .paused { app.trigger(.resume) }
            if scenario == .reduced { app.trigger(.normalMotion) }
            clock.advance(749)
            app.advanceFrame()
            try signal(unlock, 0)
            try signal(wake, 0)
            try expect(engine.life?.flags == (shouldGreet ? PV_LIFE_REUNION_PENDING : 0), "解锁后提前重逢 \(scenario)")
            clock.advance(1)
            app.advanceFrame()
            let state = try require(engine.life, "解锁重逢后没有快照")
            let playing = state.flags & PV_LIFE_REUNION_ACTIVE != 0
            try expect(playing == shouldGreet && app.interaction == nil && engine.frame.rect == origin,
                       "解锁后重逢错误 \(scenario)")
            greetings[scenario.rawValue] = playing
            if playing {
                clock.advance(2_100)
                app.advanceFrame()
                try signal(unlock, 0)
                clock.advance(750)
                app.advanceFrame()
                try expect(engine.life?.flags == 0, "解锁后再次播放重逢")
            }
        }
        report["unlock_reunions"] = greetings
    }
}
