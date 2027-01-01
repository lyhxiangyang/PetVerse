import AppKit

extension PvFrameEx {
    // Clip codes are only diagnostics for the bundled regression fixture.
    var action: UInt32 { base.action }
}

/// Invoked only by the hidden test routes. No status item, real profile, input injection,
/// screen capture, activation or authentication is involved.
@MainActor
final class SelfTest {
    let art: Artwork
    let output: URL
    static let transitionTiles = 207..<215
    var fixtureCells: [UInt32] = []
    var fixtureFirstFrames: [Int] = []
    var facts: [String: Any] = [:]
    var deskProof = DeskProof()
    var liveTiles: [Int: CGImage] = [:]
    var performanceTiles: [Int: CGImage] = [:]
    var companionSamples = [CompanionSample]()
    private var observedActions = Set<UInt32>()
    private(set) var assertions = 0
    private var sequence = 0
    private var timestamp: TimeInterval = 100
    let base = Desktop(top: 800, displays: [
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

    static func run(output: URL, windowsOnly: Bool) throws {
        // The command-line verifier has no foreground windows. Keep its
        // user-requested work out of App Nap without inhibiting system sleep.
        let process = ProcessInfo.processInfo
        let activity = process.beginActivity(options: .userInitiatedAllowingIdleSystemSleep,
                                             reason: "PetVerse 本地离屏验收")
        defer { process.endActivity(activity) }
        let fm = FileManager.default
        let temp = fm.temporaryDirectory.appendingPathComponent("星月 自测-\(UUID())", isDirectory: true)
        try fm.createDirectory(at: temp, withIntermediateDirectories: true)
        defer { try? fm.removeItem(at: temp) }
        try fm.createDirectory(at: output, withIntermediateDirectories: true)
        let test = SelfTest(art: try Artwork.bundled(), output: output)
        if windowsOnly {
            try test.testWindows(native: true, in: temp)
            try test.finish("windowserver.json")
            return
        }
        // Require the same below-desktop control on entry and at the real
        // probe. Only the latter can contribute facts or actions to the report.
        try autoreleasepool {
            let entry = SelfTest(art: test.art, output: output)
            try entry.testNativeHit(in: temp, stage: .startup)
        }
        let storage = Engine.Storage.file(temp.appendingPathComponent("伙伴档案.sqlite3"))
        // The command-line verifier has no NSApplication event loop. Exercise
        // the owned WindowServer layers before the long batch of panel replays.
        // The probe needs only the manifest (including the transition cells)
        // and the real companion frames. Neither collects first-action samples.
        try autoreleasepool { try test.testManifest(in: temp) }
        try autoreleasepool {
            try test.testCompanion(in: temp) {
                // Native clicks keep a separate action set and event clock.
                try autoreleasepool {
                    let native = SelfTest(art: test.art, output: output)
                    native.fixtureCells = test.fixtureCells
                    native.companionSamples = test.companionSamples
                    try native.testNativeHit(in: temp, stage: .probe)
                    test.includeAssertions(from: native)
                    try test.facts.merge(native.facts) { _, _ in throw PetError.test("重复的原生命中结果") }
                }
            }
        }
        try autoreleasepool { try test.testAdoption(in: temp) }
        try autoreleasepool {
            // Keep the legacy event clock and first-action coverage independent.
            let desk = SelfTest(art: test.art, output: output)
            try desk.testDesk(in: temp)
            test.includeAssertions(from: desk)
            try test.facts.merge(desk.facts) { _, _ in throw PetError.test("重复的桌面陪伴结果") }
        }
        try autoreleasepool { try test.testManagement(in: temp) }
        // LOCAL multi-instance compatibility is a separate fixture, never a product menu.
        try autoreleasepool { try test.testCompanions(in: temp) }
        try autoreleasepool { try test.testProactive(in: temp) }
        try test.testWindowFilter()
        try autoreleasepool { try test.testWindows(native: false, in: temp) }
        try test.testGeometryAndInput()
        try test.testVelocity()
        try test.testQuietTime()
        try autoreleasepool { try test.testLife(in: temp) }
        try autoreleasepool { try test.testBubbles(in: temp) }
        try test.testStorage(in: temp)
        try test.testRoutine(in: temp)
        try autoreleasepool { try test.testSprites() }
        try autoreleasepool { try test.testProfile(storage) }
        try test.testShortCues()
        try autoreleasepool { try test.testGroundAndDrag(in: temp) }
        try autoreleasepool { try test.testTouches(in: temp) }
        try autoreleasepool { try test.testGlide() }
        try autoreleasepool { try test.testPerformances() }
        try test.testHoverGate()
        try autoreleasepool { try test.testDesktopPlay(in: temp) }
        try autoreleasepool { try test.testRoam(in: temp) }
        try autoreleasepool { try test.testLedge(in: temp) }
        try autoreleasepool { try test.testChain(in: temp) }
        try autoreleasepool { try test.testBlow(in: temp) }
        var reopens = 0
        for _ in 0..<3 {
            try test.testReopen(storage)
            reopens += 1
        }
        let expected = Set(UInt32(1)...test.art.pack.info.clip_count)
        try test.expect(test.observedActions == expected, "实际动作与星月行为不符 \(test.observedActions.sorted())")
        try test.exportLiveTiles()
        // 过渡用例会等待自然趴卧，期间的随机动作不能占用上面独立回归的首次采样。
        try autoreleasepool { try test.testTransitions(in: temp) }
        test.facts["profile_reopens"] = reopens
        try test.finish("results.json")
    }

    #if PETVERSE_DEV
    static func runDeskOnly(output: URL) throws {
        let fm = FileManager.default
        let temp = fm.temporaryDirectory.appendingPathComponent(UUID().uuidString)
        try fm.createDirectory(at: temp, withIntermediateDirectories: true)
        defer { try? fm.removeItem(at: temp) }
        try fm.createDirectory(at: output, withIntermediateDirectories: true)
        let suite = SelfTest(art: try Artwork.bundled(), output: output)
        try suite.testWindowFilter()
        let stage = ProcessInfo.processInfo.environment["PV_DESK_CHECK"] ?? "all"
        guard ["guard", "s1", "s2", "s3", "s4", "s5", "all", "store", "management", "quit", "automatic", "mixed"].contains(stage) else {
            throw PetError.test("未知离屏阶段 \(stage)")
        }
        if stage == "quit" || stage == "automatic" || stage == "mixed" {
            for role in Builtin.allCases {
                let fixture = SelfTest(art: try Artwork.bundled(role), output: output)
                fixture.deskProof = suite.deskProof
                try autoreleasepool {
                    if stage == "quit" { try fixture.checkDeskQuit(in: temp) }
                    else if stage == "mixed" { try fixture.checkDeskMixed(in: temp, role: role) }
                    else { try fixture.checkAutomatic(in: temp, role: role) }
                }
                suite.includeAssertions(from: fixture)
            }
            suite.facts[stage] = suite.deskProof.extra
        } else if stage == "management" {
            try autoreleasepool { try suite.testManagement(in: temp) }
        } else if stage == "store" {
            try autoreleasepool { try suite.testAdoption(in: temp) }
            try autoreleasepool { try suite.testCompanions(in: temp) }
            try autoreleasepool { try suite.testLife(in: temp) }
            try suite.testStorage(in: temp)
            try suite.expect(suite.facts["native_store"] as? Bool == true, "新档写入或重开失败")
        } else {
            try suite.testDesk(in: temp, stage: stage)
        }
        try suite.finish("desk-dev.json")
    }

    static func runMenusOnly(output: URL, regression: Bool) throws {
        let fm = FileManager.default
        let temp = fm.temporaryDirectory.appendingPathComponent(UUID().uuidString)
        try fm.createDirectory(at: temp, withIntermediateDirectories: true)
        defer { try? fm.removeItem(at: temp) }
        try fm.createDirectory(at: output, withIntermediateDirectories: true)
        let suite = SelfTest(art: try Artwork.bundled(), output: output)
        if regression {
            try autoreleasepool { try suite.testAdoption(in: temp) }
            try autoreleasepool { try suite.testCompanions(in: temp) }
            try autoreleasepool { try suite.testBubbles(in: temp) }
            try autoreleasepool { try suite.testDesktopPlay(in: temp) }
            try autoreleasepool { try suite.testChain(in: temp) }
            try autoreleasepool { try suite.testLedge(in: temp) }
        } else {
            try autoreleasepool { try suite.testManagement(in: temp) }
        }
        try suite.finish(regression ? "regression-dev.json" : "management-dev.json")
    }

    static func runCompanionOnly(output: URL) throws {
        let fm = FileManager.default
        let temp = fm.temporaryDirectory.appendingPathComponent(UUID().uuidString)
        try fm.createDirectory(at: temp, withIntermediateDirectories: true)
        defer { try? fm.removeItem(at: temp) }
        try fm.createDirectory(at: output, withIntermediateDirectories: true)
        let suite = SelfTest(art: try Artwork.bundled(), output: output)
        try autoreleasepool { try suite.testSyntheticVisit(in: temp) }
        try autoreleasepool { try suite.testCompanion(in: temp) }
        try autoreleasepool { try suite.testAdoption(in: temp) }
        try autoreleasepool { try suite.testRoam(in: temp) }
        try autoreleasepool { try suite.testLedge(in: temp) }
        try autoreleasepool { try suite.testBlow(in: temp) }
        try suite.finish("companion-dev.json")
    }

    /// Only unordered panels and synthetic geometry. This route never
    /// substitutes for the complete native hit and compatibility suite.
    static func runBubbleOnly(output: URL) throws {
        let fm = FileManager.default
        let temp = fm.temporaryDirectory.appendingPathComponent(UUID().uuidString)
        try fm.createDirectory(at: temp, withIntermediateDirectories: true)
        defer { try? fm.removeItem(at: temp) }
        try fm.createDirectory(at: output, withIntermediateDirectories: true)
        let suite = SelfTest(art: try Artwork.bundled(), output: output)
        try autoreleasepool { try suite.testManifest(in: temp) }
        try autoreleasepool { try suite.testSprites() }
        try autoreleasepool { try SelfTest(art: Artwork.bundled(.qingya), output: output).testQingyaSheet() }
        try autoreleasepool { try suite.checkPlayStore(in: temp) }
        try autoreleasepool { try suite.testBlow(in: temp) }
        try suite.finish("bubble-dev.json")
    }
    #endif

    private func finish(_ filename: String) throws {
        try expect(!NSApp.isActive && NSApp.keyWindow == nil, "自测进程取得了焦点")
        try expect(!NSApp.windows.contains(where: { $0.isVisible }), "自测遗留可见窗口")
        facts["assertions"] = assertions
        facts["result"] = "passed"
        facts["actions"] = observedActions.sorted()
        facts["visible_windows_at_exit"] = NSApp.windows.filter(\.isVisible).count
        let json = try JSONSerialization.data(withJSONObject: facts, options: [.prettyPrinted, .sortedKeys])
        try json.write(to: output.appendingPathComponent(filename), options: .atomic)
        print("PetVerse 自测通过，共 \(assertions) 项断言。结果已写入自测目录。")
    }

    func expect(_ ok: @autoclosure () -> Bool, _ error: String, line: Int = #line) throws {
        if !ok() { throw PetError.test("第 \(line) 行，\(error)") }
        assertions += 1
    }

    func includeAssertions(from other: SelfTest) {
        if other !== self { assertions += other.assertions }
    }

    func require<T>(_ value: T?, _ error: String) throws -> T {
        guard let value else { throw PetError.test(error) }
        return value
    }

    // Repeated text/visual checks use the installed NSControl target and
    // action without waiting for the momentary highlight animation each time.
    // Also exercise performClick for every choice in the interaction tests.
    func sendButtonAction(_ button: NSButton) throws {
        let action = try require(button.action, "按钮未接入原生响应")
        let target = try require(button.target, "按钮没有响应对象")
        try expect(button.window != nil && button.isEnabled && !button.isHiddenOrHasHiddenAncestor &&
                   button.sendAction(action, to: target), "按钮未发送原生操作")
    }

    func observe(_ frame: PvFrameEx) throws {
        guard frame.hasPet else { return }
        try expect(frame.action == frame.clip+1 && frame.input_stamp != 0 && frame.event != 0 &&
                   frame.clip < art.pack.info.clip_count && frame.physical < art.pack.info.physical_count &&
                   (fixtureCells.isEmpty || (frame.tile < fixtureCells.count &&
                       fixtureCells[Int(frame.tile)] == frame.physical)),
                   "动作 \(frame.action) 和图块 \(frame.tile) 不匹配")
        observedActions.insert(frame.action)
    }

    /// 只推进到本动作的首张原画，保留换姿前后的动作、帧号与截止时间检查。
    func finishTransition(_ app: DesktopController, action: UInt32) throws {
        let engine = app.engine
        for _ in 0..<8 where engine.frame.has(PV_FLAG_TRANSITION) {
            try observe(engine.frame)
            let frame = engine.frame
            try expect(frame.action == action && app.pet.tile == frame.tile &&
                       Self.transitionTiles.contains(Int(frame.tile)) &&
                       (1...42).contains(frame.next_ms) && engine.step(frame.next_ms), "过渡被打断或没有按期推进")
            app.render()
        }
        try observe(engine.frame)
        try expect(engine.frame.action == action && engine.frame.tile < 207 &&
                   !engine.frame.has(PV_FLAG_TRANSITION), "未回到动作 \(action) 的原画")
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
        let normal = PetGesture.Limits.synthetic
        let face = TouchTicket(epoch: 1, token: 30, accepting: false)
        let paw = TouchTicket(epoch: 1, token: 70, accepting: false)
        for margin: TimeInterval in [0, 0.001] {
            _ = gesture.down(at: .zero, origin: .zero, time: 0, clickCount: 1, limits: normal, touch: face)
            _ = gesture.up(at: .zero, time: 0.01)
            let next = try require(gesture.deadline, "第一次单击没有保存期限") + margin
            let first = gesture.down(at: .zero, origin: .zero, time: next, clickCount: 2,
                                     limits: normal, touch: paw)
            _ = gesture.up(at: .zero, time: next + 0.01)
            try expect(first == .touch(face) && gesture.settle(at: next + 5) == .touch(paw),
                       "第二次按下覆盖了已超时单击的分区")
        }
        var trials = 0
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
                trials += 1
            }
        }
        let cases: [(CGFloat, CGFloat, TimeInterval, TimeInterval, CGFloat, CGFloat)] = [
            (12, -70, 0.08, 0.02, 87.5, -510.4167), (60, 70, 0.08, 0.02, 437.5, 510.4167),
            (-60, -70, 0.08, 0.02, -437.5, -510.4167), (0, -70, 0.08, 0.02, 0, -510.4167),
            (30, -70, 0.04, 0.05, 0, 0), (12, -70, 0.004, 0.003, 0, 0),
            (12, -70, 0.005, 0.003, 1500, -8750), (45, 60, 0.04, -0.01, 0, 0),
            (45, 60, 0.04, .nan, 0, 0), (45, 60, 0, 0, 0, 0)
        ]
        for (x, y, travel, hold, vx, vy) in cases {
            let point = CGPoint(x: x, y: y)
            _ = gesture.down(at: .zero, origin: .zero, time: 0, clickCount: 1, limits: normal)
            _ = gesture.move(to: point, time: travel)
            guard case .release(let speed) = gesture.up(at: point, time: travel + hold) else {
                throw PetError.test("拖动未释放")
            }
            try expect(abs(speed.x - vx) < 0.01 && abs(speed.y - vy) < 0.01, "末段插值释放速度错误")
            try expect(gesture.up(at: point, time: 1) == .none && gesture.settle(at: 5) == .none,
                       "重复释放或拖动后误点")
        }
        facts["double_click_trials"] = trials
        facts["synthetic_displays"] = base.displays.count
    }

