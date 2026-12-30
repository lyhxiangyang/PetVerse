import AppKit

extension SelfTest {
    /// Exercise the real mouse-down / mouse-up / delayed single-click path.
    /// Only the system preferences and time source are synthetic.
    func chainTiming(_ role: Builtin, size: Int, left: Bool, rule: Route) throws {
        for age in [5999, 6000, 6001] {
            for still in [false, true] {
                let f = try ChainRun(self, role: role, size: size, left: left)
                defer { f.app.stop() }
                if still { f.app.trigger(.pause) }
                let before = try f.show(rule)
                // No timer callback in between. The core still reads 6000,
                // even though the host itself may already be too late.
                f.clock.advance(age)
                try f.check(f.state?.left_ms == 6000, "没能制造宿主先到期")
                let original = f.app.pet.displayed
                let ticket = try f.press(rule.at)
                try f.check(f.app.gesture.deadline == f.clock.uptime + 0.5 &&
                            f.state?.phase == 0 && f.app.chain.deadline == nil, "按下后未交给系统双击分流")
                try f.confirm(ticket)
                let expected = age < 6000 ? rule.event : PV_EVT_TOUCH_PART
                try f.check(f.frame.event == expected && original.input_stamp != 0 &&
                            before.event == rule.event && f.engine.life?.reward_left_ms == 5000,
                            "\(age) ms 迟到、丢了原帧或重复奖励")
            }
        }
        let f = try ChainRun(self, role: role, size: size, left: left)
        defer { f.app.stop() }
        let shown = try f.show(rule)
        var old = f.app.pet.displayed
        f.clock.advance(6000)
        f.app.chain.beforeDown(timestamp: f.clock.uptime)
        try f.check(!f.app.chain.visible && f.state?.phase == 0 &&
                    f.app.pet.displayed.flags == old.flags && f.frame.tile == old.tile, "同步撤标先换了帧")
        for field in 0..<5 {
            var invalid = old
            switch field {
            case 0: invalid.base.tile ^= 1
            case 1: invalid.physical ^= 1
            case 2: invalid.input_stamp ^= 1
            case 3: invalid.base.facing_left ^= 1
            default: invalid.zone_set = 0
            }
            try f.check(pv_probe_touch_v2(f.engine.handle, &invalid, shown.u, shown.v) == 0,
                        "同刻错误帧 \(field) 获得了普通票")
        }
        let token = pv_probe_touch_v2(f.engine.handle, &old, shown.u, shown.v)
        try f.check(token != 0 && pv_commit_touch(f.engine.handle, token) >= 0 && f.engine.step(0) &&
                    f.frame.event == PV_EVT_TOUCH_PART, "宿主先过期后无法用原帧普通点按")

        for interval in [0.2, 0.5, 0.9] {
            let g = try ChainRun(self, role: role, size: size, left: left,
                                 limits: .init(doubleClick: interval, movement: 6))
            defer { g.app.stop() }
            try g.show(rule)
            g.clock.advance(5999)
            let hit = try g.press(rule.at)
            let mood = g.frame.mood
            try g.check(g.app.gesture.deadline == g.clock.uptime + interval, "系统双击间隔被写死")
            g.clock.advance(Int((interval * 1000).rounded()) - 1)
            try g.mouse(.leftMouseDown, rule.at, clicks: 2)
            try g.mouse(.leftMouseUp, rule.at, clicks: 2)
            try g.check(g.app.interaction != nil && g.app.gesture.deadline == nil && g.state?.phase == 0 &&
                        g.frame.mood == mood && pv_commit_touch(g.engine.handle, hit.token) == PV_PACK_REJECTED,
                        "跨六秒的双击被当成接龙或领取了奖励")
            g.app.interaction?.panel.onResign?()
            try g.check(g.app.interaction == nil && !g.app.chain.visible, "聊天失焦没有收起")
        }
    }

