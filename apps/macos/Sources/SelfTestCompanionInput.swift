import AppKit

extension SelfTest {
    func groundRound(_ temp: URL, _ seed: Int, interval: Double = 0.5, mask: UInt32 = 7,
                     _ verify: (CompanionRun) throws -> Void) throws {
        weak var owner: DesktopController?
        try autoreleasepool {
            let f = try CompanionRun(self, temp, seed: seed, interval: interval, mask: mask)
            owner = f.app
            defer { f.app.stop() }
            try verify(f)
            try f.stop()
        }
        try expect(owner == nil, "关停后定时器或面板仍持有控制器")
    }

    func companionInputChecks(_ temp: URL) throws {
        for bad in [0.0, -1.0, 2.001, .nan, .infinity] {
            try groundRound(temp, 4, interval: bad, mask: PV_COMPANION_CROSS) { f in
                try f.run(60_000)
                try f.check(!f.state.active && !f.app.companion.enabled &&
                            !f.engine.speech.help.contains("碰泡泡帮它托起") &&
                            f.app.doubleClick.bitPattern == bad.bitPattern, "非法系统双击时间被截断或仍允许加入")
            }
        }
        try expect(PetGesture.Limits.companionWindow(0.0001) == 1 &&
                   PetGesture.Limits.companionWindow(0.2001) == 201 &&
                   PetGesture.Limits.companionWindow(2) == 2000, "系统双击毫秒没有向上取整")
        for seed in [4,15] {
            for interval in [0.2, 0.5, 0.9] {
                try groundRound(temp, seed, interval: interval) { f in
                    try f.offer()
                    try f.join(debt: 100, outside: true)
                }
                try groundRound(temp, seed, interval: interval) { f in
                    try f.offer()
                    try f.doubleTap(f.center)
                }
                print("click seed=\(seed) window=\(interval) debt=100 hold=600 last=1 single=true chat=true")
            }
            for (debt, late, old) in [(101,-1,false), (50,0,false), (12,1,false), (30,-1,true)] {
                try groundRound(temp, seed) { f in
                    try f.offer()
                    let stamp = f.scene.clock.uptime - 1
                    try f.run(Int(f.state.left_ms)+late-debt)
                    try f.ordinaryTap(debt: debt, stamp: old ? stamp : nil)
                    print("ordinary seed=\(seed) debt=\(debt) late=\(late) old=\(old) event=\(f.event)")
                }
            }
            for sequence in ["up", "timer", "drag", "lost", "cancel"] {
                try groundRound(temp, seed) { f in
                    try f.offer()
                    let p = f.center
                    try f.mouse(.leftMouseDown, p, after: 30)
                    let ticket = try require(f.app.companion.press?.ticket, "长按未取票")
                    switch sequence {
                    case "up": try f.mouse(.leftMouseUp, p, after: 601)
                    case "timer", "drag":
                        try f.run(600)
                        try f.check(f.state.held && f.scene.next == f.ms+1, "没有安排 601 ms 唤醒")
                        try f.run(1)
                        try f.check(!f.state.active && !f.app.pet.pressed && f.app.gesture.isDown &&
                                    f.app.ticking && f.app.pet.cue == nil, "长按未收场或吃掉后续拖动")
                        try f.run(1700)
                        if sequence == "drag" { try f.drag(from: p) }
                        else { try f.mouse(.leftMouseUp, p) }
                    case "lost":
                        f.scene.buttonUp = true
                        try f.run(239)
                        try f.check(f.state.held && f.app.gesture.isDown, "一次丢失误撤捕获")
                        try f.run(1)
                        try f.check(!f.app.gesture.isDown && f.app.ticking, "两次丢失未清捕获")
                        try f.mouse(.leftMouseUp, p)
                    default:
                        try f.mouse(.leftMouseUp, p, after: 40)
                        f.app.interruptInput()
                    }
                    try f.check(f.engine.commit(ticket) < 0 && !f.app.gesture.isDown && !f.state.active &&
                                f.app.gesture.deadline == nil && f.app.pet.cue == nil && f.app.companion.press == nil &&
                                f.engine.life?.reward_left_ms == 0, "过期或失去捕获后仍保留票 \(sequence)")
                    print("hold seed=\(seed) order=\(sequence) t=\(f.ms) ticket=revoked")
                }
            }
        }
        try companionBeatChecks(temp)
    }