    private func testQuietTime() throws {
        var clock: TimeInterval = 100
        let engine = try makeEngine(storage: .memory, uptime: { clock })
        engine.bounds(base.flip(base.displays[0].usable))
        try expect(engine.save(name: "时钟", renaming: false), "内存领养失败")
        engine.drag(to: CGPoint(x: 220, y: 555))
        engine.release(velocity: .zero)
        try settle(engine)
        engine.send(.openChat)
        try expect(engine.frame.event == PV_EVT_CHAT_OPEN && engine.frame.action == 63, "互动没有打开动画")
        try observe(engine.frame)
        try settle(engine)
        let start = engine.frame.x
        try expect(engine.frame.next_ms == 0 && engine.frame.idle, "互动未被动休眠")
        clock += 360
        let elapsed = engine.settleIdle()
        try expect(elapsed == 360_000 && engine.settleIdle() == 0, "静止间隔漏计或重复结算")
        try expect(engine.frame.x == start, "聊天时补走")
        engine.send(.closeChat)
        engine.send(.pause)
        clock += 360
        engine.send(.sit)
        try expect(engine.settleIdle() == 0 && engine.frame.x == start, "暂停期间交互未结算")
        clock += 3
        try expect(engine.settleIdle() == 3_000, "再次结算不准确")
        engine.send(.resume)
        facts["passive_elapsed_ms"] = elapsed
    }

