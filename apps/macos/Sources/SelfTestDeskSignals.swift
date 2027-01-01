import AppKit

extension SelfTest {
    func checkDeskSignals(in temp: URL) throws {
        let file = temp.appendingPathComponent(UUID().uuidString + ".sqlite3")
        let r = try DeskRun(self, file: file)
        defer { r.app.stop() }
        let app = r.app, engine = r.engine
        try r.check(PvDesktopState.compatible && r.state.options == PV_DESK_DEFAULT &&
                    r.state.token == 0 && engine.proactive.options == 0 && r.source.reads.count == 1,
                    "API、首次采样或默认授权不符 \(r.source.reads.count) \(r.state.options) \(engine.proactive.options)")
        r.input.writing()
        r.source.rows = [r.window]
        app.checkCoverage()
        try r.check(!r.state.has(PV_DESK_EXACT) && app.desk.observation?.windows.count == 1,
                    "SINGLE 越权采用精确样本或未更新窗口")
        r.source.reliable = false
        app.checkCoverage()
        try r.check(!r.state.has(PV_DESK_SAFE | PV_DESK_CONTEXT | PV_DESK_EXACT) &&
                    app.desk.observation == nil && r.state.token == 0, "坏样本仍保留旧状态")
        r.source.reliable = true
        r.source.rows = []
        for cost in [100, 101, 0] {
            r.source.cost = cost
            app.checkCoverage()
            try r.check((app.desk.observation != nil) == (cost <= 100), "100/101 ms 采样边界错误")
        }
        try r.run(2000)
        let p = try r.body()
        try r.mouse(.leftMouseDown, at: p)
        let q = CGPoint(x: p.x + (p.x > 600 ? -90 : 90), y: p.y - 30)
        try r.mouse(.leftMouseDragged, at: q, after: 60)
        app.desk.reset()
        try r.check(app.gesture.dragging && r.frame.has(PV_FLAG_HELD), "失样中止主动拖动")
        try r.mouse(.leftMouseUp, at: q, after: 80)
        try r.run(1600)
        try r.check(!app.gesture.isDown && r.state.quiet_ms > 290_000 && r.state.quiet_ms <= 300_000,
                    "拖走后未进入五分钟保护")
        app.desk.reset()
        app.environmentChanged(Notification(name: NSWorkspace.willSleepNotification))
        let left = r.state.quiet_ms
        try r.check(left > 290_000, "休眠入口清除了拖放保护")
        r.source.advance(10_000)
        try r.check(engine.hostFlags == PV_HOST_ASLEEP && r.source.next == nil && app.desk.observation == nil,
                    "睡眠仍采样、误消耗清醒时间或未撤销")
        let reads = r.source.reads.count
        app.environmentChanged(Notification(name: NSWorkspace.didWakeNotification))
        try r.check(r.source.reads.count > reads && !app.dormant && r.state.quiet_ms == left - 10_000 &&
                    !r.state.has(PV_DESK_EXACT), "恢复未重采或保护计时漂移 \(reads)→\(r.source.reads.count), \(left)→\(r.state.quiet_ms)")
        app.environmentChanged(Notification(name: NSWorkspace.willSleepNotification))
        r.source.advance(360_000)
        app.environmentChanged(Notification(name: NSWorkspace.didWakeNotification))
        try r.check(r.state.quiet_ms == 0 && !r.app.dormant, "足五分钟后仍在保护")
        app.trigger(.pause)
        try r.check(r.frame.paused == 1 && !r.state.has(PV_DESK_CONTEXT) && r.state.token == 0,
                    "暂停未中断")
        app.trigger(.resume)
        app.trigger(.reduceMotion)
        try r.check(r.frame.reduced == 1 && !r.state.has(PV_DESK_EXACT) && r.state.token == 0,
                    "减弱仍靠近")
        app.trigger(.normalMotion)
        r.source.input.gate = PV_PRO_BLOCKED
        app.checkCoverage()
        try r.check(app.desk.observation == nil && !r.state.has(PV_DESK_SAFE), "会话失效仍接纳")
        r.source.input.gate = PV_PRO_UNAVAILABLE
        app.checkCoverage()
        try r.check(!r.state.has(PV_DESK_EXACT), "专注能力缺失却精确定位")
    }

