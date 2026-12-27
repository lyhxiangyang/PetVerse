import AppKit

/// Invoked only by --self-test. No status item, real profile, input injection,
/// screen capture, activation or authentication is involved.
@MainActor
final class SelfTest {
    let art: Artwork
    let output: URL
    var facts: [String: Any] = [:]
    private var assertions = 0
    private var sequence = 0
    private var timestamp: TimeInterval = 100
    private let base = Desktop(top: 800, displays: [
        .init(id: 1, frame: CGRect(x: 0, y: 0, width: 1200, height: 800),
              usable: CGRect(x: 0, y: 60, width: 1200, height: 714)),
        .init(id: 2, frame: CGRect(x: -1280, y: -140, width: 1280, height: 900),
              usable: CGRect(x: -1280, y: -90, width: 1280, height: 830)),
        .init(id: 3, frame: CGRect(x: 100, y: 800, width: 1400, height: 980),
              usable: CGRect(x: 100, y: 800, width: 1400, height: 952))
    ])

    init(art: Artwork, output: URL) {
        self.art = art
        self.output = output
    }

    static func run(output: URL) throws {
        let fm = FileManager.default
        let temp = fm.temporaryDirectory.appendingPathComponent("星月 自测-\(UUID())", isDirectory: true)
        try fm.createDirectory(at: temp, withIntermediateDirectories: true)
        defer { try? fm.removeItem(at: temp) }
        try fm.createDirectory(at: output, withIntermediateDirectories: true)
        let test = SelfTest(art: try Artwork.bundled(), output: output)
        let storage = Engine.Storage.file(temp.appendingPathComponent("伙伴档案.sqlite3"))
        try test.testNativeHit()
        try test.testGeometryAndInput()
        try test.testQuietTime()
        try test.testSprites()
        try test.testProfile(storage)
        for _ in 0..<3 { try test.testReopen(storage) }
        try test.expect(!NSApp.isActive && NSApp.keyWindow == nil, "自测进程取得了焦点")
        try test.expect(!NSApp.windows.contains(where: { $0.isVisible }), "自测遗留可见窗口")
        test.facts["assertions"] = test.assertions
        test.facts["result"] = "passed"
        test.facts["profile_reopens"] = 3
        test.facts["visible_windows_at_exit"] = 0
        let json = try JSONSerialization.data(withJSONObject: test.facts, options: [.prettyPrinted, .sortedKeys])
        try json.write(to: output.appendingPathComponent("results.json"), options: .atomic)
        print("PetVerse 自测通过，共 \(test.assertions) 项断言。预览与结果位于 \(output.path)")
    }

    func expect(_ ok: @autoclosure () -> Bool, _ error: String, line: Int = #line) throws {
        if !ok() { throw PetError.test("第 \(line) 行，\(error)") }
        assertions += 1
    }

    func require<T>(_ value: T?, _ error: String) throws -> T {
        guard let value else { throw PetError.test(error) }
        return value
    }