    private func settle(_ engine: Engine) throws {
        for _ in 0..<450 {
            if engine.frame.idle && engine.frame.tile < 207 && !engine.frame.has(PV_FLAG_TRANSITION) { return }
            try expect(engine.step(16), "运动推进失败")
        }
        throw PetError.test("动作未回到待机")
    }

    func menu(_ title: String, on app: DesktopController, setting: Bool = false, bar: Bool = false) throws {
        var tracked = false
        try app.withMenu(inMenuBar: bar) { root in
            tracked = true
            let menu = setting ? try require(root.item(withTitle: "设置")?.submenu, "缺少设置子菜单") : root
            let index = menu.indexOfItem(withTitle: title)
            try expect(index >= 0 && menu.items[index].isEnabled, "缺少菜单命令「\(title)」")
            menu.performActionForItem(at: index)
        }
        try expect(tracked, "未跟踪管理菜单")
        try observe(app.engine.frame)
    }

    func mouse(_ type: NSEvent.EventType, _ app: DesktopController, at point: CGPoint,
               clicks: Int = 1, after delta: TimeInterval = 0.02, atTime: TimeInterval? = nil) throws {
        timestamp = atTime ?? (timestamp + delta)
        sequence += 1
        let pos = app.panel.convertPoint(fromScreen: app.desktop.flip(point))
        let event = try require(NSEvent.mouseEvent(with: type, location: pos, modifierFlags: [],
                                                  timestamp: timestamp, windowNumber: app.panel.windowNumber,
                                                  context: nil, eventNumber: sequence, clickCount: clicks,
                                                  pressure: 1), "无法创建本地测试事件")
        // Dispatch only to the owned window. Never post to the system event stream.
        if app.panel.isVisible {
            app.panel.sendEvent(event)
        } else {
            // Ordered-out pack panels never pass through the WindowServer.
            switch type {
            case .leftMouseDown: app.pet.mouseDown(with: event)
            case .leftMouseUp: app.pet.mouseUp(with: event)
            case .leftMouseDragged: app.pet.mouseDragged(with: event)
            case .rightMouseDown: app.pet.rightMouseDown(with: event)
            case .mouseMoved: app.pet.mouseMoved(with: event)
            default: throw PetError.test("不支持的离屏事件")
            }
        }
        try observe(app.engine.frame)
    }