    /// Direct ABI boundary checks between controller replays. No resampling
    /// or timer is allowed to refresh a sample while measuring its lifetime.
    func checkSampleAge(in temp: URL) throws {
        let r = try DeskRun(self, file: temp.appendingPathComponent(UUID().uuidString + ".sqlite3"))
        var trace: [[Any]] = []
        func record(_ age: UInt32, _ elapsed: Int) { trace.append([age, elapsed, r.state.has(PV_DESK_SAFE)]) }
        defer { r.app.stop() }
        try r.run(1500)
        var input = PvDesktopInput()
        input.flags = PV_DESK_FRESH | PV_DESK_READY
        input.gate = PV_PRO_CLEAR
        input.age_ms = 100
        try r.check(r.engine.desk(PV_DESK_SAMPLE, sample: input) == PV_PACK_OK && r.state.has(PV_DESK_SAFE),
                    "100 ms 未接纳")
        try r.check(r.engine.step(399) && r.engine.step(0) && r.state.has(PV_DESK_SAFE), "499 ms 提前失效")
        record(input.age_ms, 399)
        try r.check(r.engine.step(1) && !r.state.has(PV_DESK_SAFE | PV_DESK_EXACT | PV_DESK_CONTEXT) &&
                    r.state.token == 0, "500 ms 仍有效")
        record(input.age_ms, 400)
        input.age_ms = 101
        r.engine.desk(PV_DESK_SAMPLE, sample: input)
        try r.check(!r.state.has(PV_DESK_SAFE), "101 ms 错误接纳")
        record(input.age_ms, 0)
        input.age_ms = 0
        r.engine.desk(PV_DESK_SAMPLE, sample: input)
        try r.check(r.state.has(PV_DESK_SAFE), "未重新接纳新样本")
        record(input.age_ms, 0)
        deskProof.report["safety"] = trace
        input.flags |= PV_DESK_RISK
        r.engine.desk(PV_DESK_SAMPLE, sample: input)
        try r.check(!r.state.has(PV_DESK_SAFE | PV_DESK_EXACT | PV_DESK_CONTEXT), "明确风险仍接近")
        r.app.render()
        try r.check(r.app.pet.withdrawn && !r.app.pet.accessibilityPerformPress() &&
                    r.app.nextWake != nil && !r.app.panel.isVisible, "风险未同步撤绘或禁止命中")
        r.app.desk.reset()
        try r.check(r.app.pet.withdrawn && !r.app.dormant, "RESET 导致误恢复或错误休眠")
        r.app.checkCoverage()
        try r.check(!r.app.pet.withdrawn && r.state.has(PV_DESK_SAFE) && r.engine.hostFlags == 0, "新鲜样本未恢复")
        deskProof.report["hidden"] = true
        deskProof.report["risk"] = true
        deskProof.report["protected"] = true
    }

    func checkRestoredHit(in temp: URL, role: Builtin) throws {
        for size in [96, 104] {
            let r = try DeskRun(self, file: temp.appendingPathComponent(UUID().uuidString + ".sqlite3"), size: size)
            defer { r.app.stop() }
            try r.run(1400)
            let prior = r.app.pet.displayed
            let before = try require(r.engine.probe(prior, u: 0.5, v: 0.5), "初始实显帧无法命中")
            r.engine.cancel(before)
            var signal = PvDesktopInput()
            signal.flags = PV_DESK_FRESH | PV_DESK_READY | PV_DESK_RISK
            signal.gate = PV_PRO_CLEAR
            try r.check(r.engine.desk(PV_DESK_SAMPLE, sample: signal) == PV_PACK_OK, "拒绝明确风险")
            r.app.render()
            try r.check(r.state.has(PV_DESK_HIDE) && r.app.pet.withdrawn && r.app.pet.displayed.flags == 0 &&
                        r.engine.probe(prior, u: 0.5, v: 0.5) == nil && r.app.pet.hitTest(.zero) == nil,
                        "HIDE 后保留命中")
            r.app.desk.reset()
            r.app.checkCoverage()
            let current = r.app.pet.displayed
            try r.check(current.tile == prior.tile && current.rect == prior.rect && current.physical == prior.physical &&
                        current.input_stamp != prior.input_stamp && !r.app.pet.withdrawn &&
                        r.engine.probe(prior, u: 0.5, v: 0.5) == nil, "恢复同像素后旧实显帧仍然命中")
            let valid = try require(r.engine.probe(current, u: 0.5, v: 0.5), "恢复后新帧无法命中")
            r.engine.cancel(valid)
            deskProof.extra["hit-\(role.directory)-\(size)"] = [prior.input_stamp, current.input_stamp]
        }
    }

