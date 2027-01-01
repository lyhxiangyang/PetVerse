import AppKit

extension SelfTest {
    private func recordDeskBubble(_ view: ProactiveView, name: String) throws {
        func rect(_ box: CGRect) -> [CGFloat] { [box.minX, box.minY, box.width, box.height] }
        var layout: [String: Any] = ["width": view.bounds.width, "height": view.bounds.height,
                                    "close": rect(view.closeButton.frame)]
        if view.choices.count == 2 {
            layout["accept"] = rect(view.choices[0].frame)
            layout["later"] = rect(view.choices[1].frame)
        }
        let image = try capture(view, scale: 2)
        try expect(image.pixelsWide == 2 * Int(view.bounds.width) && image.pixelsHigh == 2 * Int(view.bounds.height) &&
                   image.hasAlpha && image.bitsPerSample == 8 && view.drawn && view.buttons.allSatisfy(\.drawn),
                   "实际气泡和控件未画出")
        try write(image, "desktop/" + name)
        deskProof.layout[name] = layout
    }

    func checkBoundsReentry(in temp: URL, role: Builtin) throws {
        let r = try DeskRun(self, file: temp.appendingPathComponent(UUID().uuidString + ".sqlite3"))
        defer { r.app.stop() }
        var rows = [[UInt32]]()
        func record() {
            let s = r.state
            rows.append([s.flags, s.scene, s.phase, s.token == 0 ? 0 : 1])
        }
        try r.run(6000) { r.state.scene == PV_DESK_NEAR && r.state.has(PV_DESK_CONTEXT) }
        try r.check(r.state.scene == PV_DESK_NEAR && r.state.has(PV_DESK_CONTEXT), "缺少原始情境")
        try r.mouse(.mouseMoved, at: r.body())
        try r.tap(twice: true)
        let old = try require(r.app.dialogue.view, "悬停后双击没有进入原始情境")
        let token = r.state.token
        try r.check(token != 0 && r.state.phase == PV_DESK_QUESTION && r.state.has(PV_DESK_CHOICES),
                    "缺少待作废的旧票")
        record()
        r.app.desk.reset()
        try r.check(r.state.flags == PV_DESK_ENABLED && r.state.phase == PV_DESK_IDLE && r.state.scene == PV_DESK_NONE &&
                    r.state.token == 0 && r.app.dialogue.panel == nil &&
                    r.app.desk.observation == nil && old.window == nil && old.buttons.allSatisfy { !$0.isEnabled },
                    "RESET 当下未清空资格、选项、上下文或票据")
        record()
        let area = CGRect(x: -1200, y: 0, width: 1200, height: 800)
        r.engine.bounds(area)
        try r.check(r.state.flags == PV_DESK_ENABLED && r.state.phase == PV_DESK_IDLE &&
                    r.state.scene == PV_DESK_NONE && r.state.token == 0, "仅改变边界就恢复资格")
        record()
        let screen = Desktop.Display(id: 1, frame: area, usable: area, fixtureScale: 2)
        r.app.updateDisplays(Desktop(top: 800, displays: [screen]))
        let s = r.state
        try r.check(r.app.desk.observation?.work == area && s.flags == PV_DESK_ENABLED | PV_DESK_SAFE | PV_DESK_CONTEXT &&
                    s.scene == PV_DESK_SPACE && s.phase == PV_DESK_REACT && s.token == 0 &&
                    r.app.dialogue.view == nil && !r.app.pet.withdrawn, "换屏重采未形成独立且安全的 SPACE 反应")
        record()
        try r.check(!old.choices[0].accessibilityPerformPress() &&
                    r.engine.desk(PV_DESK_FIRST, token: token) == PV_PACK_REJECTED && r.state.token == 0 &&
                    r.state.flags == s.flags && r.state.scene == s.scene && r.state.phase == s.phase,
                    "换屏后旧按钮或旧票可以恢复")
        try r.tap(twice: true)
        let fresh = r.state.token
        try r.check(fresh != 0 && fresh != token && r.state.phase == PV_DESK_QUESTION &&
                    r.state.flags == PV_DESK_ENABLED | PV_DESK_SAFE | PV_DESK_CHOICES && r.state.scene == PV_DESK_SPACE &&
                    r.app.dialogue.view != nil && r.app.dialogue.view !== old &&
                    r.engine.desk(PV_DESK_DISMISS, token: token) == PV_PACK_REJECTED && r.state.token == fresh,
                    "旧票干扰新空间的独立问句")
        record()
        deskProof.extra["reset-bounds-\(role.directory)"] = rows
    }

