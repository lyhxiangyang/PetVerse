import AppKit

extension SelfTest {
    func respond(_ app: DesktopController, _ f: TalkFixture, invite: ProactiveView,
                 report: inout [String: Any]) throws {
        let e = app.engine
        let window = try require(app.proactive.panel, "邀请没有面板")
        let pose = e.frame, state = e.proactive, life = try require(e.life, "邀请前缺少生活快照")
        let priorKey = NSApp.keyWindow
        let previous = invite.choices[0].actionHandler
        let reads = f.idleReads
        let first = state.token
        try expect(f.nonKeyOrders == 1 && reads == 2 && !f.keyChanged && priorKey == nil && !NSApp.isActive &&
                   !window.canBecomeKey && !window.canBecomeMain &&
                   window.styleMask.contains(.nonactivatingPanel), "首显抢焦或没有两次采样")
        f.idle = 0 // The click itself is input. A second idle check would discard the answer.
        invite.choices[0].performClick(nil)
        let answer = try require(app.proactive.view, "正式邀请的肯定按钮没有答语")
        let second = e.proactive.token
        try expect(answer.window === window && answer.choices.isEmpty && answer.line.text == invite.line.reply &&
                   answer.line.id == state.line_id && e.proactive.phase == PV_PRO_ANSWERED &&
                   second != 0 && first != second && e.frame.rect == pose.rect && e.frame.clip != pose.clip &&
                   app.pet.displayed.clip == e.frame.clip && e.proactive.remaining_ms == 6000,
                   "正式肯定没有换票、原地作答或实际演出 \(e.proactive)")
        try checkProactiveView(answer)
        try export(answer,"proactive/accept")
        let action = e.frame
        previous?()
        try expect(!invite.choices[0].isEnabled && invite.isHidden && invite.window == nil &&
                   !window.isKeyWindow && NSApp.keyWindow === priorKey && !f.keyChanged && !NSApp.isActive,
                   "实际按键后抢焦或旧按钮仍有命中区域")
        try expect(f.nonKeyOrders == 2, "自有隐藏层绘制未完成")
        report["focus_kept"] = !window.isKeyWindow && !f.keyChanged && NSApp.keyWindow === priorKey
        try expect(e.proactive.token == second && !e.frame.poseChanged(since: action) &&
                   e.life?.reward_left_ms == life.reward_left_ms && e.life?.mood == life.mood &&
                   e.life?.play_habit == life.play_habit && e.life?.calm_habit == life.calm_habit && f.idleReads == reads,
                   "重复消费、误采或错误发奖")
        f.advance(app, 5999)
        try expect(e.proactive.token == second && app.proactive.view === answer && e.proactive.remaining_ms <= 1,
                   "短答提前消失")
        f.advance(app, 1)
        try expect(app.proactive.panel == nil && e.proactive.token == 0 && e.proactive.missed == 0 &&
                   answer.isHidden && !answer.closeButton.isEnabled, "短答没有按时收口")
        report["reply_once"] = second != first && f.draws >= 2
        report["idle_reads"] = reads
    }

    func testCadence(in temp: URL, report: inout [String:Any]) throws {
        let f = TalkFixture()
        let file = try seededFile(in:temp, seed:12)
        let app = try talkHost(f, file:file)
        defer { app.stop() }
        try enableTalk(app)
        let e = app.engine
        var intervals = [e.proactive.interval_ms]
        var unanswered: [UInt32] = []
        var durations: [Int64] = []
        var lastShown: Int64?
        for index in 0...2 {
            let bubble = try nextTalk(app, f, within:index == 0 ? 180_000 : 3_660_000)
            let state = e.proactive
            let start = f.clock.unixMS
            if let lastShown { try expect(start - lastShown >= 3_600_000, "上一次显示后不足一小时") }
            lastShown = start
            let expected = index == 1 ? PV_PRO_SAY : PV_PRO_ASK
            try expect(state.kind == expected && state.missed == (index == 0 ? 0 : 1),
                       "固定合成档案的邀请、单句、邀请顺序异常 \(index) \(state.line_id) \(state.missed)")
            let duration = Int(state.remaining_ms)
            try expect(duration > 0 && app.nextWake.map { Int(($0*1000).rounded()) } == duration,
                       "气泡唤醒没有按可读余量设置")
            f.advance(app, duration-1)
            try expect(app.proactive.view === bubble && e.proactive.missed == state.missed, "可读时间未满已记未答")
            f.advance(app, 1)
            try expect(app.proactive.panel == nil && e.proactive.phase == PV_PRO_NONE && bubble.isHidden,
                       "完整阅读后没有撤窗")
            durations.append(f.clock.unixMS - start)
            unanswered.append(e.proactive.missed)
        }
        intervals.append(e.proactive.interval_ms)
        try expect(durations == [15_000,6_000,15_000] && unanswered == [1,1,2], "完整阅读或未答数错误")
        try checkPreview(app, f, file:file)
        app.stop()
        let reopened = try talkHost(f, file:file)
        defer { reopened.stop() }
        let saved = reopened.engine.proactive
        try expect(saved.missed == unanswered.last && saved.interval_ms == intervals.last && saved.enabled,
                   "重开丢失冷却和授权")
        let before = try require(lastShown,"缺少上次显示")
        f.advance(reopened, Int(before + 3_600_000 - f.clock.unixMS))
        try expect(reopened.proactive.view == nil && reopened.engine.proactive.missed == 2, "重开后绕过三小时")
        report["cooldown_reopened"] = saved.missed == 2 && saved.interval_ms == 10_800_000
        try touchBody(reopened)
        let contacted = reopened.engine.proactive
        unanswered.append(contacted.missed)
        intervals.append(contacted.interval_ms)
        try expect(reopened.proactive.view == nil && unanswered == [1,1,2,0] &&
                   intervals == [3_600_000,10_800_000,3_600_000], "互动没有恢复常规间隔或发生补播")
        report["durations_ms"] = Array(Set(durations)).sorted()
        report["unanswered"] = unanswered
        report["intervals_ms"] = intervals
    }
}