    private func companionBeatChecks(_ temp: URL) throws {
        for (gap, hold) in [(1500,100), (1501,101), (1900,500)] {
            try groundRound(temp, 15) { f in
                try f.listen()
                try f.beat(after: 2999, hold: 30)
                try f.check(f.state.count == 1 && f.state.left_ms == 1501, "首拍 2999 ms 被拒")
                try f.beat(after: gap, hold: hold)
                try f.check(f.state.listening == (gap <= 1500) && f.state.count == (gap == 1500 ? 2 : 0) &&
                            f.engine.life?.reward_left_ms == 0 && (f.app.pet.cue != nil) == (gap == 1500),
                            "把按下当成松手 \(gap) \(hold)")
                print("beat down=\(gap-hold) up=\(gap) count=\(f.state.count) left=\(f.state.left_ms)")
            }
        }
        try groundRound(temp, 15) { f in
            try f.listen()
            try f.beat(after: 3000, hold: 1)
            try f.check(!f.state.active && f.app.pet.cue == nil && f.engine.life?.reward_left_ms == 0, "首拍跨期仍被接受")
        }
        try groundRound(temp, 15) { f in
            try f.listen()
            try f.beat(after: 220, hold: 60)
            let token = f.state.token
            try f.beat(after: 179, hold: 40, clicks: 2)
            try f.check(f.state.count == 1 && f.state.token == token && f.state.left_ms == 1322, "提前拍延长时限")
            try f.beat(after: 1, hold: 0, clicks: 3)
            try f.check(f.state.count == 2 && f.state.token != token && f.state.left_ms == 1501, "180 ms 有效拍被拒")
        }
        for coalesced in [false,true] {
            try groundRound(temp, 15) { f in
                try f.listen()
                let a = CGPoint(x: f.center.x+8, y: f.center.y), b = CGPoint(x: a.x+4, y: a.y)
                try f.mouse(.leftMouseDown, a, after: 30)
                let ticket = try require(f.app.companion.press?.ticket, "圈内按下没有票")
                if !coalesced { try f.mouse(.leftMouseDragged, b, after: 30) }
                try f.mouse(.leftMouseUp, coalesced ? b : a, after: 30)
                try f.check(f.state.count == 0 && f.state.listening && f.app.gesture.deadline == nil &&
                            f.engine.commit(ticket) < 0 && f.app.pet.cue == .listen(0), "拖出或回圈仍计拍或补摸")
                try f.doubleTap(f.body(outside: true))
            }
            for seed in [4,15] {
                try groundRound(temp, seed) { f in
                    if seed == 4 { try f.offer() } else { try f.listen() }
                    let p = f.center
                    try f.mouse(.leftMouseDown, p, after: 20)
                    try f.drag(from: p, coalesced: coalesced)
                }
            }
        }
    }
}

extension SelfTest.CompanionRun {
    func offer() throws {
        try first(seed == 4 ? PV_COMPANION_PHASE_BUBBLE_OFFER : PV_COMPANION_PHASE_RHYTHM_DEMO)
        if seed == 15 { try run(1500) { state.offering } }
        try check(state.offering && app.pet.paintedCue != nil, "邀请未实际出现")
    }

    func listen() throws {
        try offer()
        try join(hold: 30, debt: 20, final: false)
        try check(state.left_ms == 3000 && state.count == 0 && state.listening, "没有进入空圈听拍")
    }

    func ordinaryTap(debt: Int = 0, stamp: TimeInterval? = nil) throws {
        let p = try body()
        try mouse(.leftMouseDown, p, after: debt, stamp: stamp)
        try check(!state.active && app.companion.press == nil && app.gesture.isDown && app.pet.cue == nil,
                  "陈旧或表演中点击误加入")
        try mouse(.leftMouseUp, p, after: 30)
        try check(app.gesture.pendingTouch != nil && app.interaction == nil, "普通票被吞")
        try run(501)
        try check([PV_EVT_TOUCH_PAT, PV_EVT_TOUCH_PART].contains(event) && !state.active &&
                  app.gesture.deadline == nil, "原帧普通抚摸未交付")
    }

    func doubleTap(_ p: CGPoint) throws {
        let offer = state.offering
        try mouse(.leftMouseDown, p, after: 25)
        try mouse(.leftMouseUp, p, after: 35)
        let old = try suite.require(app.gesture.pendingTouch, "双击首票丢失")
        try check(state.held == offer && !state.listening && app.interaction == nil, "首击提前提交")
        try mouse(.leftMouseDown, p, after: Int(app.doubleClick*1000)-10, clicks: 2)
        try mouse(.leftMouseUp, p, after: 20, clicks: 2)
        try check(app.interaction != nil && app.interaction?.panel.isVisible == false && app.pet.cue == nil &&
                  app.gesture.deadline == nil && !state.active && engine.commit(old) < 0 &&
                  engine.life?.reward_left_ms == 0 && !NSApp.isActive, "双击未分流到聊天")
    }

    func drag(from p: CGPoint, coalesced: Bool = false) throws {
        let start = frame.rect
        try mouse(.leftMouseDragged, CGPoint(x: p.x, y: p.y-6), after: 20)
        try check(!app.gesture.dragging, "阈值内拖动接管")
        let q = CGPoint(x: p.x, y: p.y-7)
        if !coalesced {
            try mouse(.leftMouseDragged, q, after: 20)
            try check(app.gesture.dragging && frame.has(PV_FLAG_HELD) && !state.active, "越过阈值没有拖动")
        }
        try mouse(.leftMouseUp, q, after: 60)
        try check(!app.gesture.dragging && app.gesture.deadline == nil && !state.active && app.pet.cue == nil &&
                  app.interaction == nil && frame.rect != start && engine.life?.reward_left_ms == 0, "拖动结尾补点或未移动")
    }
}