    func checkDeskDialogue(in temp: URL, role: Builtin) throws {
        try checkBoundsReentry(in: temp, role: role)
        for size in [96, 104] {
            let r = try DeskRun(self, file: temp.appendingPathComponent(UUID().uuidString + ".sqlite3"),
                                size: size, width: size == 96 ? 1200 : 308, scale: size == 96 ? 2 : 1)
            defer { r.app.stop() }
            let app = r.app, prefix = role == .starmoon ? "star" : "qingya"
            var trace = [[Int]](), aliases = [UInt64: Int]()
            func record() {
                let token = r.state.token
                if token != 0 && aliases[token] == nil { aliases[token] = aliases.count + 1 }
                let count = app.dialogue.view?.choices.filter { !$0.isHiddenOrHasHiddenAncestor && $0.isEnabled }.count ?? 0
                trace.append([token == 0 ? 0 : Int(r.state.phase), aliases[token] ?? 0, count])
            }
            func ask(keyboard: Bool = false) throws -> ProactiveView {
                try r.run(180_000) {
                    r.state.has(PV_DESK_CONTEXT) && r.state.token == 0 && !app.pet.withdrawn &&
                    !r.frame.awaitingHighFive && !app.busy && app.companion.state?.active != true
                }
                try r.check(r.state.has(PV_DESK_CONTEXT) && r.state.token == 0 &&
                            app.dialogue.panel == nil && app.proactive.panel == nil &&
                            r.engine.proactive.options == 0, "无上下文或擅自弹窗")
                if keyboard {
                    try r.check(app.pet.accessibilityPerformPress(), "辅助按压未触发情境")
                } else { try r.tap(twice: true) }
                let view = try require(app.dialogue.view,
                                       "\(prefix) \(size) t=\(r.ms) fallback=\(app.interaction != nil) 双击未生成气泡，\(r.state.phase) \(r.state.flags) \(r.state.scene)")
                let panel = try require(app.dialogue.panel, "实际问句窗口缺失")
                try r.check(r.state.phase == PV_DESK_QUESTION && r.state.token != 0 && r.state.has(PV_DESK_CHOICES) &&
                            view.drawn && view.choices.count == 2 && app.interaction == nil &&
                            app.gesture.pendingTouch == nil && !app.gesture.isDown && !panel.isVisible &&
                            panel.canBecomeKey == keyboard && !panel.isKeyWindow && !panel.canBecomeMain &&
                            panel.styleMask.contains(.nonactivatingPanel) && NSApp.keyWindow == nil &&
                            !NSApp.isActive && !r.source.input.keyChanged, "双击与单击互斥、选项或焦点错误")
                try checkProactiveView(view)
                return view
            }

            try r.run(1600)
            app.desk.reset()
            try r.tap(twice: true)
            try r.check(app.interaction != nil && app.dialogue.view == nil && app.gesture.pendingTouch == nil,
                        "无情境时旧互动不可用")
            app.closeInteraction()
            app.checkCoverage()
            let question = try ask()
            let ticket = r.state.token
            record()
            if size == 96 { try recordDeskBubble(question, name: prefix + "-ask") }
            let late = question.choices[0].actionHandler
            let option = size == 96 ? 0 : 1
            try r.check(question.choices[option].accessibilityPerformPress(), "未提交气泡选项")
            let reply = try require(app.dialogue.view, "换票后无答语")
            try checkProactiveView(reply)
            let renewed = r.state.token
            try r.check(renewed != 0 && renewed != ticket && r.state.phase == PV_DESK_REPLY &&
                        reply !== question && reply.choices.isEmpty && reply.drawn &&
                        !question.choices[option].accessibilityPerformPress() && question.window == nil &&
                        reply.line.text != question.line.text, "换票、正文或旧选项失效错误")
            record()
            if size == 96 { try recordDeskBubble(reply, name: prefix + "-reply") }
            late?()
            let stale = r.engine.desk(PV_DESK_FIRST, token: ticket)
            try r.check(stale == PV_PACK_REJECTED && r.state.token == renewed && app.dialogue.view === reply,
                        "旧票影响新气泡")
            record()
            app.desk.reset()
            try r.check(r.state.token == 0 && !r.state.has(PV_DESK_CONTEXT | PV_DESK_SAFE) &&
                        app.dialogue.view == nil && reply.window == nil &&
                        r.engine.desk(PV_DESK_DISMISS, token: renewed) == PV_PACK_REJECTED, "RESET 泄漏气泡")
            record()
            deskProof.report["dialog"] = trace
            deskProof.report["stale"] = stale
            app.checkCoverage()
            let ignored = try ask()
            try r.run(11_999)
            try r.check(r.state.phase == PV_DESK_QUESTION && r.state.token != 0, "问句提前关闭")
            try r.run(1)
            try r.check(r.state.token == 0 && app.dialogue.panel == nil && ignored.window == nil &&
                        ignored.buttons.allSatisfy { !$0.isEnabled }, "无人回应没有收起")
            let interrupted = try ask(keyboard: true)
            let keyPanel = try require(app.dialogue.panel, "缺少键盘气泡")
            try r.check(keyPanel.firstResponder === interrupted.choices[0], "首个选项未接收键盘")
            try helpKey(48, keyPanel, equivalent: true)
            try r.check(keyPanel.firstResponder === interrupted.choices[1], "Tab 未切至第二项")
            try helpKey(48, keyPanel, shift: true, equivalent: true)
            try r.check(keyPanel.firstResponder === interrupted.choices[0], "Shift-Tab 未回到首项")
            try helpKey(36, keyPanel, equivalent: true)
            try r.check(r.state.phase == PV_DESK_REPLY && app.dialogue.view?.choices.count == 0, "回车未答复")
            try r.run(3999)
            try r.check(r.state.phase == PV_DESK_REPLY && r.state.token != 0, "答语提前关闭")
            try r.run(1)
            try r.check(app.dialogue.panel == nil && r.state.token == 0, "答语超时未收起")
            _ = try ask(keyboard: true)
            let replyPanel = try require(app.dialogue.panel, "缺少键盘气泡")
            try helpKey(53, replyPanel, equivalent: true)
            try r.check(app.dialogue.panel == nil && r.state.token == 0, "Esc 未关闭")
            let cut = try ask()
            let abandoned = r.state.token
            r.source.reliable = false
            app.checkCoverage()
            try r.check(app.dialogue.panel == nil && r.state.token == 0 &&
                        !cut.choices[0].accessibilityPerformPress() &&
                        r.engine.desk(PV_DESK_SECOND, token: abandoned) == PV_PACK_REJECTED, "失样后仍可回应")
            try r.check(!r.source.input.keyChanged && !NSApp.isActive && NSApp.keyWindow == nil, "离屏取得焦点")
        }
        for key in ["reset", "timeout", "interrupt", "focus"] { deskProof.report[key] = true }
    }
}
