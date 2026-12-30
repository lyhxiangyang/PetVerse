import AppKit

extension SelfTest {
    // Only the filesystem root, clocks, display observations and process exit are
    // substituted. This uses the regular launch, controls and SINGLE store.
    func coldStart(_ file: URL, root: URL, fixture: TalkFixture, display: Desktop? = nil,
                   quit: @escaping () -> Void = {}) -> LocalLaunch {
        let session = LocalLaunch(file: file, root: root, fixedDisplay: display ?? base, signals: fixture.signals,
                                  snapshot: { _ in .init(windows: fixture.cover, reliable: fixture.reliable) },
                                  uptime: { fixture.clock.uptime }, calendarClock: fixture.clock.calendar, quit: quit)
        session.start()
        return session
    }

    func testAdoption(in temp: URL) throws {
        let root = try require(Bundle.main.resourceURL, "缺少内置角色目录")
        let dir = temp.appendingPathComponent("首次领养")
        let fm = FileManager.default
        for url in [dir, output.appendingPathComponent("adoption"), output.appendingPathComponent("adoption/extra")] {
            try fm.createDirectory(at: url, withIntermediateDirectories: true)
        }
        try checkChooser(dir.appendingPathComponent("取消.sqlite3"), root: root)
        try checkCardKeys(dir.appendingPathComponent("键盘.sqlite3"), root: root)
        try checkQuietChooser(dir.appendingPathComponent("静默.sqlite3"), root: root)
        var packs: [String] = []
        for (index, role) in Builtin.allCases.enumerated() {
            for custom in [false, true] {
                let file = dir.appendingPathComponent("\(role.directory)-\(custom)").appendingPathComponent(LocalLaunch.profileName)
                try expect(file.lastPathComponent == "profiles-0.17.sqlite3", "正式新档路径错误")
                let name = custom ? "同名伙伴" : (role == .starmoon ? "星月" : "晴芽")
                let id = try saveFirst(file, root: root, role: role, index: index, name: custom ? name : "")
                if !custom { packs.append(id.packID) }
                try restoreFirst(file, root: root, expected: id, name: name)
            }
        }
        try expect(packs == Builtin.allCases.map(\.rawValue) && Set(packs).count == 2, "未覆盖两个正式包")
        try checkAdoptionFailures(in: dir, root: root)
        facts["adoption"] = [
            "mode": PV_OPEN_SINGLE, "packs": packs, "initial_empty": true, "cancel_clean": true,
            "can_repick": true, "keyboard": true, "default_names": true, "custom_names": true,
            "reopened": true, "preferences": true, "single_only": true, "wrong_pack_rejected": true,
            "preview_isolated": true, "silent_start": true
        ] as [String: Any]
    }