    private func testGeometryAndInput() throws {
        for screen in base.displays {
            try expect(base.flip(base.flip(screen.usable)) == screen.usable, "负原点或竖向显示器坐标失真")
            for x in [screen.usable.minX, screen.usable.maxX - 104] {
                for y in [screen.usable.minY, screen.usable.maxY - 104] {
                    let pet = CGRect(x: x, y: y, width: 104, height: 104)
                    let bubble = Desktop.bubble(size: InteractionView.panelSize, pet: pet, in: screen.usable)
                    try expect(screen.usable.contains(bubble.rect) && !bubble.rect.intersects(pet),
                               "互动气泡越界或挡住龙猫")
                }
            }
        }
        var gesture = PetGesture()
        let normal = PetGesture.Limits.system()
        for interval in [normal.doubleClick, max(1.25, normal.doubleClick + 0.25)] {
            let limits = PetGesture.Limits(doubleClick: interval, movement: normal.movement)
            let jitter = CGPoint(x: limits.movement * 0.8, y: 0)
            for _ in 0..<20 {
                _ = gesture.down(at: .zero, origin: .zero, time: 0, clickCount: 1, limits: limits)
                try expect(gesture.move(to: jitter, time: 0.01) == .none, "微抖启动了拖动")
                _ = gesture.up(at: jitter, time: 0.02)
                let second = gesture.down(at: jitter, origin: .zero, time: interval * 0.96,
                                          clickCount: 2, limits: limits)
                try expect(second == .none && gesture.up(at: jitter, time: interval + 0.04) == .chat,
                           "双击未正确匹配")
                try expect(gesture.settle(at: 5) == .none, "双击额外抚摸")
            }
        }
        let cases: [(CGFloat, TimeInterval, TimeInterval, CGFloat)] = [
            (12, 0.08, 0.02, 120), (60, 0.08, 0.02, 600), (-60, 0.08, 0.02, -600),
            (30, 0.04, 0.05, 0), (12, 0.004, 0.003, 0), (12, 0.005, 0.003, 1500)
        ]
        for (x, travel, hold, expected) in cases {
            let point = CGPoint(x: x, y: -70)
            _ = gesture.down(at: .zero, origin: .zero, time: 0, clickCount: 1, limits: normal)
            _ = gesture.move(to: point, time: travel)
            guard case .release(let speed) = gesture.up(at: point, time: travel + hold) else {
                throw PetError.test("拖动未释放")
            }
            try expect(abs(speed - expected) < 0.01, "近 100 毫秒的释放速度错误")
            try expect(gesture.up(at: point, time: 1) == .none && gesture.settle(at: 5) == .none,
                       "重复释放或拖动后误点")
        }
        facts["double_click_trials"] = 40
        facts["synthetic_displays"] = base.displays.count
    }

    private func testQuietTime() throws {
        var clock: TimeInterval = 100
        let engine = try Engine(storage: .memory, uptime: { clock })
        engine.bounds(base.flip(base.displays[0].usable))
        try expect(engine.save(name: "时钟", renaming: false), "内存领养失败")
        engine.drag(to: CGPoint(x: 220, y: 555))
        engine.release(velocity: 0)
        try settle(engine)
        engine.send(.openChat)
        let start = engine.frame.x
        try expect(engine.frame.next_ms == 0 && engine.frame.idle, "互动未被动休眠")
        clock += 360
        try expect(engine.settleIdle() == 360_000 && engine.settleIdle() == 0, "静止间隔漏计或重复结算")
        try expect(engine.frame.x == start, "聊天时补走")
        engine.send(.closeChat)
        engine.send(.pause)
        clock += 360
        engine.send(.sit)
        try expect(engine.settleIdle() == 0 && engine.frame.x == start, "暂停期间交互未结算")
        clock += 3
        try expect(engine.settleIdle() == 3_000, "再次结算不准确")
        engine.send(.resume)
        facts["passive_elapsed_ms"] = 360_000
    }

    private func settle(_ engine: Engine) throws {
        for _ in 0..<450 {
            if engine.frame.idle { return }
            try expect(engine.step(16), "运动推进失败")
        }
        throw PetError.test("动作未回到待机")
    }

    private func menu(_ title: String, on app: DesktopController, setting: Bool = false) throws {
        var menu = NSMenu()
        app.populate(menu, inMenuBar: false)
        if setting { menu = try require(menu.item(withTitle: "设置")?.submenu, "缺少设置子菜单") }
        let index = menu.indexOfItem(withTitle: title)
        try expect(index >= 0, "缺少菜单命令「\(title)」")
        menu.performActionForItem(at: index)
    }

