import AppKit

extension SelfTest {
    func companionInterruptChecks(_ temp: URL) throws {
        let interruptions = [
            "capture", "menu", "chat", "identity", "help", "backing", "display", "off", "space",
            "hidden", "lock", "sleep", "screen", "occluded", "pause", "reduce", "size", "recover",
            "unknown", "blocked", "unreliable", "cover", "quit"
        ]
        for (index, reason) in interruptions.enumerated() {
            let seed = index % 2 == 0 ? 4 : 15
            try groundRound(temp, seed) { f in
                if seed == 4 { try f.offer() } else { try f.listen() }
                try f.mouse(.leftMouseDown, after: 20)
                if seed == 4 && index % 4 == 0 { try f.mouse(.leftMouseUp, after: 20) }
                let ticket = try require(f.app.companion.press?.ticket, "中断反例没有有效票")
                let before = f.state
                let visible = f.app.pet.displayed
                let old = f.scene.currentTimers
                try f.interrupt(reason)
                try f.check(!f.state.active && f.app.companion.press == nil && f.app.pet.cue == nil &&
                            f.app.gesture.pendingTouch == nil && !f.app.gesture.isDown && !f.app.pet.pressed &&
                            f.engine.commit(ticket) < 0 && f.engine.life?.reward_left_ms == 0,
                            "真中断没清临时票或奖励 \(reason)")
                try f.check(f.engine.companion(PV_COMPANION_CANCEL, token: before.token) == nil &&
                            f.engine.companion(PV_COMPANION_PRESS, token: before.token, arg: seed == 4 ? 500 : 0,
                                               frame: visible, u: 0.45, v: 0.72) == nil, "过期画面或令牌仍可提交")
                old.filter { !$0.isValid }.forEach { $0.fire() }
                try f.mouse(.leftMouseUp, after: 50)
                try f.check(f.app.gesture.deadline == nil && f.app.pet.cue == nil &&
                            f.app.interaction == nil && !f.state.active && f.engine.life?.reward_left_ms == 0,
                            "中断后的旧回调恢复了玩法 \(reason)")
                print("interrupt \(reason) from=\(before.phase) after=\(f.phase) down=\(f.app.gesture.isDown) reward=0")
            }
        }
        for demoTime in [20,500,1119] {
            for hard in [false, true] {
                try groundRound(temp, 15) { f in
                    try f.first(PV_COMPANION_PHASE_RHYTHM_DEMO)
                    try f.run(demoTime)
                    try f.mouse(.mouseMoved, f.body())
                    try f.check(f.phase == PV_COMPANION_PHASE_RHYTHM_DEMO && f.app.hoverPoint == nil,
                                "示范进入时被悬停打断")
                    if hard { f.app.interruptInput() } else { try f.ordinaryTap() }
                    try f.check(!f.state.active && f.app.pet.cue == nil, "示范被操作后仍继续")
                }
            }
        }
        for phase in [PV_COMPANION_PHASE_BUBBLE_LIFT, PV_COMPANION_PHASE_BUBBLE_POP, PV_COMPANION_PHASE_RHYTHM_REPLY] {
            try groundRound(temp, phase == PV_COMPANION_PHASE_RHYTHM_REPLY ? 15 : 4) { f in
                if f.seed == 4 {
                    try f.offer()
                    if phase == PV_COMPANION_PHASE_BUBBLE_LIFT { try f.join(hold: 30, debt: 10, final: false) }
                    else { try f.run(4000) }
                } else {
                    try f.listen()
                    for _ in 0..<3 { try f.beat(after: 250, hold: 40) }
                    try f.run(300)
                }
                let habit = f.engine.life?.play_habit
                try f.mouse(.mouseMoved, f.body())
                try f.run(12)
                try f.check(f.phase == phase && f.app.hoverPoint == nil && f.app.pet.cue == nil,
                            "移入打断了回演或收势")
                try f.ordinaryTap()
                try f.check(f.engine.life?.play_habit == habit, "中途抚摸重复奖励")
            }
        }
        for manual in ["echo", "blow"] {
            try groundRound(temp, 4) { f in
                try f.offer()
                if manual == "echo" { f.app.echo.open(origin: f.engine.epoch) }
                else { f.app.bubble.open(origin: f.engine.epoch) }
                try f.check((manual == "echo" ? f.app.echo.panel != nil : f.app.bubble.panel != nil) &&
                            f.app.pet.cue == nil && !f.state.active && f.engine.life?.reward_left_ms == 0,
                            "手动面板与自玩冲突 \(manual)")
            }
        }
        try companionPersistence(temp)
    }