    private func checkChooser(_ file: URL, root: URL) throws {
        var exits = 0
        let launch = coldStart(file, root: root, fixture: TalkFixture(), quit: { exits += 1 })
        defer { launch.stop() }
        let page = try require(launch.form, "空档未进入初遇")
        let panel = try require(launch.panel, "缺少初遇窗")
        try expect(launch.ready && launch.desktop == nil && !panel.isVisible && page.cards.count == 2 &&
                   page.selected == nil && !page.confirm.isEnabled && page.confirm.title == "确认领养" &&
                   page.cards.allSatisfy { !$0.chosen && $0.accessibilityLabel() == $0.title + "，" + $0.caption } &&
                   page.subviews.compactMap { ($0 as? NSTextField)?.stringValue }.contains("领养后暂时不能更换伙伴"),
                   "初遇默认选择、读屏或确认状态错误")
        try checkLayout(page)
        let welcome = try capture(page)
        try write(welcome, "adoption/welcome")
        try pageKey(36, in: panel)
        page.confirm.performClick(nil)
        try expect(launch.form === page && launch.desktop == nil && page.selected == nil &&
                   !FileManager.default.fileExists(atPath: file.path), "未选时回车或确认写入了档案")
        try expect(panel.makeFirstResponder(page.cards[0]), "星月不能接收键盘焦点")
        try pageKey(49, in: panel)
        try expect(page.cards[0].chosen && page.confirm.title == "领养星月" && page.confirm.isEnabled,
                   "空格没有只选择星月")
        try expect(page.nameField.placeholderAttributedString?.string.contains("星月") == true, "星月占位名错误")
        let moon = try capture(page)
        try write(moon, "adoption/starmoon")
        try export(page, "adoption/extra/dark", dark: true)
        try pageKey(48, in: panel)
        try expect(panel.firstResponder === page.cards[1] && page.cards[0].chosen, "焦点移动改变选择")
        try pageKey(49, in: panel)
        try expect(page.cards[1].chosen && !page.cards[0].chosen && page.confirm.title == "领养晴芽" &&
                   page.nameField.placeholderAttributedString?.string.contains("晴芽") == true, "不能改选晴芽")
        let rain = try capture(page)
        try write(rain, "adoption/qingya")
        for pair in [(welcome, moon), (welcome, rain), (moon, rain)] {
            try expect(pair.0.size == pair.1.size && pair.0.tiffRepresentation != pair.1.tiffRepresentation,
                       "初遇选态未实际绘制或窗体变形")
        }
        try pageKey(48, in: panel)
        let editor = try require(page.nameField.currentEditor() as? NSTextView, "Tab 未到昵称框")
        editor.setMarkedText("qing", selectedRange: NSRange(location: 4, length: 0),
                             replacementRange: NSRange(location: NSNotFound, length: 0))
        page.confirm.performClick(nil)
        try expect(editor.hasMarkedText() && launch.desktop == nil, "输入法组字时意外确认")
        editor.unmarkText()
        try expect(panel.makeFirstResponder(page.confirm), "确认按钮未接收焦点")
        for name in [String(repeating: "甲", count: 25), "不\n允"] {
            page.nameField.stringValue = name
            try pageKey(36, in: panel)
            try expect(launch.form === page && !page.problem.isEmpty && page.nameField.stringValue == name &&
                       page.confirm.isEnabled && !FileManager.default.fileExists(atPath: file.path),
                       "无效输入写档或失败清空输入")
            try expect(panel.makeFirstResponder(page.confirm), "校验后不能重新聚焦确认按钮")
        }
        page.nameField.stringValue = "保留"
        page.cards[0].performClick(nil)
        launch.reopen()
        try expect(page.nameField.stringValue == "保留" && launch.panel === panel && page.cards[0].chosen,
                   "改选或重开覆盖昵称")
        try pageKey(53, in: panel)
        try expect(exits == 1 && launch.form == nil && !FileManager.default.fileExists(atPath: file.path),
                   "取消初遇未退出或建库")
        let narrow = Desktop(top: 500, displays: [.init(id: 1, frame: CGRect(x: 0, y: 0, width: 318, height: 500),
                                                       usable: CGRect(x: 0, y: 20, width: 318, height: 406))])
        let compact = coldStart(file, root: root, fixture: TalkFixture(), display: narrow, quit: { exits += 1 })
        let form = try require(compact.form, "窄窗未展示")
        try expect(form.compact && form.bounds.size == CGSize(width: 318, height: 406), "窄窗内容溢出")
        try sendButtonAction(form.cards[1])
        try checkLayout(form)
        try export(form, "adoption/compact")
        try export(form, "adoption/extra/compact-dark", dark: true, scale: 1)
        try sendButtonAction(form.dismiss)
        try expect(exits == 2 && !FileManager.default.fileExists(atPath: file.path), "关闭按钮未干净退出")
    }

    private func checkCardKeys(_ file: URL, root: URL) throws {
        var exits = 0
        let launch = coldStart(file, root: root, fixture: TalkFixture(), quit: { exits += 1 })
        defer { launch.stop() }
        let page = try require(launch.form, "缺少键盘初遇页")
        let panel = try require(launch.panel, "缺少键盘初遇窗")
        try expect(!panel.isVisible, "键盘初遇窗不应可见")
        func press(_ key: UInt16, back: Bool = false, repeating: Bool = false) throws {
            let chars = key == 48 ? "\t" : key == 76 ? "\u{3}" : "\r"
            var flags: NSEvent.ModifierFlags = key == 76 ? [.numericPad] : []
            if back { flags.insert(.shift) }
            let event = try require(NSEvent.keyEvent(with: .keyDown, location: .zero, modifierFlags: flags,
                                                     timestamp: 0, windowNumber: panel.windowNumber, context: nil,
                                                     characters: chars, charactersIgnoringModifiers: chars,
                                                     isARepeat: repeating, keyCode: key), "不能构造初遇按键")
            let composing = (panel.firstResponder as? NSTextView)?.hasMarkedText() == true
            let handled = panel.performKeyEquivalent(with: event)
            try expect(handled || composing, "初遇窗未处理按键")
        }
        func unwritten() -> Bool {
            launch.form === page && launch.desktop == nil && exits == 0 &&
                !FileManager.default.fileExists(atPath: file.path)
        }
        try expect(panel.makeFirstResponder(page.nameField), "空档昵称框未接收焦点")
        try press(36)
        try press(76)
        try expect(unwritten() && page.selected == nil && !page.confirm.isEnabled, "未选时昵称框回车领养")
        try expect(panel.makeFirstResponder(page.cards[0]), "星月未接收焦点")
        try pageKey(49, in: panel)
        for key: UInt16 in [36, 76] {
            for index in [1, 0] {
                let target = page.cards[index], other = page.cards[1-index]
                try press(48, back: index == 0)
                try expect(panel.firstResponder === target && other.chosen && !target.chosen,
                           "Tab 移动焦点时不应改选")
                try press(key)
                try expect(unwritten() && panel.firstResponder === target && target.chosen && !other.chosen,
                           "卡片回车未仅选择焦点角色，或误领了上一位")
                try press(key)
                try press(key, repeating: true)
                try expect(unwritten() && target.chosen && !other.chosen, "卡片连续回车或长按直接领养")
            }
        }
        try expect(panel.makeFirstResponder(nil), "不能清除控件焦点")
        try press(36)
        try press(76)
        try expect(unwritten() && page.cards[0].chosen, "无焦点回车提交了当前选择")
        for control in [page.confirm, page.nameField] as [NSView] {
            try expect(panel.makeFirstResponder(control), "提交控件未接收焦点")
            try press(36, repeating: true)
            try press(76, repeating: true)
            try expect(unwritten(), "自动重复键不应触发提交")
        }
        let editor = try require(page.nameField.currentEditor() as? NSTextView, "昵称框缺少编辑器")
        editor.setMarkedText("xing", selectedRange: NSRange(location: 4, length: 0),
                             replacementRange: NSRange(location: NSNotFound, length: 0))
        try press(36)
        try press(76)
        try expect(unwritten() && editor.hasMarkedText(), "组字期间的回车被领养页截获")
        editor.unmarkText()
        try expect(panel.makeFirstResponder(page.dismiss), "关闭按钮未接收焦点")
        try press(76)
        try expect(exits == 1 && launch.form == nil && launch.desktop == nil &&
                   !FileManager.default.fileExists(atPath: file.path), "关闭按钮回车未仅取消")

        for key: UInt16 in [36, 76] {
            let store = file.deletingLastPathComponent().appendingPathComponent("昵称-\(key).sqlite3")
            let fresh = coldStart(store, root: root, fixture: TalkFixture())
            defer { fresh.stop() }
            let form = try require(fresh.form, "昵称回车测试缺少初遇页")
            let window = try require(fresh.panel, "昵称回车测试缺少初遇窗")
            try sendButtonAction(form.cards[1])
            try expect(window.makeFirstResponder(form.nameField), "昵称框未接收焦点")
            let field = try require(form.nameField.currentEditor() as? NSTextView, "缺少昵称编辑器")
            field.string = "小雨"
            try pageKey(key, in: window)
            let id = try Engine.localIdentity(store)
            try expect(fresh.form == nil && fresh.desktop?.engine.name == "小雨" &&
                       id?.packID == Builtin.qingya.rawValue && fresh.desktop?.engine.identity == id,
                       "昵称框回车未提交正确的昵称与身份")
        }
    }