    func checkWriting(role: Builtin) throws {
        for size in [96, 104] {
            let r = try DeskRun(self, size: size, scale: size == 96 ? 1 : 2)
            defer { r.app.stop() }
            try r.run(1500)
            r.source.rows = [r.window]
            r.input.writing()
            r.app.checkCoverage()
            try r.run(200)
            try r.check(r.state.has(PV_DESK_EXACT) && r.state.phase != PV_DESK_WALK &&
                        r.state.token == 0, "K01 短促样本已追随或未被接纳")
            try r.run(60_000) { r.state.phase == PV_DESK_WALK || r.state.phase == PV_DESK_REST }
            try r.check(r.state.scene == PV_DESK_WRITING && r.state.has(PV_DESK_EXACT),
                        "K02 未进入精确陪伴，轨迹 \(r.phases) \(r.scenes)")
            r.input.extra.caret.top -= 22
            r.input.extra.caret.bottom -= 22
            r.input.extra.flags |= PV_DESK_BEAT
            r.app.checkCoverage()
            try r.run(8000) { r.state.phase == PV_DESK_REST }
            try r.check(r.state.token == 0 && r.state.phase == PV_DESK_REST &&
                        r.app.desk.observation?.clear(r.frame.rect) == true, "K03/K04 没有在安全区安静停留")
            try r.picture("writing-\(role.directory)-\(size)")
            let rest = r.frame.rect
            r.input.writing(PV_DESK_PAUSE)
            r.app.checkCoverage()
            try r.run(200)
            r.input.writing()
            r.app.checkCoverage()
            try r.check(r.state.token == 0 && r.frame.rect == rest, "K05/K06 停笔或续写时追随")
            r.input.extra.caret.left -= 45
            r.input.extra.caret.right -= 45
            r.app.checkCoverage()
            try r.check(r.frame.rect == rest && !r.app.pet.withdrawn, "K07 安全换行也追随")
            r.input.extra.flags |= PV_DESK_IME
            r.input.extra.candidate = .init(left: rest.minX, top: rest.minY, right: rest.maxX, bottom: rest.maxY)
            r.app.checkCoverage()
            try r.check(r.state.has(PV_DESK_HIDE) && r.app.pet.withdrawn && !r.app.pet.accessibilityPerformPress() &&
                        r.source.next != nil && !r.app.dormant, "K08 遮挡未撤出或锁死")
            r.source.reliable = false
            r.app.checkCoverage()
            try r.check(r.state.token == 0 && r.app.pet.withdrawn && !r.state.has(PV_DESK_EXACT),
                        "K08 失样恢复命中")
            r.input.extra = PvDesktopInput()
            r.source.rows = []
            r.source.reliable = true
            try r.run(1100) { !r.app.pet.withdrawn }
            try r.check(!r.app.pet.withdrawn && r.engine.hostFlags == 0 && !r.state.has(PV_DESK_EXACT),
                        "K09 失效后未从安全样本恢复")
            deskProof.extra["fixture-\(role.directory)-\(size)"] =
                ["mode": "PREVIEW FIXTURE", "phases": r.phases, "scenes": r.scenes, "ime_withdrawn": true] as [String: Any]
        }
    }
}