    private func testProfile(_ storage: Engine.Storage) throws {
        let engine = try makeEngine(storage: storage, uptime: { 10 })
        let app = DesktopController(engine: engine, testDesktop: base)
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
        try testHoverAndRun(app)
        try testInteraction(app)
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
        let compact = ProfileCard(mode: .help, name: "", art: art, speech: engine.speech, compact: true)
        let host = ActionPanel(view: compact, title: "手势帮助", movable: false)
        defer { host.close() }
        try export(compact, "help-compact", dark: true)
        for view in [help, compact] {
            let labels = view.subviews.compactMap { $0 as? NSTextField }
            for (i, label) in labels.enumerated() {
                try expect(view.bounds.contains(label.frame) && label.intrinsicContentSize.width <= label.frame.width &&
                           !labels.dropFirst(i + 1).contains { $0.frame.intersects(label.frame) } &&
                           !view.confirm.frame.intersects(label.frame),
                           "手势帮助文字重叠或截断「\(label.stringValue)」")
            }
        }
        help.confirm.performClick(nil)
        try menu("暂停自主活动", on: app)
        if engine.frame.idle && engine.frame.action != 1 { try legacy(.stand, on: app) }
        try legacy(.sit, on: app)
        try expect(engine.frame.action == 15 && engine.frame.next_ms == 0, "暂停/坐下无效")
        try legacy(.stand, on: app)
        try expect(engine.frame.action == 1, "站立命令无效")
        try legacy(.walk, on: app)
        try expect(engine.frame.action == 3, "暂停后手动行走无效")
        try settle(engine)
        try menu("大一些（104 点）", on: app, setting: true)
        try menu("减弱动效", on: app, setting: true)
        try menu("找回桌宠", on: app)
        try expect(engine.frame.size == 104 && engine.frame.reduced == 1 && engine.frame.paused == 1,
                   "菜单设置未生效")
        try expect(!app.ticking, "离屏流程启动了动画计时器")
        try menu("退出 PetVerse", on: app)
    }

