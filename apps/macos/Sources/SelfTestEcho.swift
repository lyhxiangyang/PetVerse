import AppKit

extension SelfTest.PlayFixture {
    private func state(_ phase: UInt32, _ input: UInt32, _ replay: UInt32, line: Int = #line) throws {
        let current = try test.require(engine.echoState, "节奏状态读取失败")
        let displayed = app.echo.view?.state
        let open = phase != PV_ECHO_CLOSED
        try check(current.phase == phase && current.input_count == input && current.replay_count == replay &&
                  (current.token != 0) == open && (app.echo.panel != nil) == open &&
                  (!open || (displayed?.token == current.token && displayed?.phase == phase &&
                              displayed?.input_count == input && displayed?.replay_count == replay &&
                              displayed?.flags == current.flags)),
                  "节奏 \(current.phase)/\(current.input_count)/\(current.replay_count)，预期 \(phase)/\(input)/\(replay)", line: line)
    }

    @discardableResult
    private func open(bar: Bool = false) throws -> EchoView {
        let menu = NSMenu()
        app.populate(menu, inMenuBar: bar)
        let index = menu.indexOfItem(withTitle: "学节奏…")
        try check(index >= 0 && menu.items[index].isEnabled, "节奏菜单缺失或不可用")
        app.trackMenu(true)
        menu.performActionForItem(at: index)
        try check(app.echo.panel == nil, "菜单跟踪时抢焦点")
        app.trackMenu(false)
        let window = try test.require(app.echo.panel, "鼓面没有打开")
        let view = try test.require(app.echo.view, "缺少鼓面")
        try state(PV_ECHO_LISTENING, 0, 0)
        try check(app.busy && !app.echo.canOpen && !window.isVisible && !app.panel.canBecomeKey &&
                  window.firstResponder === view.drum && !window.frame.intersects(app.panel.frame) &&
                  app.display?.usable.contains(window.frame) == true &&
                  view.instruction.stringValue == "点鼓面或按空格，敲三下" && view.drum.accessibilityLabel() == "敲鼓",
                  "鼓面状态、位置、焦点或读屏名称错误")
        return view
    }

    private func key(_ code: UInt16, _ flags: NSEvent.ModifierFlags = [], up: Bool = false,
                     repeating: Bool = false, equivalent: Bool = false) throws {
        let panel = try test.require(app.echo.panel, "键盘事件没有鼓面")
        let text = code == 49 ? " " : code == 48 ? "\t" : "\u{1b}"
        let event = try test.require(NSEvent.keyEvent(with: up ? .keyUp : .keyDown, location: .zero,
            modifierFlags: flags, timestamp: clock.uptime, windowNumber: panel.windowNumber, context: nil,
            characters: text, charactersIgnoringModifiers: text, isARepeat: repeating, keyCode: code), "无法建立节奏按键")
        if equivalent { _ = panel.performKeyEquivalent(with: event) }
        else { panel.sendEvent(event) }
    }

    private func press(_ drum: EchoDrum, clicks: Int = 1, up: Bool = true) throws {
        let panel = try test.require(app.echo.panel, "点击没有鼓面")
        let point = drum.convert(CGPoint(x: 82, y: 34), to: nil)
        for type in up ? [NSEvent.EventType.leftMouseDown, .leftMouseUp] : [.leftMouseDown] {
            let event = try test.require(NSEvent.mouseEvent(with: type, location: point, modifierFlags: [],
                timestamp: clock.uptime, windowNumber: panel.windowNumber, context: nil,
                eventNumber: 1, clickCount: clicks, pressure: 1), "无法建立敲鼓事件")
            if type == .leftMouseDown { drum.mouseDown(with: event) }
            else { drum.mouseUp(with: event) }
        }
        try check(drum.mouseHeld != up, "敲鼓捕获错误")
    }