    private func mouse(_ type: NSEvent.EventType, _ app: DesktopController, at point: CGPoint,
                       clicks: Int = 1, after delta: TimeInterval = 0.02) throws {
        timestamp += delta
        sequence += 1
        let pos = app.panel.convertPoint(fromScreen: app.desktop.flip(point))
        let event = try require(NSEvent.mouseEvent(with: type, location: pos, modifierFlags: [],
                                                  timestamp: timestamp, windowNumber: app.panel.windowNumber,
                                                  context: nil, eventNumber: sequence, clickCount: clicks,
                                                  pressure: 1), "无法创建本地测试事件")
        // Dispatch only to the owned window. Never post to the system event stream.
        app.panel.sendEvent(event)
    }

    private func testProfile(_ storage: Engine.Storage) throws {
        let engine = try Engine(storage: storage, uptime: { 10 })
        let app = DesktopController(engine: engine, art: art, testDesktop: base)
        app.start()
        defer { app.stop() }
        let first = try require(app.profile, "首次未出现领养页")
        try expect(first.view.mode == .adopt && !engine.frame.hasPet, "错误的首次状态")
        try export(first.view, "adoption")
        try export(first.view, "adoption-dark", dark: true)
        first.view.confirm.performClick(nil)
        try expect(app.profile == nil && engine.frame.hasPet && engine.name == "星月", "默认昵称领养失败")
        try expect(!engine.save(name: "重复", renaming: false) && engine.name == "星月", "错误地重复领养")
        try expect(engine.frame.size == 96, "首次尺寸不正确")
        try settle(engine)
        app.render()
        try export(app.pet, "pet")
        // AppKit drops sendEvent on ordered-out windows. Keep this synthetic
        // event target entirely under the desktop, just like the hit probe.
        app.panel.level = NSWindow.Level(Int(CGWindowLevelForKey(.minimumWindow)) + 1)
        try expect(app.panel.level.rawValue < Int(CGWindowLevelForKey(.desktopWindow)), "自测层级错误")
        app.panel.orderFrontRegardless()
        app.panel.display()
        try testInteraction(app)
        try testDragging(app)
        try menu("改名…", on: app)
        let rename = try require(app.profile, "改名窗口缺失")
        for bad in ["  ", String(repeating: "星", count: 25)] {
            rename.view.nameField.stringValue = bad
            rename.view.confirm.performClick(nil)
            try expect(app.profile != nil && engine.name == "星月", "无效改名写入了存档")
        }
        rename.view.nameField.stringValue = "  月饼团子  "
        rename.view.confirm.performClick(nil)
        try expect(app.profile == nil && engine.name == "月饼团子", "中文改名未保存")
        try menu("改名…", on: app)
        let renamed = try require(app.profile?.view, "改名后无法重新打开")
        try export(renamed, "rename")
        renamed.dismissButton.performClick(nil)
        try menu("手势帮助", on: app)
        let help = try require(app.profile?.view, "手势帮助缺失")
        try export(help, "help")
        help.confirm.performClick(nil)
        try menu("暂停自主活动", on: app)
        try menu("坐下", on: app)
        try expect(engine.frame.action == 2 && engine.frame.next_ms == 0, "暂停/坐下无效")
        try menu("站起来", on: app)
        try expect(engine.frame.action == 1, "站立命令无效")
        try menu("走几步", on: app)
        try expect(engine.frame.action == 3, "暂停后手动行走无效")
        try settle(engine)
        try menu("大一些（104 点）", on: app, setting: true)
        try menu("减弱动效", on: app, setting: true)
        try menu("找回龙猫", on: app)
        try expect(engine.frame.size == 104 && engine.frame.reduced == 1 && engine.frame.paused == 1,
                   "菜单设置未生效")
        try expect(!app.ticking, "离屏流程启动了动画计时器")
        try menu("退出 PetVerse", on: app)
    }

