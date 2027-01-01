import AppKit

extension SelfTest {
    func checkDeskKeys(in temp: URL, role: Builtin) throws {
        let r = try DeskRun(self, file: temp.appendingPathComponent(UUID().uuidString + ".sqlite3"))
        defer { r.app.stop() }
        let app = r.app
        let first = try openDeskBook(r, page: .memory)
        let key = try require(first.view.memory, "缺少首项")
        let original = first.view.action
        var toggles = 0, closes = 0
        first.view.action = { command in
            switch command {
            case .consent: toggles += 1
            case .close: closes += 1
            default: break
            }
            original?(command)
        }
        let p = first.panel
        func event(_ code: UInt16, flags: NSEvent.ModifierFlags = []) throws -> NSEvent {
            let s = [36: "\r", 48: "\t", 53: "\u{1b}"][Int(code)] ?? " "
            return try require(NSEvent.keyEvent(with: .keyDown, location: .zero, modifierFlags: flags,
                timestamp: r.engine.uptime(), windowNumber: p.windowNumber, context: nil, characters: s,
                charactersIgnoringModifiers: s, isARepeat: false, keyCode: code), "缺少面板合成按键")
        }
        let enter = try event(36), esc = try event(53), tab = try event(48)
        var bypass = 0
        for flag: NSEvent.ModifierFlags in [.shift, .command, .control, .option] {
            for code: UInt16 in [36, 49, 53] {
                let e = try event(code, flags: flag)
                try r.check(!p.performKeyEquivalent(with: e), "截获了带修饰键的 \(code)")
                bypass += 1
            }
        }
        // The book itself has no text entry. Add an owned marked editor so
        // the same first-responder condition as an IME can be tested offline.
        let editor = NSTextView(frame: CGRect(x: 0, y: 0, width: 90, height: 24))
        first.view.addSubview(editor)
        try r.check(p.makeFirstResponder(editor), "组字夹具未成为第一响应者")
        editor.setMarkedText("xing", selectedRange: NSRange(location: 4, length: 0),
                             replacementRange: NSRange(location: NSNotFound, length: 0))
        for e in [enter, esc, tab] {
            try r.check(editor.hasMarkedText() && !p.performKeyEquivalent(with: e) &&
                        p.firstResponder === editor && app.book?.view === first.view, "组字时按钮抢占按键")
        }
        editor.unmarkText()
        editor.removeFromSuperview()
        try r.check(p.makeFirstResponder(key) && closes == 0 && toggles == 0, "未恢复第一响应者")
        p.sendEvent(enter)
        try helpKey(36, p, equivalent: true, repeatKey: true)
        try r.check(toggles == 1 && key.state == .on && r.state.options == PV_DESK_DEFAULT | PV_DESK_MEMORY,
                    "回车重复授权或未授权")
        try helpKey(53, p, repeatKey: true)
        try r.check(closes == 0 && app.book != nil, "按住 Esc 连带关闭新面板")
        try r.check(p.performKeyEquivalent(with: esc) && closes == 1 && app.book == nil && p.contentView == nil &&
                    !p.performKeyEquivalent(with: esc) && !p.performKeyEquivalent(with: enter),
                    "关窗后仍拦截按键或多次执行关闭回调")
        let next = try openDeskBook(r, page: .collection)
        try r.check(next.panel.firstResponder === next.view.explore &&
                    !next.panel.performKeyEquivalent(with: enter) && !next.panel.performKeyEquivalent(with: esc) &&
                    !r.state.has(PV_DESK_PENDING) && app.book?.view === next.view, "旧面板按键传到收藏页")
        app.openBook(.memory)
        let last = try require(app.book, "收藏切记忆失败")
        try r.check(next.panel.contentView == nil && next.view.controls.allSatisfy { !$0.isEnabled } &&
                    last.panel.firstResponder === last.view.memory && last.view.memory?.state == .on &&
                    !next.panel.performKeyEquivalent(with: tab), "面板替换后焦点或授权错误")
        app.showProfile(.help)
        let help = try require(app.profile, "帮助未接手焦点")
        try r.check(app.book == nil && last.panel.contentView == nil && !help.panel.isVisible &&
                    !help.panel.isKeyWindow && !NSApp.isActive && NSApp.keyWindow == nil,
                    "帮助未接手或请求了系统焦点")
        app.openBook(.collection)
        try r.check(app.profile == nil && app.book?.panel.firstResponder === app.book?.view.explore &&
                    toggles == 1 && closes == 1 && r.state.options == PV_DESK_DEFAULT | PV_DESK_MEMORY,
                    "帮助交回后焦点或授权错误")
        deskProof.extra["page-keys-\(role.directory)"] = ["toggle": toggles, "close": closes,
                                                          "modifiers_bypassed": bypass]
    }
}
