import AppKit

extension SelfTest {
    func checkDeskQuit(in temp: URL) throws {
        var counts = [String: Int]()
        var promptFacts = [String: Any]()
        for mode in ["saved", "failed-enable", "cancel", "escape", "close", "exit", "retry", "system", "noninteractive"] {
            let file = try deskIndividual(in: temp, seed: 4)
            let writer = TestWriter(file)
            var prompts = 0, alertOK = true, eventOK = true, locked = false
            do {
                let r = try DeskRun(self, file: file)
                let app = r.app, epoch = r.engine.epoch
                defer { app.stop() }
                if mode != "noninteractive" {
                    app.replayQuit = { [weak app] alert in
                        prompts += 1
                        alertOK = alertOK && alert.messageText == "这次更改还没保存。" &&
                            alert.informativeText == "现在退出，重开时可能恢复之前的记忆和授权。" &&
                            alert.buttons.map(\.title) == ["暂不退出", "仍然退出"] &&
                            alert.buttons[0].keyEquivalent == "\r" && alert.buttons[1].keyEquivalent.isEmpty &&
                            alert.buttons[1].hasDestructiveAction && !alert.window.isVisible &&
                            alert.window.initialFirstResponder === alert.buttons[0] && !NSApp.isActive
                        if mode == "cancel" {
                            promptFacts["title"] = alert.messageText
                            promptFacts["message"] = alert.informativeText
                            promptFacts["buttons"] = alert.buttons.map(\.title)
                            promptFacts["return"] = alert.buttons.first(where: { $0.keyEquivalent == "\r" })?.title
                            promptFacts["visible"] = alert.window.isVisible
                        }
                        // A repeated quit in the alert's nested event loop must do nothing.
                        app?.quit()
                        if mode == "cancel" { return .alertFirstButtonReturn }
                        if mode == "escape" {
                            guard let key = NSEvent.keyEvent(with: .keyDown, location: .zero, modifierFlags: [],
                                timestamp: 100, windowNumber: alert.window.windowNumber, context: nil,
                                characters: "\u{1b}", charactersIgnoringModifiers: "\u{1b}",
                                isARepeat: false, keyCode: 53) else { eventOK = false; return .cancel }
                            eventOK = alert.window.performKeyEquivalent(with: key)
                            promptFacts["escape_handled"] = eventOK
                        }
                        if mode == "close" { alert.window.performClose(nil) }
                        // Force a late affirmative response after Esc/close.
                        // Cancellation has to take precedence over this.
                        return .alertSecondButtonReturn
                    }
                }
                let page = try openDeskBook(r, page: .memory)
                let memory = try require(page.view.memory, "缺少记忆按钮")
                if mode == "failed-enable" {
                    locked = writer.lock()
                    try r.check(locked, "无法锁定失败授权")
                }
                memory.performClick(nil)
                if mode != "failed-enable" {
                    try require(page.view.share, "缺少展示按钮").performClick(nil)
                    page.view.correction[2].performClick(nil)
                    try r.check(r.state.options == PV_DESK_DEFAULT | PV_DESK_MEMORY | PV_DESK_SHARE &&
                                r.state.correction == PV_DESK_PLAY, "退出写锁前无已保存授权")
                    if mode != "saved" {
                        locked = writer.lock()
                        try r.check(locked, "退出测试加锁失败")
                        if mode == "escape" {
                            try require(page.view.share, "缺少撤销展示按钮").performClick(nil)
                        } else if mode == "close" {
                            let clear = try require(page.view.forget, "缺少清除记忆按钮")
                            clear.performClick(nil)
                            clear.performClick(nil)
                        } else { memory.performClick(nil) }
                        try r.check(app.desk.privacyNeedsSave && r.state.has(PV_DESK_DIRTY) &&
                                    app.desk.displayPreference == PV_DESK_AUTO, "没有识别会话内撤销")
                    }
                }
                let keyPath = mode == "escape" || mode == "close"
                if !keyPath { try helpKey(53, page.panel) }
                try r.check(prompts == 0 && r.engine.hostFlags == 0, "仅关面板就请求退出")
                if mode == "retry" {
                    try r.check(writer.unlock(), "退出前释锁失败")
                    locked = false
                }
                let before = r.state
                if mode == "system" { app.stop() }
                else if keyPath {
                    for repeated in [true, false] {
                        let event = try require(NSEvent.keyEvent(with: .keyDown, location: .zero, modifierFlags: .command,
                            timestamp: 100, windowNumber: page.panel.windowNumber, context: nil, characters: "q",
                            charactersIgnoringModifiers: "q", isARepeat: repeated, keyCode: 12), "合成 ⌘Q 失败")
                        try r.check(page.panel.performKeyEquivalent(with: event) && prompts == (repeated ? 0 : 1),
                                    "⌘Q 或长按重复触发退出")
                    }
                } else { try menu("退出 PetVerse", on: app, bar: mode == "cancel") }
                let stayed = ["cancel", "escape", "close"].contains(mode)
                let expectedCount = stayed || mode == "exit" ? 1 : 0
                try r.check(alertOK && eventOK && prompts == expectedCount,
                            "退出提示文案、默认项、Esc 或次数错误 \(mode) \(prompts) \(alertOK) \(eventOK)")
                if stayed {
                    try r.check(r.engine.hostFlags == 0 && app.accepts(epoch) && r.state.options == before.options &&
                                r.state.correction == before.correction && app.desk.privacyNeedsSave &&
                                app.desk.displayPreference == PV_DESK_AUTO && (!keyPath || app.book?.view === page.view),
                                "取消退出销毁会话或恢复旧记忆 \(mode)")
                    if keyPath { try helpKey(53, page.panel) }
                    let resumed = try openDeskBook(r, page: .memory)
                    try r.check(resumed.view.status.stringValue.contains("未保存") && prompts == 1,
                                "取消后无法继续当前会话")
                    try r.check(writer.unlock(), "取消后解锁失败")
                    locked = false
                    app.quit()
                    try r.check(prompts == 1, "成功补存后仍询问退出")
                }
                let samples = r.source.clock.samples
                app.stop()
                app.quit()
                try r.check(r.engine.hostFlags == PV_HOST_EXIT && !app.accepts(epoch) &&
                            r.source.clock.samples == samples && prompts == expectedCount,
                            "退出后重复 EXIT 或再次询问 \(mode)")
            }
            if locked { try expect(writer.unlock(), "无法释放虚构档案锁") }
            let saved = try DeskRun(self, file: file)
            defer { saved.app.stop() }
            let normal = PV_DESK_DEFAULT, memory = normal | PV_DESK_MEMORY, shared = memory | PV_DESK_SHARE
            let recovery = ["exit", "noninteractive", "system", "saved"].contains(mode)
            let expected = recovery || mode == "close" ? shared : (mode == "escape" ? memory : normal)
            try saved.check(saved.state.options == expected && !saved.state.has(PV_DESK_DIRTY) &&
                            saved.state.correction == (recovery || mode == "escape" ? PV_DESK_PLAY : PV_DESK_AUTO),
                            "退出重开与实际补存不符 \(mode)")
            counts[mode] = prompts
        }
        promptFacts["prompts"] = counts
        deskProof.extra["quit-\(art.pack.text(PV_TEXT_DISPLAY_NAME))"] = promptFacts
    }
}
