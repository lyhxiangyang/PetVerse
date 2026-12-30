import AppKit

extension SelfTest {
    func testStatus(in temp: URL, report: inout [String: Any]) throws {
        let longName = "喜欢躺在月亮上数星星的云朵小队长和它的棉花糖尾巴"
        var lines: [String] = []
        var fits = false
        for large in [false, true] {
            let clock = Clock()
            let file = try seededFile(in: temp, seed: large ? 4 : 1, habit: large ? 3 : 0)
            let app = try lifeHost(clock, storage: .file(file))
            defer { app.stop() }
            let engine = app.engine
            let name = large ? longName : "月团"
            try expect(engine.save(name: name, renaming: true), "状态行改名失败")
            app.trigger(large ? .size104 : .size96)
            clock.unixMS += (large ? 90 : 7) * 86_400_000
            let box = engine.frame.rect
            let center = CGPoint(x: box.midX, y: box.midY)
            for count in 1...2 {
                try mouse(.leftMouseDown, app, at: center, clicks: count)
                try mouse(.leftMouseUp, app, at: center, clicks: count)
                if count == 1 { try expect(app.interaction == nil, "单击打开了状态气泡") }
            }
            let bubble = try require(app.interaction, "双击未展示状态气泡")
            try expect(engine.frame.event == PV_EVT_CHAT_OPEN, "状态气泡缺少互动开场")
            clock.advance(740)
            app.advanceFrame()
            let view = bubble.view
            let state = try require(engine.life, "双击后没有快照")
            let expected = large ? "相伴第 91 天 · 爱热闹 · 喜欢被摸摸" : "相伴第 8 天 · 慢性子 · 悠闲自在"
            try expect(view.statusLabel.stringValue == state.statusLine && state.statusLine == expected &&
                       !bubble.panel.isVisible && app.nextWake == nil, "状态行不是本档真实快照或互动意外启动计时")
            lines.append(state.statusLine)

            func verifyLayout() throws {
                let area = try require(app.display?.usable, "互动缺少工作区")
                let labels = view.subviews.compactMap { $0 as? NSTextField }
                let nickname = try require(labels.first { $0.stringValue == name }, "气泡丢失昵称")
                try expect(nickname.toolTip == name && nickname.lineBreakMode == .byTruncatingTail &&
                           labels.contains(where: { $0.stringValue == "本地互动" }) && view.choices.count == 3,
                           "本地标识、昵称省略或按钮不正确")
                if large { fits = name.count == 24 && nickname.intrinsicContentSize.width > nickname.frame.width }
                let status = view.statusLabel
                try expect(!status.isHidden && status.toolTip == status.stringValue &&
                           status.intrinsicContentSize.width <= status.frame.width &&
                           status.intrinsicContentSize.height <= status.frame.height &&
                           area.contains(bubble.panel.frame) && !bubble.panel.frame.intersects(app.panel.frame) &&
                           abs(bubble.panel.frame.minX + view.tailX - app.panel.frame.midX) <= 1,
                           "气泡越界、尾巴偏移或状态行截断")
                for (i, item) in view.subviews.enumerated() {
                    try expect(view.bounds.contains(item.frame) &&
                               view.subviews.dropFirst(i + 1).allSatisfy { $0.frame.intersection(item.frame).isEmpty },
                               "气泡文字或按钮越界、重叠")
                }
            }
            try verifyLayout()
            for scale in [1, 2] {
                let filename = large && scale == 2 ? "life" : "life-\(Int(box.width))-\(scale)x"
                try export(view, filename, scale: scale)
            }
            if large { try export(view, "life-dark", dark: true) }
            // Force a new calendar day while the chat is idle. Refresh only
            // when a choice is clicked, without a periodic clock or midnight wake.
            clock.unixMS = 253_402_300_799_000
            view.choices[0].performClick(nil)
            let last = try require(engine.life, "互动后未刷新状态")
            try expect(last.days > 1_000_000 && view.statusLabel.stringValue == last.statusLine &&
                       last.mood == state.mood && last.calm_habit == state.calm_habit &&
                       last.play_habit == state.play_habit, "跨日刷新不正确或聊天产生了习惯")
            let small = CGRect(x: -320, y: 0, width: 320, height: 520)
            app.updateDisplays(Desktop(top: 520, displays: [.init(id: 1, frame: small, usable: small)]))
            try verifyLayout()
            engine.drag(to: CGPoint(x: -320, y: 0))
            engine.release(velocity: .zero)
            app.render()
            try expect(!view.above, "上沿气泡没有翻转")
            try verifyLayout()
            if large { try export(view, "life-compact", dark: true) }
            app.closeInteraction()
        }
        try expect(fits, "长昵称没有按预期截短")
        report["long_name_fits"] = fits
        report["status_lines"] = lines
    }
}