    private func replay(_ view: EchoView, _ d1: Int, _ d2: Int, export: Bool) throws {
        let initial = frame
        try press(view.drum)
        try state(PV_ECHO_LISTENING, 1, 0)
        clock.advance(d1)
        try press(view.drum, clicks: 2)
        try state(PV_ECHO_LISTENING, 2, 0)
        let folder = frame.size == 96 ? "play/" : "play/extra/104-"
        let basename = folder + (star ? "star" : "qingya")
        if export { try test.export(view, basename + "-input", dark: frame.size == 104) }
        clock.advance(d2)
        try check(view.drum.accessibilityPerformPress(), "辅助按钮未响应")
        try state(PV_ECHO_PAUSING, 3, 0)
        try check(frame.tile == initial.tile && view.instruction.stringValue == "轮到我啦" &&
                  (app.nextWake ?? 1) <= 0.3001, "输入改了姿势或未提前唤醒")
        try tick(299)
        try state(PV_ECHO_PAUSING, 3, 0)
        try tick(1)
        for (i, interval) in [d1, d2, 180].enumerated() {
            let count = UInt32(i + 1)
            let event = CharacterPack.echoEvents[i]
            let hit = UInt32((star ? 222 : 131) + i)
            let rest: UInt32 = star ? 225 : 134
            func verify(_ tile: UInt32, by ms: Int) throws {
                try state(PV_ECHO_REPLAYING, 3, count)
                try check(frame.event == event && frame.tile == tile && frame.zone_set == 0 &&
                          frame.next_ms > 0 && frame.next_ms <= ms, "第 \(count) 回拍帧或截止错误")
            }
            try verify(hit, by: 85)
            if export {
                try pose(event, hit, "echo-\(count)")
                if i == 1 { try test.export(view, basename + "-replay", dark: frame.size == 104) }
            }
            // A rejected TAP zeroes out. Its output cannot close this panel.
            try test.sendButtonAction(view.drum)
            try verify(hit, by: 85)
            try tick(84)
            try verify(hit, by: 1)
            try tick(1)
            try verify(rest, by: interval - 85)
            try tick(74)
            try verify(rest, by: interval - 159)
            try tick(1)
            try verify(rest, by: interval - 160)
            try tick(interval - 161)
            try verify(rest, by: 1)
            try tick(1)
        }
        try state(PV_ECHO_READY, 3, 3)
        try check(view.instruction.stringValue == "再敲三下试试" && frame.mood == initial.mood &&
                  !CharacterPack.echoEvents.contains(frame.event), "收尾未归静态或错误奖励")
    }

    private func testKeys() throws {
        let view = try open(bar: true)
        try key(48, equivalent: true)
        try check(app.echo.panel?.firstResponder === view.close, "Tab 未到关闭键")
        try key(48, .shift, equivalent: true)
        try check(app.echo.panel?.firstResponder === view.drum, "Shift-Tab 未回鼓面")
        try key(49, .shift, equivalent: true)
        try state(PV_ECHO_LISTENING, 0, 0)
        try key(49)
        try check(view.drum.spaceDown, "缺少空格按下反馈")
        clock.advance(250)
        try key(49, repeating: true)
        try key(49, equivalent: true)
        try state(PV_ECHO_LISTENING, 1, 0)
        try key(49, up: true)
        try check(!view.drum.spaceDown, "空格释放后仍按下")
        try key(49, equivalent: true)
        try key(49, up: true)
        try state(PV_ECHO_LISTENING, 2, 0)
        try key(53, equivalent: true)
        try state(PV_ECHO_CLOSED, 0, 0)
        let ime = try open()
        ime.drum.setMarkedText("qing", selectedRange: NSRange(location: 4, length: 0),
                               replacementRange: NSRange(location: NSNotFound, length: 0))
        try state(PV_ECHO_CLOSED, 0, 0)
        try prove("keyboard", !app.busy && !ime.drum.accessibilityPerformPress())
    }

    private func testInterrupts() throws {
        app.proactive.preview()
        try check(app.proactive.panel != nil, "主动交流示例缺失")
        let old = try open()
        app.proactive.preview()
        try check(app.proactive.panel == nil, "鼓面与示例共存")
        let staleTap = old.onTap, staleClose = old.onClose
        let panel = try test.require(app.echo.panel, "旧窗口丢失")
        panel.resignKey()
        try state(PV_ECHO_CLOSED, 0, 0)
        let view = try open()
        staleTap?()
        staleClose?()
        var output = view.state
        let epoch = engine.epoch
        let wrong = pv_echo(engine.handle, epoch, old.state.token, PV_ECHO_CLOSE, &output)
        try check(wrong == PV_PACK_REJECTED && output.token == 0, "旧面板关闭了新面板")
        let late = pv_echo(engine.handle, epoch &+ 1, view.state.token, PV_ECHO_TAP, &output)
        try state(PV_ECHO_LISTENING, 0, 0)
        try prove("stale", late == PV_STALE_EPOCH && output.token == 0 && view.state.token != old.state.token)
        try press(view.drum, up: false)
        view.drum.lostCapture()
        try state(PV_ECHO_CLOSED, 0, 0)
        try open()
        app.environmentChanged(Notification(name: NSWorkspace.activeSpaceDidChangeNotification))
        try state(PV_ECHO_CLOSED, 0, 0)
        try open()
        app.environmentChanged(Notification(name: NSWorkspace.screensDidSleepNotification))
        try state(PV_ECHO_CLOSED, 0, 0)
        clock.advance(60_000)
        app.environmentChanged(Notification(name: NSWorkspace.screensDidWakeNotification))
        try state(PV_ECHO_CLOSED, 0, 0)
        try open()
        app.trigger(.pause)
        try state(PV_ECHO_CLOSED, 0, 0)
        try check(!app.echo.canOpen && app.nextWake == nil, "暂停仍可进入或仍有唤醒")
        app.trigger(.resume)
        let expired = try open()
        clock.advance(12000)
        try check(expired.drum.accessibilityPerformPress(), "过期边界未收到事件")
        try state(PV_ECHO_CLOSED, 0, 0)
        app.trigger(.recover)
        try land(gentle: true)
        let moving = try open()
        try translate(60, 0, after: 250)
        try check(app.echo.view === moving && frame.event != PV_EVT_RIDE_RIGHT, "节奏期间误乘窗")
        scene.windows = []
        try tick(250)
        try state(PV_ECHO_CLOSED, 0, 0)
        try prove("cancel", engine.support == 0 && frame.flying && !app.busy)
        app.trigger(.recover)
    }