    private func companionPersistence(_ temp: URL) throws {
        for elapsed in [0,4999,5000] {
            try groundRound(temp, 4) { f in
                try f.offer()
                try f.join(hold: 20, debt: 20, final: false)
                try f.run(elapsed)
                let saved = try require(f.engine.life, "缺少即时生活快照")
                try f.check(saved.play_habit == 13 && saved.reward_left_ms == UInt32(5000-elapsed), "五秒奖励计时漂移")
                let id = f.engine.identity
                try f.stop()
                let clock = f.scene.clock
                let reopened = try Engine(art: art, storage: .single(f.file), uptime: { clock.uptime }, calendarClock: clock.calendar)
                let host = DesktopController(engine: reopened, testDesktop: base, testSignals: f.scene.input.signals,
                                             testScene: f.scene.read)
                defer { host.stop() }
                host.start()
                try f.check(reopened.identity == id && reopened.life?.play_habit == saved.play_habit &&
                            reopened.companion()?.enabled == 7 && reopened.companion()?.active == false &&
                            host.pet.cue == nil && host.companion.press == nil && reopened.support == 0,
                            "重启丢失个体或把暂态写入新档")
                print("reopen after=\(elapsed) habit=\(saved.play_habit) reward=\(saved.reward_left_ms) phase=idle")
            }
        }
    }
}

extension SelfTest.CompanionRun {
    func interrupt(_ reason: String) throws {
        let original = app.desktop
        func note(_ name: Notification.Name) { app.environmentChanged(Notification(name: name)) }
        func checkSleep() throws {
            let life = try suite.require(engine.life, "静默缺快照")
            try check(app.dormant && !app.ticking && app.nextWake == nil && life.flags & PV_LIFE_SILENT != 0 &&
                      !state.active && app.pet.cue == nil && scene.currentTimers.isEmpty, "静默仍在唤醒 \(reason)")
            scene.advance(30_000)
        }
        switch reason {
        case "capture": app.interruptInput()
        case "menu": app.trackMenu(true); app.trackMenu(false)
        case "chat": app.showInteraction(); app.closeInteraction()
        case "identity": app.showIdentity()
        case "help": app.showProfile(.help)
        case "backing": app.backingChanged()
        case "display":
            app.updateDisplays(Desktop(top: suite.base.top, displays: Array(suite.base.displays.dropFirst())))
            try check(app.display?.id == 2 && app.panel.frame.minX < 0, "没有进入负坐标屏幕")
        case "off":
            app.updateDisplays(Desktop(top: 0, displays: []))
            try checkSleep()
            app.updateDisplays(original)
        case "space": note(NSWorkspace.activeSpaceDidChangeNotification)
        case "hidden", "sleep", "lock", "screen":
            let pair: (Notification.Name, Notification.Name)
            switch reason {
            case "hidden": pair = (NSApplication.didHideNotification, NSApplication.didUnhideNotification)
            case "sleep": pair = (NSWorkspace.willSleepNotification, NSWorkspace.didWakeNotification)
            case "screen": pair = (NSWorkspace.screensDidSleepNotification, NSWorkspace.screensDidWakeNotification)
            default: pair = (NSWorkspace.sessionDidResignActiveNotification, NSWorkspace.sessionDidBecomeActiveNotification)
            }
            note(pair.0)
            try checkSleep()
            note(pair.1)
        case "occluded": app.updateVisibility(false); try checkSleep(); app.updateVisibility(true)
        case "pause", "reduce":
            app.trigger(reason == "pause" ? .pause : .reduceMotion)
            try check(!app.ticking && app.nextWake == nil && scene.currentTimers.isEmpty && !state.active && app.pet.cue == nil &&
                      (reason == "pause" ? frame.paused == 1 : frame.reduced == 1), "暂停或减弱仍安排唤醒")
            scene.advance(90_000)
            app.advanceFrame()
            try check(!state.active && !app.ticking && app.pet.cue == nil, "停表期间积攒玩法")
        case "size": app.trigger(.size104)
        case "recover": app.trigger(.recover)
        case "unknown", "blocked", "unreliable":
            if reason == "unreliable" { scene.input.reliable = false }
            else { scene.input.gate = reason == "blocked" ? PV_PRO_BLOCKED : PV_PRO_UNKNOWN }
            app.checkCoverage()
        case "cover":
            let area = original.displays[0].usable
            let withBar = CGRect(x: 0, y: 0, width: area.width, height: area.height+24)
            scene.input.cover = [PvWindow(id: 7, rect: original.flip(withBar))]
            app.updateDisplays(Desktop(top: original.top, displays: [.init(id: 1, frame: withBar, usable: area)]))
            try checkSleep()
            scene.input.cover = []
            app.updateDisplays(original)
        case "quit": app.stop()
        default: throw PetError.test("没有执行中断 \(reason)")
        }
    }
}