    private func testReopen(_ storage: Engine.Storage) throws {
        let engine = try Engine(storage: storage)
        let app = DesktopController(engine: engine, art: art, testDesktop: base)
        app.start()
        defer { app.stop() }
        try expect(engine.frame.hasPet && app.profile == nil && engine.name == "月饼团子", "重启后昵称丢失")
        try expect(engine.frame.size == 104 && engine.frame.reduced == 1 && engine.frame.paused == 1,
                   "重启后设置丢失")
    }
}

extension SelfTest {
    private func testInteraction(_ app: DesktopController) throws {
        let engine = app.engine
        func center() -> CGPoint { CGPoint(x: engine.frame.rect.midX, y: engine.frame.rect.midY) }
        let mood = engine.frame.mood
        try mouse(.leftMouseDown, app, at: center())
        try expect(app.pet.pressed && engine.frame.mood == mood, "按下没有即时反馈或提前写入情绪")
        try mouse(.leftMouseUp, app, at: center())
        let deadline = try require(app.gesture.deadline, "未等待系统双击窗口")
        app.settleClick(at: deadline - 0.001)
        try expect(engine.frame.idle && app.interaction == nil, "轻点提前结算")
        app.settleClick(at: deadline + 0.001)
        try expect(engine.frame.action == 4 && app.gesture.deadline == nil, "单击未触发抚摸")
        try export(app.pet, "pet-pat")
        try settle(engine)
        app.render()
        let beforeDouble = engine.frame.mood
        for count in 1...2 {
            try mouse(.leftMouseDown, app, at: center(), clicks: count)
            try mouse(.leftMouseUp, app, at: center(), clicks: count)
        }
        app.settleClick(at: timestamp + 10)
        let bubble = try require(app.interaction, "合成双击未打开本地互动")
        try expect(beforeDouble == engine.frame.mood && engine.frame.action != 4 && app.gesture.deadline == nil,
                   "双击误触抚摸")
        try expect(!app.panel.canBecomeKey && !app.panel.canBecomeMain &&
                   app.panel.styleMask.contains(.nonactivatingPanel) && !app.panel.hasShadow,
                   "桌宠不能抢焦点或启用系统阴影")
        try expect(bubble.view.choices.count == 3 &&
                   !bubble.view.subviews.contains(where: { ($0 as? NSTextField)?.isEditable == true }),
                   "互动按钮或输入方式错误")
        try export(bubble.view, "interaction")
        var replyCounts: [Int] = []
        for (index, button) in bubble.view.choices.enumerated() {
            var replies = Set<String>()
            for n in 0..<4 {
                button.performClick(nil)
                let text = bubble.view.message
                try expect(!text.isEmpty && text != InteractionView.welcome, "互动无回应")
                replies.insert(text)
                if index == 2 && n == 0 {
                    try export(bubble.view, "interaction-reply")
                    try export(bubble.view, "interaction-dark", dark: true)
                    try exportScene(bubble.view, pet: app.pet)
                }
            }
            try expect(replies.count == 4, "同类台词未轮换")
            replyCounts.append(replies.count)
        }
        let escape = try require(NSEvent.keyEvent(with: .keyDown, location: .zero, modifierFlags: [],
                                                 timestamp: timestamp, windowNumber: bubble.panel.windowNumber,
                                                 context: nil, characters: "\u{1b}", charactersIgnoringModifiers: "\u{1b}",
                                                 isARepeat: false, keyCode: 53), "无法构造 Esc")
        try expect(bubble.panel.performKeyEquivalent(with: escape) && app.interaction == nil, "Esc 未关闭互动")
        try menu("本地互动", on: app)
        let button = try require(app.interaction?.view.dismissButton, "互动缺少显式关闭入口")
        button.performClick(nil)
        try expect(app.interaction == nil && app.pet.subviews.isEmpty, "关闭互动后有残留按钮")
        for _ in 0..<100 {
            autoreleasepool {
                app.showInteraction()
                app.closeInteraction()
            }
        }
        try expect(app.interaction == nil, "反复互动后未收起")
        try settle(engine)
        app.render()
        try mouse(.rightMouseDown, app, at: center())
        try expect(engine.frame.idle && app.gesture.deadline == nil, "右键误触抚摸")
        facts["unique_replies_per_button"] = replyCounts
        facts["interaction_cycles"] = 100
    }

