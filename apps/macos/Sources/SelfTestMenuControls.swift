import AppKit

extension SelfTest {
    /// The only substitutes are the status button's host (no real status
    /// item), the clock and the system popup loop. The view, actions, menu,
    /// delegate, nested menus and selectors belong to the running controller.
    func nativeMenu(_ app: DesktopController, bar: Bool, _ inspect: (NSMenu) throws -> Void) throws {
        try expect(app.offscreen && app.replayManagement == nil, "菜单回放重入")
        try withoutActuallyEscaping(inspect) { body in
            var result: Result<Void, Error>?
            app.replayManagement = { root in
                result = Result {
                    try self.expect(app.menuVisit?.root === root && app.menuVisit?.keyboard == false &&
                                    app.busy && root.delegate === app && !root.autoenablesItems,
                                    "管理菜单没有独立的原生跟踪作用域")
                    root.delegate?.menuWillOpen?(root)
                    try body(root)
                    root.delegate?.menuDidClose?(root)
                }
            }
            defer { app.replayManagement = nil }
            if bar {
                let button = NSButton(frame: NSRect(x: 0, y: 0, width: 24, height: 24))
                app.bindStatusAction(button)
                let action = try require(button.action, "月亮入口未注册目标")
                try expect(button.target === app && button.sendAction(action, to: button.target), "状态按钮未响应")
            } else {
                let pet = app.pet
                let at = try require((0..<Int(pet.bounds.height)).map {
                    CGPoint(x: pet.bounds.midX, y: CGFloat($0) + 0.5)
                }.first { pet.containsBody($0) }, "没有可右击的实体")
                let event = try require(NSEvent.mouseEvent(with: .rightMouseDown, location: pet.convert(at, to: nil),
                    modifierFlags: [], timestamp: app.engine.uptime(), windowNumber: app.panel.windowNumber,
                    context: nil, eventNumber: 19, clickCount: 1, pressure: 1), "缺少右击事件")
                pet.rightMouseDown(with: event)
            }
            let captured = try require(result, "月亮或右键没有经过管理入口")
            try captured.get()
            try expect(app.menuVisit == nil, "管理跟踪未结束")
        }
    }

    func menuRows(_ root: NSMenu) -> [[String: Any]] {
        root.items.map { item in
            ["title": item.title, "enabled": item.isEnabled, "checked": item.state == .on,
             "separator": item.isSeparatorItem, "children": item.submenu.map(menuRows) ?? []]
        }
    }

    @discardableResult
    func checkManagement(_ root: NSMenu, _ app: DesktopController, bar: Bool, hidden: Bool = false) throws -> [String] {
        let preview = app.engine.preview
        let expected = (preview ? [] : ["查看身份卡…"]) + ["改名…", "设置",
            app.engine.frame.paused == 0 ? "暂停自主活动" : "恢复自主活动", "手势帮助", "找回桌宠",
            preview ? "结束预览" : "退出 PetVerse"]
        let visible = root.items.filter { !$0.isSeparatorItem }
        let names = visible.map(\.title)
        try expect(names == expected && root.items.count == names.count + 1 &&
                   root.items[names.count - 1].isSeparatorItem && visible.allSatisfy { !$0.isHidden } &&
                   visible.filter { $0.submenu != nil }.map(\.title) == ["设置"] &&
                   visible.last?.keyEquivalent == (bar ? "q" : ""), "管理菜单层级、顺序或快捷键错误 \(names)")
        for row in visible {
            let dialog = ["查看身份卡…","改名…","手势帮助"].contains(row.title)
            try expect(row.isEnabled == (!hidden || !dialog) &&
                       (row.submenu != nil || (row.action != nil && row.target === app)), "管理项状态错误 \(row.title)")
        }
        let settings = try require(root.item(withTitle: "设置")?.submenu, "缺少设置")
        let choices = settings.items.filter { !$0.isSeparatorItem }
        let talk = choices.first { $0.title == "主动交流" }?.submenu
        let showTalk = app.engine.proactive.hasExamples || (!preview && app.engine.proactive.available)
        try expect((talk != nil) == showTalk && choices.map(\.title) ==
                   ["标准大小（96 点）","大一些（104 点）","减弱动效"] + (showTalk ? ["主动交流"] : []) +
                   (app.engine.mode == PV_OPEN_SINGLE && app.desk.enabled ? ["桌面陪伴", "探索收藏…", "陪伴记忆…"] : []) &&
                   choices[0].state == (app.engine.frame.size == 96 ? .on : .off) &&
                   choices[1].state == (app.engine.frame.size == 104 ? .on : .off) &&
                   choices[2].state == (app.engine.frame.reduced == 0 ? .off : .on), "设置有越权子项或错误勾选")
        if let talk {
            let permissions = ["允许主动说话","参考本机空闲时长","允许晚安（21–23 点）","保持静音"]
            try expect(talk.items.filter { $0.action != nil }.map(\.title) ==
                       (preview ? [] : permissions) + ["看看示例"] &&
                       talk.item(withTitle: "看看示例")?.isEnabled == !hidden &&
                       talk.items.allSatisfy { $0.submenu == nil }, "主动交流管理范围或示例入口错误")
        }
        return names
    }