    private func testReopen(_ storage: Engine.Storage) throws {
        let engine = try makeEngine(storage: storage, uptime: { 10 })
        let app = DesktopController(engine: engine, testDesktop: base)
        app.start()
        defer { app.stop() }
        try expect(engine.frame.hasPet && app.profile == nil && engine.name == "月饼团子", "重启后昵称丢失")
        try expect(engine.frame.size == 104 && engine.frame.reduced == 1 && engine.frame.paused == 1,
                   "重启后设置丢失")
    }
}

extension SelfTest {
    private func testHoverAndRun(_ app: DesktopController) throws {
        let engine = app.engine
        app.trigger(.stand)
        try legacy(.sit, on: app)
        try finishTransition(app, action: 15)
        for _ in 0..<8 {
            try expect(engine.frame.action == 15, "坐下没有正面朝向")
            try sampleLiveTile(app)
            engine.step(250)
        }
        app.render()
        let rect = app.desktop.flip(app.panel.frame)
        let clear = CGPoint(x: rect.minX + 2, y: rect.minY + 2)
        let body = CGPoint(x: rect.midX, y: rect.midY)
        let mood = engine.frame.mood
        try expect(app.panel.acceptsMouseMovedEvents && app.pet.trackingAreas.contains {
            $0.owner === app.pet && $0.options.contains([.activeAlways, .mouseMoved, .mouseEnteredAndExited])
        }, "非激活窗口缺少本地鼠标跟踪")
        try mouse(.mouseMoved, app, at: clear)
        try expect(app.hoverPoint == nil && engine.frame.action == 15, "透明区触发悬停")
        try mouse(.mouseMoved, app, at: body)
        try expect(engine.frame.has(PV_FLAG_HOVER_PENDING) && app.hoverPoint != nil, "有效移入未开始计时")
        engine.step(200)
        app.render()
        try expect(engine.frame.action == 17, "实体停留后没有问候")
        for _ in 0..<8 {
            try sampleLiveTile(app)
            try mouse(.mouseMoved, app, at: body)
            engine.step(125)
        }
        try expect(engine.frame.has(PV_FLAG_INVITING) && engine.frame.mood == mood && app.interaction == nil &&
                   !app.gesture.isDown && app.gesture.deadline == nil, "悬停重复、加心情或引发点击")
        app.render()
        try mouse(.mouseMoved, app, at: clear)
        try expect(app.hoverPoint == nil, "移入透明区未解除悬停")
        engine.step(3717)
        try expect(engine.frame.event == PV_EVT_INVITE_TIMEOUT, "未按时进入收爪回应")
        engine.step(450)
        app.render()
        try expect(engine.frame.idle, "未在收爪后回到待机")
        try mouse(.mouseMoved, app, at: body)
        try expect(engine.frame.idle, "连续进出没有限流")
        let exit = try require(NSEvent.enterExitEvent(with: .mouseExited,
            location: CGPoint(x: -1, y: 48), modifierFlags: [], timestamp: timestamp,
            windowNumber: app.panel.windowNumber, context: nil, eventNumber: 1,
            trackingNumber: 1, userData: nil), "无法创建本地移出事件")
        app.pet.mouseExited(with: exit)
        try expect(app.hoverPoint == nil, "移出窗口没有解除悬停")
        for mode in [PetEvent.pause, .reduceMotion, .openChat] {
            if mode == .openChat { app.showInteraction() } else { app.trigger(mode) }
            try mouse(.mouseMoved, app, at: body)
            if mode == .openChat {
                try expect(app.hoverPoint == nil && engine.frame.event == PV_EVT_CHAT_OPEN, "悬停抢占互动开场")
                engine.step(740)
                app.render()
            }
            try expect(app.hoverPoint == nil && engine.frame.idle && app.nextWake == nil, "悬停打断安静模式或互动")
            if mode == .openChat { app.closeInteraction() }
            else { app.trigger(mode == .pause ? .resume : .normalMotion) }
        }
        try legacy(.run, on: app)
        let x = engine.frame.x
        let entry = try require(NSEvent.enterExitEvent(with: .mouseEntered,
            location: CGPoint(x: 48, y: 48), modifierFlags: [], timestamp: timestamp,
            windowNumber: app.panel.windowNumber, context: nil, eventNumber: 1,
            trackingNumber: 1, userData: nil), "无法创建本地移入事件")
        app.pet.mouseEntered(with: entry)
        try expect(app.hoverPoint == nil && engine.frame.action == 18, "走过静止指针误触悬停")
        try mouse(.mouseMoved, app, at: body)
        for _ in 0..<24 {
            try expect(engine.frame.action == 18, "手动小跑被打断")
            try sampleLiveTile(app)
            engine.step(16)
        }
        let speed = abs(engine.frame.x - x) / 0.384 / (engine.frame.size * 5 / 6)
        try expect(abs(speed - 2.5) < 0.05, "小跑速度错误")
        app.render()
        try expect(app.hoverPoint == nil, "宠物跑离指针后悬停状态残留")
        try settle(engine)
        app.render()
        facts["run_bodies_per_second"] = speed
    }

