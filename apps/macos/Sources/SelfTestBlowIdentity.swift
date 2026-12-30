import AppKit

extension SelfTest {
    // The product uses SINGLE. Exercise epoch replacement in the separate
    // LOCAL compatibility fixture, including callbacks retained by AppKit.
    func blowIdentity(in directory: URL) throws {
        let app = try lifeHost(Clock(), storage: .file(directory.appendingPathComponent("blow-epoch.sqlite3")))
        defer { app.stop() }
        let engine = app.engine
        let first = try require(engine.identity, "旧身份缺失")
        app.trigger(.recover)
        app.bubble.open(origin: first.epoch)
        let old = try require(app.bubble.panel, "无法打开旧面板")
        try expect(old.board.blow.accessibilityPerformPress(), "旧身份未进入待风")
        let input = old.onCommand, dismiss = old.onDismiss, resign = old.onResign
        let waiting = old.turn
        try expect(app.changeCompanion(.adopt("新伙伴"), origin: first.epoch) &&
                   engine.epoch != first.epoch && old.contentView == nil && !old.acceptsInput &&
                   app.bubble.panel == nil && engine.bubbleState?.phase == PV_BUBBLE_CLOSED,
                   "身份改变后保留旧会话")
        app.trigger(.recover)
        app.bubble.open(origin: engine.epoch)
        let panel = try require(app.bubble.panel, "新身份未取得面板")
        try expect(panel.board.blow.accessibilityPerformPress(), "新身份未进入待风")
        let current = panel.turn
        resign?()
        dismiss?()
        try expect(input?(PV_BUBBLE_WIND, waiting) == false && !old.board.wind.accessibilityPerformPress() &&
                   app.bubble.panel === panel && panel.turn == current && current.phase == PV_BUBBLE_WAIT_WIND,
                   "迟到输入或失焦关闭了新伙伴的玩法")
        try expect(app.changeCompanion(.select(first.instanceID), origin: engine.epoch) &&
                   engine.epoch != first.epoch && engine.identity?.instanceID == first.instanceID &&
                   app.bubble.panel == nil && engine.bubbleState?.phase == PV_BUBBLE_CLOSED,
                   "切回旧身份还原了临时玩法")
    }
}