    func helpKey(_ key: UInt16, _ panel: ActionPanel, shift: Bool = false, equivalent: Bool = false,
                 repeatKey: Bool = false) throws {
        let character = [48: "\t", 49: " ", 36: "\r", 76: "\r", 53: "\u{1b}"][Int(key)] ?? ""
        let event = try require(NSEvent.keyEvent(with: .keyDown, location: .zero, modifierFlags: shift ? [.shift] : [],
            timestamp: 100, windowNumber: panel.windowNumber, context: nil, characters: character,
            charactersIgnoringModifiers: character, isARepeat: repeatKey, keyCode: key), "离屏按键失败")
        try expect(!panel.isVisible, "只允许向未显示的帮助投递")
        if equivalent { try expect(panel.performKeyEquivalent(with: event), "帮助按键没有被当前面板接收") }
        else { panel.sendEvent(event) }
    }

    func checkGuide(_ app: DesktopController, outputName: String, width: Int) throws -> [String: Any] {
        let help = try require(app.profile, "缺少手势帮助")
        let card = help.view, panel = help.panel
        let keyboard = try require(card.keyboard, "帮助面板缺少次要入口")
        let scroll = try require(card.guide, "帮助缺少可阅读文案")
        let body = try require(scroll.documentView?.subviews.compactMap { $0 as? NSTextField }.first, "正文缺失")
        let fields = card.subviews.compactMap { $0 as? NSTextField }
        let text = body.stringValue
        let guide = app.engine.speech.help
        let keys: [NSButton] = [card.confirm, keyboard, card.dismissButton]
        print("guide \(outputName) size=\(card.bounds.size) title=\(panel.title) portrait=\(card.guidePortrait) buttons=\(keys.map(\.frame))")
        try expect(card.bounds.contains(card.guidePortrait) && !scroll.frame.intersects(card.guidePortrait) &&
                   (card.singlePage ? card.guidePortrait.width == 34 : card.guidePortrait.width == 68) &&
                   fields.allSatisfy { !$0.frame.intersects(card.guidePortrait) } &&
                   keys.allSatisfy { !$0.frame.intersects(card.guidePortrait) }, "小像与标题、按钮或正文相交")
        try expect(card.mode == .help && card.bounds.width == CGFloat(width) &&
                   panel.title == "手势帮助" && fields.contains { $0.stringValue == panel.title } &&
                   panel.firstResponder === card.confirm && keyboard.acceptsFirstResponder &&
                   keyboard.title == "键盘操作…" && keyboard.accessibilityLabel() == keyboard.title &&
                   keyboard.accessibilityHelp() == "用键盘聊天、触碰或玩耍" &&
                   keyboard.accessibilityRole() == .button && keyboard.focusRingType == .exterior &&
                   keys.map(\.title) == ["知道了","键盘操作…","关闭"] && keys.allSatisfy(\.isEnabled) &&
                   card.confirm.nextKeyView === keyboard && keyboard.nextKeyView === card.dismissButton &&
                   card.dismissButton.nextKeyView === card.confirm, "标题、按钮、初始焦点或读屏资料错误")
        try expect(app.pet.accessibilityHelp() == guide && !guide.contains("一起玩") && !guide.contains("右键选") &&
                   text.replacingOccurrences(of: "\n", with: "").hasPrefix(guide) &&
                   body.accessibilityValue() == text && scroll.documentVisibleRect.minY == 0 &&
                   body.intrinsicContentSize.height <= body.frame.height, "正文与读屏不一致或没有从首行开始")
        let keyboardIntro = "用方向键选择，回车确认，Esc 退出。键盘不能指定触摸部位。"
        let invitation = "它举手时，键盘操作里可能出现「回应击掌」。"
        try expect(guide.contains(keyboardIntro) &&
                   guide.contains(keyboardIntro + invitation) == app.art.pack.hasInvite &&
                   guide.contains("回应击掌") == app.art.pack.hasInvite &&
                   !app.engine.speech.compact.contains("键盘不能指定") &&
                   !app.engine.speech.compact.contains("回应击掌"), "键盘长说明与实际击掌能力或摘要不符")
        for (i, button) in keys.enumerated() {
            try expect(card.bounds.contains(button.frame) && !scroll.frame.intersects(button.frame) &&
                       !button.isHidden && button.accessibilityLabel() == button.title &&
                       keys.dropFirst(i+1).allSatisfy { !$0.frame.intersects(button.frame) } &&
                       fields.allSatisfy { !$0.frame.intersects(button.frame) }, "帮助按钮遮挡内容或无法访问")
        }
        for label in fields {
            try expect(label.intrinsicContentSize.height <= label.frame.height &&
                       label.intrinsicContentSize.width <= label.frame.width, "帮助摘要截断 \(label.stringValue)")
        }
        var firstHeight: CGFloat = 0
        if app.engine.mode == PV_OPEN_SINGLE {
            let parts = ["碰泡泡帮它托起。","看它敲完，轻点一下，再在亮圈里敲三下。","起跳前摸摸它",
                         "不回应也没关系","双击聊聊天","单击可以摸一摸","等它举起手，再单击回应。"]
            try expect(parts.allSatisfy(guide.contains) && guide.contains("窗沿也能接住") &&
                       !guide.contains("包内表演"), "手势、自然参与或接住说明丢失")
            let end = try require(text.range(of: parts.last!)?.upperBound, "未找到首屏接掌说明")
            let size = NSTextField(wrappingLabelWithString: "")
            size.attributedStringValue = body.attributedStringValue.attributedSubstring(from: NSRange(text.startIndex..<end, in: text))
            size.preferredMaxLayoutWidth = body.preferredMaxLayoutWidth
            firstHeight = size.intrinsicContentSize.height + 3
            try expect(firstHeight <= scroll.documentVisibleRect.height - 18, "手势首屏被底部淡出遮住")
        }
        let image = try capture(card, scale: 2)
        try expect(image.pixelsWide == width * 2 && card.confirm.drawn && card.dismissButton.drawn,
                   "首屏倍率或控件实绘失败")
        try write(image, outputName)
        try helpKey(48, panel)
        try expect(panel.firstResponder === keyboard, "Tab 未到键盘操作")
        try helpKey(48, panel, shift: true, equivalent: true)
        try expect(panel.firstResponder === card.confirm, "Shift+Tab 未回到确认")
        try helpKey(48, panel, shift: true)
        try expect(panel.firstResponder === card.dismissButton, "反向 Tab 未到关闭")
        try helpKey(48, panel, shift: true)
        try expect(panel.firstResponder === keyboard && app.menuVisit == nil, "反向 Tab 打开了操作")
        try helpKey(36, panel, repeatKey: true)
        try expect(app.profile?.view === card, "长按回车误开键盘操作")
        return ["image": outputName + ".png", "size": [image.pixelsWide, image.pixelsHigh], "scale": 2,
                "title": panel.title, "labels": fields.map(\.stringValue), "text": text,
                "portrait": NSStringFromRect(card.guidePortrait), "viewport": NSStringFromRect(scroll.frame), "openingHeight": firstHeight,
                "controls": keys.map { ["title": $0.title, "frame": NSStringFromRect($0.frame),
                                        "name": $0.accessibilityLabel() ?? "", "help": $0.accessibilityHelp() ?? ""] }]
    }
}