    func chainRewards(_ role: Builtin, size: Int, left: Bool, rule: Route) throws {
        for elapsed in [4999, 5000] {
            let f = try ChainRun(self, role: role, size: size, left: left)
            defer { f.app.stop() }
            f.app.trigger(.pause)
            let before = try require(f.engine.life, "首击前缺少生活快照")
            try f.show(rule)
            let first = try require(f.engine.life, "首击后缺少生活快照")
            try f.check(first.mood == before.mood + 5 && first.calm_habit == before.calm_habit + 1 &&
                        first.play_habit == before.play_habit && Int(first.reward_left_ms) == 5000-rule.ms,
                        "首击未沿用单次部位奖励")
            f.clock.advance(elapsed - rule.ms - 500)
            try f.confirm(f.press(rule.at))
            let after = try require(f.engine.life, "接龙后缺少生活快照")
            let increment: UInt32 = elapsed == 5000 ? 1 : 0
            try f.check(f.frame.event == rule.event && after.mood == first.mood + increment*5 &&
                        after.calm_habit == first.calm_habit + increment && after.play_habit == first.play_habit &&
                        after.reward_left_ms == (elapsed == 5000 ? 5000 : 1), "\(elapsed) ms 共享限额失效 \(after)")
        }
    }
}

extension SelfTest.ChainRun {
    func deadlines(_ rule: SelfTest.Route) throws {
        app.trigger(.pause)
        let shown = try show(rule)
        let start = clock.uptime
        clock.unixMS -= 86_400_000 // civil time may move backward
        try advance(5999)
        try check(state?.token == shown.token && state?.left_ms == 1 && app.chain.deadline == start+6,
                  "墙钟或重绘影响了清醒时间")
        try advance(1)
        try check(!app.chain.visible && state?.phase == 0 && app.nextWake == nil, "6000 ms 没有按期停表")
        try show(rule)
        try check(engine.step(6000), "无法提前推进核心")
        app.render()
        try check(!app.chain.visible && state?.phase == 0 && app.nextWake == nil, "核心先过期后仍亮标")
        try confirm(press(rule.at))
        try check(frame.event == PV_EVT_TOUCH_PART, "核心过期后误配对")
        app.trigger(.sit)
        try begin(rule)
        clock.advance(rule.ms + 251)
        app.advanceFrame()
        try check(!app.chain.visible && state?.phase == 0 && app.nextWake == nil, "长卡顿补演过期提示")

        // Stalling *during* AppKit's first paint cannot resurrect an old READY.
        try begin(rule)
        let elapsed = clock
        var stalled = false
        app.pet.onDraw = {
            if !stalled { elapsed.advance(251); stalled = true }
        }
        clock.advance(rule.ms)
        app.advanceFrame()
        app.pet.onDraw = nil
        try check(stalled && !app.chain.visible && state?.phase == 0 && app.nextWake == nil,
                  "绘制阻塞超过候选期限后仍然确认")

        try begin(rule)
        clock.advance(rule.ms)
        try check(engine.step(UInt32(rule.ms)), "候选无法推进")
        let candidate = try suite.require(state, "缺少候选")
        let original = frame
        try check(candidate.phase == PV_CHAIN_PHASE_READY && candidate.left_ms == 250 &&
                  frame.next_ms == 250 && !app.chain.visible, "未实绘即开始六秒")
        var wrong = original
        wrong.base.tile ^= 1
        var out = candidate
        try check(pv_chain(engine.handle, engine.epoch, candidate.token, PV_CHAIN_PRESENT, &wrong, &out) ==
                  PV_PACK_REJECTED && out.token == 0 && out.phase == 0 && out.left_ms == 0 &&
                  state?.token == candidate.token, "错误实绘确认改变了候选")
        try check(pv_chain(engine.handle, engine.epoch+1, 0, PV_CHAIN_RESET, nil, &out) == PV_STALE_EPOCH &&
                  state?.token == candidate.token, "旧代清空了当前候选")
        app.render(advancedAt: clock.uptime)
        let second = try suite.require(state, "没有确认新提示")
        try check(app.chain.visible && second.phase == 2 && second.token == candidate.token &&
                  second.token != shown.token && second.left_ms == 6000, "确认没有沿用实绘原票")
        try check(engine.chain(PV_CHAIN_DISMISS, token: shown.token) == nil &&
                  engine.chain(PV_CHAIN_PRESENT, token: second.token, displayed: original) == nil &&
                  state?.token == second.token && app.chain.visible, "旧票或重复确认覆盖了新提示")
        clock.uptime -= 1
        app.advanceFrame()
        try check(!app.chain.visible && state?.phase == 0 && app.nextWake == nil, "单调时钟倒退后继续接龙")
    }
}