    private func testInteraction(_ app: DesktopController) throws {
        let engine = app.engine
        func center() -> CGPoint { CGPoint(x: engine.frame.rect.midX, y: engine.frame.rect.midY) }
        app.trigger(.stand)
        let mood = engine.frame.mood
        try mouse(.leftMouseDown, app, at: center())
        try expect(app.pet.pressed && engine.frame.mood == mood, "按下没有即时反馈或提前写入情绪")
        try mouse(.leftMouseUp, app, at: center())
        let deadline = try require(app.gesture.deadline, "未等待系统双击窗口")
        try mouse(.mouseMoved, app, at: center())
        try expect(app.hoverPoint == nil && app.gesture.deadline == deadline, "悬停覆盖待定单击")
        app.settleClick(at: deadline - 0.001)
        try expect(engine.frame.idle && app.interaction == nil, "轻点提前结算")
        app.settleClick(at: deadline + 0.001)
        try observe(engine.frame)
        try expect(engine.frame.action == 4 && app.gesture.deadline == nil, "单击未触发抚摸")
        try finishTransition(app, action: 4)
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
        let beforeChat = engine.frame.rect
        var replyCounts: [Int] = [], seatedReplies = 0
        for (index, button) in bubble.view.choices.enumerated() {
            var replies = Set<String>()
            for n in 0..<4 {
                button.performClick(nil)
                try observe(engine.frame)
                try expect(engine.frame.action == (index == 2 ? 2 : 4) &&
                           engine.frame.event == [PV_EVT_CHAT_GREET, PV_EVT_CHAT_AFFECTION, PV_EVT_CHAT_JOKE][index], "对话切换到意外动作")
                if engine.frame.rect == beforeChat { seatedReplies += 1 }
                let text = bubble.view.message
                try expect(!text.isEmpty && text != engine.speech.welcome.text, "互动无回应")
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
        try keyboardItem("本地互动", on: app)
        let button = try require(app.interaction?.view.dismissButton, "互动缺少显式关闭入口")
        button.performClick(nil)
        try expect(app.interaction == nil && app.pet.subviews.isEmpty, "关闭互动后有残留按钮")
        var cycles = 0
        for _ in 0..<100 {
            autoreleasepool {
                app.showInteraction()
                if app.interaction != nil { cycles += 1 }
                app.closeInteraction()
            }
        }
        try expect(cycles == 100 && app.interaction == nil, "反复互动未正常打开或收起")
        try settle(engine)
        app.render()
        try mouse(.rightMouseDown, app, at: center())
        try expect(engine.frame.idle && app.gesture.deadline == nil, "右键误触抚摸")
        facts["unique_replies_per_button"] = replyCounts
        try expect(seatedReplies == 12, "对话动作没有保持原地")
        facts["seated_replies"] = seatedReplies
        facts["interaction_cycles"] = cycles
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
            try observe(engine.frame)
            seen.insert(engine.frame.action)
            if engine.frame.idle { break }
            engine.step(16)
        }
        let driftLimit = 5 * engine.frame.size * 5 / 6
        try expect(seen.isSuperset(of: [49, 6, 7, 58]) && engine.frame.x > x && engine.frame.x - x <= driftLimit,
                   "高抛没有展翅、落地或惯性越界")
        app.render()
        try drag(to: CGPoint(x: 294, y: -670), horizontal: -60, rest: 0.01)
        try expect(app.display?.id == 3, "未切换到上方屏幕")
        let fromRight = engine.frame.x
        try settle(engine)
        try expect(engine.frame.x < fromRight && fromRight - engine.frame.x <= driftLimit, "向左快甩方向错误")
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
        try expect(engine.frame.action == 27 && engine.frame.has(PV_FLAG_HELD) &&
                   engine.frame.event == PV_EVT_DRAG_CATCH, "滑翔未被手动抓起打断")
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

    private func testGroundAndDrag(in temp: URL) throws {
        let engine = try seededEngine(in: temp, uptime: { 10 })
        let app = DesktopController(engine: engine, testDesktop: base)
        app.start()
        defer { app.stop() }
        app.panel.level = NSWindow.Level(Int(CGWindowLevelForKey(.minimumWindow)) + 1)
        app.panel.orderFrontRegardless()
        app.panel.display()
        try testPlay(app)
        try testDragging(app)
    }

    private func testPlay(_ app: DesktopController) throws {
        let engine = app.engine
        let area = base.flip(base.displays[0].usable)
        let floor = area.maxY - engine.frame.size

        // Grab drawn pixels even when the middle of the tile is transparent.
        func grab(_ x: CGFloat, _ y: CGFloat) throws -> CGPoint {
            app.render()
            let box = base.flip(app.panel.frame)
            for dy in 36..<90 {
                for dx in 4..<92 {
                    let offset = CGPoint(x: dx, y: dy)
                    let local = CGPoint(x: offset.x, y: box.height - offset.y)
                    guard app.pet.hitTest(local) === app.pet else { continue }
                    try mouse(.leftMouseDown, app, at: CGPoint(x: box.minX + offset.x, y: box.minY + offset.y))
                    let point = CGPoint(x: x + offset.x, y: y + offset.y)
                    try mouse(.leftMouseDragged, app, at: point, after: 0.2)
                    try expect(engine.frame.has(PV_FLAG_HELD) && [5,27,45,46].contains(engine.frame.action), "无法接管当前动作")
                    return point
                }
            }
            throw PetError.test("当前图块没有可抓取的像素")
        }
        func drop(_ x: CGFloat, _ y: CGFloat) throws {
            let point = try grab(x, y)
            try mouse(.leftMouseUp, app, at: point, after: 0.08)
        }
        func advance(_ ms: UInt32) throws {
            try expect(engine.frame.next_ms > 0 && engine.step(ms), "活动中的计时器缺失")
            try observe(engine.frame)
            app.render()
            try expect(base.displays[0].usable.contains(app.panel.frame), "动画窗口越过工作区")
        }

        // Deliver the last 48 × 48 pt entirely in mouse-up. In AppKit this
        // moves up and right, while the release velocity must be (+640,-640).
        let start = try grab(352, floor + 48)
        try mouse(.leftMouseUp, app, at: CGPoint(x: start.x + 48, y: start.y - 48), after: 0.075)
        try expect(engine.frame.action == 29 && engine.frame.event == PV_EVT_THROW_UP && engine.frame.flying &&
                   engine.frame.x == 400 && engine.frame.y == floor,
                   "释放位置没有包含最后一次位移")
        // 按落地事件停止采样。保留上抛高度、横向滑移，同时量出顶点后的滑翔速度。
        let body = engine.frame.size * 5 / 6
        var apex = engine.frame
        var flightMS = 0, glideMS = 0
        var lastSpeed: Double = 0
        var descent: CGFloat = 0
        while engine.frame.flying && flightMS < 5000 {
            let prior = engine.frame
            try advance(4)
            flightMS += 4
            let frame = engine.frame
            if frame.y < apex.y { apex = frame }
            try expect(frame.x > prior.x, "斜甩反向或提前停止")
            // Apex art overlays the start of the slow descent without
            // changing its trajectory or terminal speed.
            if [7, 51].contains(prior.action) && [7, 51].contains(frame.action) && frame.y > prior.y {
                glideMS += 4
                descent += frame.y - prior.y
                lastSpeed = (frame.y - prior.y) * 250
            }
        }
        let speed = descent * 1000 / (body * CGFloat(max(1, glideMS)))
        try expect(abs(apex.x - 524.05356) < 1 && abs(apex.y - floor + 81.92) < 1,
                   "斜上甩未到达弧线顶点")
        try expect(glideMS > 400 && speed > 0 && speed < 4 && descent > body && abs(lastSpeed - 176) < 1,
                   "顶点后没有展翼慢滑")
        try expect(engine.frame.action == 58 && engine.frame.event == PV_EVT_LAND_GLIDE && abs(engine.frame.x - 670.97453) < 1 && engine.frame.y == floor,
                   "斜甩横向滑行距离或落点错误")
        facts["arc_apex"] = [apex.x, apex.y]
        facts["arc_flight_ms"] = flightMS
        facts["glide_bodies_per_second"] = speed
        facts["glide_final_pt_per_second"] = lastSpeed
        facts["arc_landing"] = [engine.frame.x, engine.frame.y]
        let landedX = engine.frame.x
        try settle(engine)

        // Separate autonomous choices from the single manual interruption.
        // Hover, swats and invitations must never start on their own.
        var firstActivity: Int?
        var autonomous = Set<UInt32>()
        var idlePoses = Set<UInt32>()
        let washAt = 12_500
        var elapsed = 0
        while elapsed < 1_800_000 {
            if elapsed == washAt {
                try selectPerformance(app, index: 1)
                try expect(engine.frame.action == 22, "手动放稳后的安静期不能表演")
            }
            // 保留原有的 125 毫秒检查点，中间遇到更早的换帧也要采样。
            // 起身或俯身可能占用第一拍的大半，固定步长会漏掉扑星等动作的首格。
            let delta = min(125 - elapsed % 125, Int(engine.frame.next_ms))
            try expect(delta > 0 && engine.step(UInt32(delta)), "自主活动意外停表")
            elapsed += delta
            let frame = engine.frame
            try expect(![2, 17, 20, 21].contains(frame.action), "无输入时触发了仅限交互的动作")
            if elapsed <= 299_000 {
                try expect(frame.action != 3 && frame.action != 18 && abs(frame.x - landedX) < 1 &&
                           frame.y == floor, "落稳后自行移动")
            }
            if (22...26).contains(frame.action) && !(washAt..<washAt + 1500).contains(elapsed) {
                if firstActivity == nil { firstActivity = elapsed }
                autonomous.insert(frame.action)
                try observe(frame)
            } else if (9...11).contains(frame.action) {
                if firstActivity == nil { firstActivity = elapsed }
                if frame.tile < 207 && !frame.has(PV_FLAG_TRANSITION) && idlePoses.insert(frame.action).inserted {
                    try observe(frame)
                    app.render()
                    try export(app.pet, art.pack.text(PV_TEXT_CLIP_ID, frame.clip))
                }
            }
            if frame.action == 16 || frame.action == 19 {
                if firstActivity == nil { firstActivity = elapsed }
                if frame.action == 16 && !observedActions.contains(16) {
                    let menu = NSMenu()
                    app.populate(menu, inMenuBar: false)
                    try expect(menu.item(withTitle: "站起来") == nil && frame.has(PV_FLAG_CAN_STAND), "趴下时公开站姿能力或管理菜单错误")
                }
                try sampleLiveTile(app)
            }
            if elapsed >= 299_000 && autonomous.count == 5 && idlePoses.count == 3 && liveTiles.count == 40 { break }
        }
        try expect(autonomous == Set(22...26), "未在静置时实际观察到五种自主表演")
        facts["autonomous_performances"] = autonomous.sorted()
        try expect(idlePoses == Set(9...11) && observedActions.isSuperset(of: [16, 19]), "未观察到全部地面自主动作")
        facts["first_floor_activity_ms"] = firstActivity

        let high = try grab(450, 90)
        try mouse(.leftMouseUp, app, at: CGPoint(x: high.x - 48, y: high.y + 48), after: 0.075)
        try advance(100)
        try expect(engine.frame.x < 402 && engine.frame.y > 185, "向左下甩时丢失垂直速度")
        try drop(400, area.minY + 5)
        try advance(125)
        try expect(engine.frame.action == 14 && engine.frame.y == area.minY, "轻放未挂顶")
        try advance(1150)
        try expect(engine.frame.action == 14 && engine.frame.tile != 87, "挂顶没有换帧")
        try export(app.pet, "edge.hang")
        for right in [false, true] {
            let edge = right ? area.maxX - engine.frame.size : area.minX
            try drop(edge, 260)
            try advance(750)
            try expect(engine.frame.action == 12 && app.pet.facingLeft == right && engine.frame.x == edge,
                       "左右探头的镜像或位置错误")
            try export(app.pet, right ? "edge.peek-right" : "edge.peek-left")
            try advance(1250)
            try expect(engine.frame.action == 13 && app.pet.facingLeft == right, "探头后未切换爬降")
            let y = engine.frame.y
            try advance(50)
            try expect(engine.frame.y == y, "爬降缺少抓稳动作")
            try advance(290)
            let firstStep = engine.frame.y
            try advance(333)
            try expect(engine.frame.action == 13 && engine.frame.x == edge && y < firstStep &&
                       firstStep < engine.frame.y, "未沿边逐级爬降")
            if !right { try export(app.pet, "edge.climb") }
        }
        _ = try grab(480, area.minY)
        app.cancelGesture()
        try expect(engine.frame.action == 6 && !app.gesture.isDown, "捕获丢失误触挂顶")
        app.showInteraction()
        let bubble = try require(app.interaction, "顶部互动未打开")
        try expect(bubble.panel.frame.maxY == app.panel.frame.minY, "顶部互动气泡遮挡龙猫")
        try settle(engine)
        app.render()
        try expect(bubble.panel.frame.minY == app.panel.frame.maxY && engine.frame.next_ms == 0,
                   "落地后互动气泡未跟随或计时器未停止")
        app.closeInteraction()
    }
}