    private func checkLayout(_ page: AdoptionView) throws {
        for (i, control) in page.controls.enumerated() {
            try expect(page.bounds.contains(control.frame) &&
                       !page.controls.dropFirst(i+1).contains(where: { control.frame.intersects($0.frame) }),
                       "初遇控件越界或重叠")
        }
        for case let label as NSTextField in page.subviews where !label.isEditable && !label.isHidden {
            try expect(page.bounds.contains(label.frame) && label.intrinsicContentSize.width <= label.frame.width + 1,
                       "初遇标签被截断")
        }
    }

    private func checkQuietChooser(_ file: URL, root: URL) throws {
        let f = TalkFixture()
        let full = PvWindow(id: 9, left: 0, top: 0, right: 1200, bottom: 800)
        f.cover = [full]
        let launch = coldStart(file, root: root, fixture: f)
        defer { launch.stop() }
        try expect(!launch.ready && launch.panel == nil, "全屏启动弹出初遇")
        f.cover = []
        f.gate = PV_PRO_BLOCKED
        launch.reopen()
        try expect(!launch.ready && launch.panel == nil, "锁定时重开初遇")
        f.gate = PV_PRO_UNAVAILABLE
        launch.environmentChanged(Notification(name: NSWorkspace.sessionDidBecomeActiveNotification))
        let page = try require(launch.form, "解锁后未展示初遇")
        page.nameField.stringValue = "等一等"
        try sendButtonAction(page.cards[1])
        launch.environmentChanged(Notification(name: NSWorkspace.sessionDidResignActiveNotification))
        launch.environmentChanged(Notification(name: NSWorkspace.screensDidSleepNotification))
        launch.environmentChanged(Notification(name: NSWorkspace.sessionDidBecomeActiveNotification))
        try expect(!launch.ready, "熄屏时解锁提前展示")
        try sendButtonAction(page.confirm)
        launch.environmentChanged(Notification(name: NSWorkspace.screensDidWakeNotification))
        try expect(launch.ready && launch.form === page && page.nameField.stringValue == "等一等" &&
                   page.cards[1].chosen && launch.desktop == nil && f.idleReads == 0 &&
                   !FileManager.default.fileExists(atPath: file.path), "静默期抢先领养、读取空闲或丢失输入")
        f.cover = [full]
        try sendButtonAction(page.confirm)
        try expect(launch.desktop == nil && !FileManager.default.fileExists(atPath: file.path),
                   "未收到空间通知时确认未检查全屏")
        let unplugged = coldStart(file, root: root, fixture: f, display: Desktop(top: 0, displays: []))
        try expect(!unplugged.ready && unplugged.panel == nil, "无可用显示器时展示了初遇")
        unplugged.stop()
    }
}
