import AppKit

extension SelfTest {
    /// Adopt into an empty SINGLE file. No SET, preset, edited row, menu,
    /// touch or manual exploration is allowed before the gift is stored.
    func checkAutomatic(in temp: URL, role: Builtin) throws {
        let file = temp.appendingPathComponent(UUID().uuidString + ".sqlite3")
        let r = try DeskRun(self, file: file)
        defer { r.app.stop() }
        func silent() -> Bool {
            let s = r.state
            return s.options == PV_DESK_DEFAULT && s.token == 0 && s.calm == 0 && s.play == 0 &&
                s.correction == 0 && s.preference == PV_DESK_AUTO && !s.has(PV_DESK_EXACT) &&
                r.engine.proactive.options == 0 && r.app.proactive.panel == nil && r.app.dialogue.panel == nil &&
                r.app.book == nil && r.app.interaction == nil && r.app.profile == nil && r.app.menuVisit == nil
        }
        let initial = r.state.options
        try r.check(silent() && r.state.stars + r.state.leaves + r.state.letters == 0, "空档已有授权、提示或收藏")
        var row = r.window
        r.source.rows = [row]
        r.app.checkCoverage()
        try r.run(100)
        row.left += 50
        row.right += 50
        r.source.rows = [row]
        r.app.checkCoverage()
        let movement = r.state.scene
        try r.check(silent() && movement == PV_DESK_MOVE && r.state.phase == PV_DESK_REACT, "领养后未响应窗口")
        try r.run(600) { !silent() }
        try r.check(silent(), "窗口反应时擅自开口")
        r.source.rows = []
        r.app.checkCoverage()
        try r.run(90_000) { !silent() || r.state.phase == PV_DESK_ACTIVITY }
        let daily = r.state.scene
        try r.check(silent() && r.state.phase == PV_DESK_ACTIVITY && (PV_DESK_TIDY...PV_DESK_MISHAP).contains(daily),
                    "没有自然开始日常")
        try r.run(2_400_000) { !silent() || r.state.has(PV_DESK_PENDING) }
        let departure = r.ms
        try r.check(silent() && r.scenes.contains(PV_DESK_NEAR) && r.state.phase == PV_DESK_AWAY &&
                    r.state.has(PV_DESK_PENDING), "未自动探索、接近，或有意外授权或弹窗")
        try r.run(14_000) { !silent() || !r.state.has(PV_DESK_PENDING) }
        let received = r.ms
        let gift = r.state.gift
        let items = [r.state.stars, r.state.leaves, r.state.letters]
        try r.check(silent() && !r.state.has(PV_DESK_PENDING) && r.state.phase == PV_DESK_RETURN &&
                    (1...3).contains(gift) && items.reduce(0,+) == 1 && items[Int(gift)-1] == 1,
                    "未自动收礼或类别重复")
        try r.run(6100) { !silent() }
        try r.check(silent() && r.phases.contains(PV_DESK_GIFT) && r.phases.contains(PV_DESK_KEEP) &&
                    r.state.phase != PV_DESK_KEEP && items == [r.state.stars, r.state.leaves, r.state.letters],
                    "无人参与时未收好或发生重复")
        let ordinary = r.state
        var asks = 0
        r.app.replayQuit = { _ in asks += 1; return .alertFirstButtonReturn }
        r.app.quit()
        try r.check(asks == 0 && r.engine.hostFlags == PV_HOST_EXIT, "从未打开记忆时出现退出询问")
        deskProof.extra["automatic-\(role.directory)"] = [
            "initial_options": initial, "window_scene": movement, "daily": daily, "depart_ms": departure,
            "return_ms": received, "gift": gift, "items": items, "final_options": ordinary.options,
            "calm": ordinary.calm, "play": ordinary.play, "quit_prompts": asks
        ] as [String: Any]
    }
}
