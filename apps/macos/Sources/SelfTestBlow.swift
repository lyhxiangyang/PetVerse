import AppKit

extension SelfTest.LedgeFixture {
    var blowState: PvBubbleState? { engine.bubbleState }

    func checkBlow(_ phase: UInt32, _ round: UInt32? = nil, _ size: UInt32? = nil,
                   line: Int = #line) throws {
        let core = try suite.require(blowState, "无法读取泡泡状态")
        let view = app.bubble.panel?.board.state
        let open = phase != PV_BUBBLE_CLOSED
        try check(core.phase == phase && (round ?? core.round) == core.round && (size ?? core.size_permille) == core.size_permille &&
                  (core.token != 0) == open && (view != nil) == open &&
                  (!open || (view?.phase == phase && view?.round == core.round && view?.token == core.token &&
                             view?.flags == core.flags && view?.size_permille == core.size_permille)),
                  "泡泡状态错误 \(core) 应为 \(phase) / \(String(describing: round)) / \(String(describing: size))", line: line)
    }

    @discardableResult
    func openBlow() throws -> BlowPanel {
        try app.withMenu(inMenuBar: left) { root in
            let games = try suite.require(root.item(withTitle: "一起玩")?.submenu, "缺少一起玩")
            let i = games.indexOfItem(withTitle: "吹泡泡…")
            try check(i >= 0 && games.items[i].isEnabled, "没有可用的吹泡泡菜单 \(String(describing: blowState))")
            app.menuVisit?.disable()
            try check(games.items[i].isEnabled && games.items.prefix(2).allSatisfy { !$0.isEnabled },
                      "禁跳影响泡泡")
            if left { app.menuDidClose(root) }
            games.performActionForItem(at: i)
            if !left { app.menuDidClose(root) }
            try check(app.bubble.panel == nil && app.menuVisit?.wantsBubble == true && app.busy,
                      "菜单跟踪时抢焦点或没收到选择")
        }
        let panel = try suite.require(app.bubble.panel, "吹泡泡没有打开")
        let view = panel.board
        try checkBlow(PV_BUBBLE_IDLE, 0, 0)
        try check(app.busy && !app.echo.canOpen && !app.bubble.canOpen && panel.firstResponder === view.blow &&
                  !panel.isVisible && !app.panel.canBecomeKey && !panel.canBecomeMain &&
                  panel.styleMask.contains(.nonactivatingPanel) && !panel.frame.intersects(app.panel.frame) &&
                  app.display?.usable.contains(panel.frame) == true &&
                  view.instruction.stringValue == "按住空格吹，松开后送风" &&
                  view.buttons.map({ $0.accessibilityLabel() }) == ["吹泡泡","送风","关闭"] &&
                  view.buttons.map(\.isEnabled) == [true,false,true] &&
                  view.buttons.allSatisfy({ $0.focusRingType == .exterior && !$0.isHidden && $0.accessibilityHelp() != nil }),
                  "入口、焦点、读屏、按钮状态或位置错误")
        return panel
    }

    func blowKey(_ code: UInt16, up: Bool = false, flags: NSEvent.ModifierFlags = [],
                 repeatKey: Bool = false, equivalent: Bool = false, stamp: TimeInterval? = nil) throws {
        let panel = try suite.require(app.bubble.panel, "缺少键盘面板")
        let text = [49: " ", 48: "\t", 53: "\u{1b}", 36: "\r", 76: "\r"][Int(code)] ?? ""
        let key = try suite.require(NSEvent.keyEvent(with: up ? .keyUp : .keyDown, location: .zero,
            modifierFlags: flags, timestamp: stamp ?? clock.uptime, windowNumber: panel.windowNumber, context: nil,
            characters: text, charactersIgnoringModifiers: text, isARepeat: repeatKey, keyCode: code), "离屏按键失败")
        if equivalent { _ = panel.performKeyEquivalent(with: key) }
        else { panel.sendEvent(key) }
    }

    func blowMouse(_ type: NSEvent.EventType, _ button: BlowButton, inside: Bool = true,
                   number: Int = 23, flags: NSEvent.ModifierFlags = []) throws {
        let panel = try suite.require(app.bubble.panel, "缺少鼠标面板")
        let p = inside ? CGPoint(x: button.bounds.midX, y: button.bounds.midY) : CGPoint(x: -25, y: -50)
        let key = try suite.require(NSEvent.mouseEvent(with: type, location: button.convert(p, to: nil),
            modifierFlags: flags, timestamp: clock.uptime, windowNumber: panel.windowNumber, context: nil,
            eventNumber: number, clickCount: 1, pressure: 1), "离屏指针失败")
        panel.sendEvent(key)
    }

    func faceBubble() throws {
        engine.drag(to: CGPoint(x: 500, y: 720 - size - 40))
        engine.release(velocity: CGPoint(x: left ? -450 : 450, y: 0))
        try tick(800)
        app.trigger(.sit)
        for _ in 0..<20 where frame.has(PV_FLAG_TRANSITION) { try tick(Int(frame.next_ms)) }
        try check(frame.size == size && app.pet.facingLeft == left && engine.support == 0 && app.bubble.canOpen,
                  "定向落地未站稳")
    }
}