    private func testDragging(_ app: DesktopController) throws {
        let engine = app.engine
        func drag(to goal: CGPoint, horizontal: CGFloat, rest: TimeInterval) throws {
            let box = engine.frame.rect
            let grip = CGPoint(x: box.midX, y: box.midY)
            try mouse(.leftMouseDown, app, at: grip)
            let held = CGPoint(x: goal.x + box.width / 2, y: goal.y + box.height / 2)
            try mouse(.leftMouseDragged, app, at: held, after: 0.25)
            try expect(engine.frame.action == 5 && abs(engine.frame.x - goal.x) <= 1 &&
                       abs(engine.frame.y - goal.y) <= 1, "跨屏抓取偏移错误")
            let end = CGPoint(x: held.x + horizontal, y: held.y)
            try mouse(.leftMouseDragged, app, at: end, after: 0.055)
            try mouse(.leftMouseUp, app, at: end, after: rest)
            try expect(!app.gesture.isDown && app.gesture.deadline == nil, "拖放后遗留点击")
        }
        try drag(to: CGPoint(x: -650, y: 72), horizontal: 60, rest: 0.01)
        try expect(app.display?.id == 2, "未切换到负原点屏幕")
        let x = engine.frame.x
        var seen = Set<UInt32>()
        for _ in 0..<400 {
            seen.insert(engine.frame.action)
            if engine.frame.idle { break }
            engine.step(16)
        }
        try expect(seen.isSuperset(of: [6, 7, 8]) && engine.frame.x > x && engine.frame.x - x <= engine.frame.size,
                   "高抛没有展翅、落地或惯性越界")
        app.render()
        try drag(to: CGPoint(x: 294, y: -670), horizontal: -60, rest: 0.01)
        try expect(app.display?.id == 3, "未切换到上方屏幕")
        let fromRight = engine.frame.x
        try settle(engine)
        try expect(engine.frame.x < fromRight && fromRight - engine.frame.x <= engine.frame.size, "向左快甩方向错误")
        app.render()
        let low = base.flip(base.displays[0].usable).maxY - engine.frame.size - 30
        try drag(to: CGPoint(x: 305, y: low), horizontal: 75, rest: 0.07)
        let stopped = engine.frame.x
        for _ in 0..<65 {
            engine.step(16)
            try expect(engine.frame.action != 7 && engine.frame.x == stopped, "停稳慢放有惯性或低放展翅")
        }
        try expect(engine.frame.idle, "低放未落稳")
        app.render()
        try drag(to: CGPoint(x: 320, y: 123), horizontal: 3, rest: 0.01)
        engine.step(192)
        try expect(engine.frame.action == 7, "高放未进入滑翔")
        app.render()
        try mouse(.leftMouseDown, app, at: CGPoint(x: engine.frame.rect.midX, y: engine.frame.rect.midY))
        try mouse(.leftMouseDragged, app, at: CGPoint(x: 530, y: 260))
        try expect(engine.frame.action == 5, "滑翔未被手动抓起打断")
        let beforeCancel = engine.frame.x
        app.cancelGesture()
        try settle(engine)
        try expect(engine.frame.x == beforeCancel && app.gesture.deadline == nil, "捕获丢失仍有惯性")
        app.updateDisplays(Desktop(top: 0, displays: []))
        try expect(!app.ticking && app.display == nil, "拔屏后未休眠")
        app.updateDisplays(base)
        try expect(base.displays[0].usable.contains(app.panel.frame), "恢复显示器后越界")
        facts["flight_actions"] = seen.sorted()
    }
}