    private func testPressTicket() throws {
        let view = try open()
        let box = app.desktop.flip(app.panel.frame)
        try mouse(.leftMouseDown, CGPoint(x: box.minX + 1, y: box.minY + 1))
        try check(app.echo.view === view && !app.gesture.isDown, "透明像素吞掉点击")
        let point = try body()
        let stamp = frame.input_stamp
        try mouse(.leftMouseDown, point)
        try state(PV_ECHO_CLOSED, 0, 0)
        try check(app.gesture.isDown && frame.input_stamp == stamp, "撤鼓作废按下凭据")
        try mouse(.leftMouseUp, point, after: 30)
        let deadline = try test.require(app.gesture.deadline, "触摸未排单击")
        try check(app.gesture.pendingTouch != nil, "撤鼓丢掉按下凭据")
        app.settleClick(at: deadline)
        try check([PV_EVT_TOUCH_PAT, PV_EVT_TOUCH_PART].contains(frame.event), "撤鼓后的合法单击未提交")
        app.trigger(.recover)
        try open()
        let second = try body()
        for count in 1...2 {
            try mouse(.leftMouseDown, second, after: 60, clicks: count)
            try mouse(.leftMouseUp, second, after: 20, clicks: count)
        }
        try check(app.interaction != nil && !app.echo.canOpen && app.gesture.pendingTouch == nil, "撤鼓破坏双击或聊天互斥")
        app.closeInteraction()
        app.trigger(.recover)
        try open()
        try grab(420, 200)
        try state(PV_ECHO_CLOSED, 0, 0)
        app.cancelGesture()
        app.trigger(.recover)
    }

    func testEcho() throws {
        let short = CGRect(x: -240, y: 40, width: 710, height: 240)
        let pet = CGRect(x: -140, y: 60, width: frame.size, height: frame.size)
        let side = try test.require(EchoView.placement(pet: pet, in: short), "矮屏未找到侧边空间")
        try check(short.contains(side) && !pet.intersects(side) && EchoView.placement(pet: pet, in: pet) == nil,
                  "鼓面越界或挡住伙伴")
        try mouse(.mouseMoved, body())
        try tick(200)
        try check(app.hoverPoint != nil && frame.has(PV_FLAG_HOVER_GREETING), "未进入悬停问候")
        try testKeys()
        try check(app.hoverPoint == nil, "鼓面没有取代悬停")
        let view = try open()
        try replay(view, 300, 700, export: true)
        try replay(view, 180, 1500, export: false)
        try press(view.drum)
        clock.advance(179)
        try press(view.drum)
        try state(PV_ECHO_LISTENING, 1, 0)
        clock.advance(1)
        try press(view.drum)
        try state(PV_ECHO_LISTENING, 2, 0)
        clock.advance(1501)
        try press(view.drum)
        try state(PV_ECHO_LISTENING, 1, 0)
        try tick(11999)
        try check(app.echo.view === view, "闲置提前关闭")
        try tick(1)
        try state(PV_ECHO_CLOSED, 0, 0)
        try prove("echo", !app.busy)
        app.trigger(.reduceMotion)
        let reduced = try open()
        let tile = frame.tile
        for ms in [0, 300, 700] {
            clock.advance(ms)
            try press(reduced.drum)
        }
        try tick(300)
        try state(PV_ECHO_REPLAYING, 3, 1)
        try check(reduced.state.flags & PV_ECHO_REDUCED != 0 && frame.tile == tile, "减弱仍然动了")
        try tick(1000)
        try state(PV_ECHO_REPLAYING, 3, 3)
        try check(frame.tile == tile, "迟醒补演或减弱失效")
        try tick(180)
        try state(PV_ECHO_READY, 3, 3)
        try prove("reduced", frame.tile == tile)
        try tick(11999)
        try state(PV_ECHO_READY, 3, 3)
        try tick(1)
        try state(PV_ECHO_CLOSED, 0, 0)
        let closeTest = try open()
        try test.sendButtonAction(closeTest.close)
        try state(PV_ECHO_CLOSED, 0, 0)
        app.trigger(.normalMotion)
        try testInterrupts()
        try testPressTicket()
    }
}
