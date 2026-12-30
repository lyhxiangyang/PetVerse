import AppKit

extension SelfTest {
    /// Replay the production selectors and local input on ordered-out panels.
    /// Only the caller knows the expected program, pictures and menu labels.
    func testPack() throws {
        PackStage.mark(.output)
        try FileManager.default.createDirectory(at: output, withIntermediateDirectories: true)
        let pack = art.pack, info = pack.info
        let samples = [0, 59, 60, 69, 70, 179, 180, 199, 200, 289, 290, 319, 320, 399, 400]
        var clock: TimeInterval = 100
        let edge = PvWindow(id: 1, left: 180, top: 360, right: 920, bottom: 600)
        let fixture = TalkFixture()
        func scene() throws -> DesktopController {
            PackStage.mark(.engine)
            let engine = try makeEngine(storage: .preview, uptime: { clock })
            try expect(engine.save(name: "", renaming: false), "内存领养失败")
            PackStage.mark(.panel)
            let app = DesktopController(engine: engine, testDesktop: base, testSignals: fixture.signals,
                                        testPresenter: fixture.present, testWindows: { _ in [edge] })
            PackStage.mark(.start)
            app.start(recover: true)
            try expect(engine.frame.idle && engine.frame.size == 96 && app.profile == nil &&
                       !app.panel.isVisible && !app.ticking, "预览未在隐藏窗口中坐稳")
            return app
        }

        let first = try scene()
        defer { first.stop() }
        PackStage.mark(.menu)
        let root = NSMenu()
        first.populate(root, inMenuBar: false)
        let bar = NSMenu()
        first.populate(bar, inMenuBar: true)
        try expect(first.engine.frame.event == PV_EVT_POSE_BASE && first.engine.frame.has(PV_FLAG_CAN_SIT),
                   "预览初始姿态不是可坐下的基础姿态")
        var titles = [String]()
        for (i, surface) in [root, bar].enumerated() {
            try expect(surface.items.allSatisfy { $0.submenu == nil || $0.title == "设置" } &&
                       ["学节奏…","吹泡泡…","包内表演","坐下","站起来"].allSatisfy { surface.item(withTitle: $0) == nil },
                       "管理菜单混入预览能力")
            try first.withKeyboard(inMenuBar: i == 1) { menu in
                let bubble = CharacterPack.bubbleEvents.allSatisfy { pack.capability($0) == PV_CAP_DIRECT }
                let echo = CharacterPack.echoEvents.allSatisfy(pack.supports)
                try expect(menu.item(withTitle: "向左跳") == nil && menu.item(withTitle: "向右跳") == nil &&
                           (menu.item(withTitle: "吹泡泡…")?.isEnabled == true) == bubble &&
                           (menu.item(withTitle: "学节奏…") != nil) == echo &&
                           (menu.item(withTitle: "击掌") != nil) == pack.hasInvite, "预览能力或禁跳错误")
                try expect(menu.item(withTitle: "坐下") == nil && menu.item(withTitle: "站起来") == nil &&
                           first.engine.frame.has(PV_FLAG_CAN_STAND) == pack.supports(PV_EVT_POSE_STAND), "基础姿态或站立能力错误")
                titles = (menu.item(withTitle: "击掌").map { [$0.title] } ?? []) +
                    (menu.item(withTitle: "包内表演")?.submenu?.items.map(\.title) ?? [])
                try expect(titles.count == info.menu_count && titles == first.engine.menuLabels, "框架与作者索引错误")
            }
        }
        let pro = first.engine.proactive
        let settings = talkMenu(first)
        try expect(!first.proactive.active && first.proactive.deadline == nil && pro.next_ms == 0 &&
                   pro.options == 0 && pro.token == 0 && pro.hasExamples && !pro.available && !pro.maySample && settings != nil &&
                   settings?.item(withTitle:"允许主动说话") == nil, "内存档有自动入口、时钟或授权")
        try expect(settings?.item(withTitle:"看看示例")?.isEnabled == true, "缺少框架示例入口")
        do {
            let pose = first.engine.frame
            try selectTalk("看看示例", on:first)
            let example = try require(first.proactive.view, "内存包未打开手动示例")
            try expect(example.manual && example.drawn && example.speech.drawn &&
                       example.buttons.allSatisfy { $0.drawn } && fixture.draws == 1 &&
                       !first.proactive.active && first.engine.proactive.token == 0 &&
                       fixture.idleReads == 0 && fixture.gateReads == 0,
                       "外包示例未绘制完整，或产生正式状态或读取")
            example.closeButton.performClick(nil)
            try expect(first.proactive.panel == nil && !first.engine.frame.poseChanged(since:pose),
                       "外包示例改变了动作")
        }
        try expect(first.engine.configure(PV_PRO_ON | PV_PRO_IDLE, origin: first.engine.epoch) == false &&
                   first.engine.proactive.options == 0 && first.engine.proactive.next_ms == 0 &&
                   fixture.gateReads == 0 && fixture.idleReads == 0, "外包意外获得主动权限")
        for (event, title) in [(PV_EVT_TRAVEL_WALK, "走几步"), (PV_EVT_TRAVEL_RUN, "小跑几步"),
                               (PV_EVT_TOUCH_PAT, first.engine.speech.pat)] {
            if !pack.supports(event) { try expect(root.item(withTitle: title) == nil, "无能力仍显示菜单命令") }
        }
        if !pack.supports(PV_EVT_ANSWER_SPARK) {
            try expect(first.engine.example(id: 19) == nil && first.engine.example(id: 26) == nil &&
                       first.engine.example(id: 3) != nil, "缺少动作仍提供相应邀请或误删一般话语")
        }
        let face = CGPoint(x: 0.43, y: 0.42), zone = CGPoint(x: 0.32, y: 0.72)
        func local(_ point: CGPoint, _ app: DesktopController) -> CGPoint {
            let bounds = app.pet.bounds
            return CGPoint(x: (app.pet.facingLeft ? 1 - point.x : point.x) * bounds.width,
                           y: (1 - point.y) * bounds.height)
        }
        let name = first.engine.name
        let alpha = first.pet.hitTest(local(face, first)) === first.pet
        let clear = first.pet.hitTest(CGPoint(x: 0.5, y: first.pet.bounds.height - 0.5)) == nil
        var report: [String: Any] = [
            "id": pack.text(PV_TEXT_ID), "version": pack.text(PV_TEXT_VERSION), "schema": info.schema,
            "examples_drawn": fixture.draws,
            "proactive_available": pro.available, "proactive_wake": pro.next_ms, "proactive_options": pro.options,
            "cell": info.cell, "columns": info.columns, "rows": info.rows, "baseline": info.baseline,
            "default_name": name, "menu": titles, "samples_ms": samples,
            "alpha_hit": alpha, "corner_passthrough": clear, "end_clip": ""
        ]
        try expect(name == pack.text(PV_TEXT_DEFAULT_NAME), "空昵称未采用角色包的名字")
        var firstClips: [String] = []
        for index in titles.indices {
            if index == 1 { PackStage.mark(.otherMenus) }
            let app = try scene()
            defer {
                PackStage.mark(.stop)
                app.stop()
            }
            PackStage.mark(.menuAction)
            try selectPerformance(app, index: index, status: true)
            firstClips.append(pack.text(PV_TEXT_CLIP_ID, app.engine.frame.clip))
            PackStage.mark(.capture)
            _ = try capturePose(app)
            if index == 0 {
                try legacy(.sit, on: app)
                try expect(app.engine.frame.event == PV_EVT_POSE_BASE, "表演期间无法从公开接口坐回基础姿态")
            }
        }
        report["menu_first_clips"] = firstClips

        func replay(_ key: String, touch: CGPoint? = nil, reduced: Bool = false, turn: Bool = false) throws {
            let app = try scene()
            defer { app.stop() }
            let engine = app.engine
            if turn {
                engine.drag(to: CGPoint(x: 480, y: engine.frame.y))
                engine.release(velocity: CGPoint(x: 450, y: 0))
                engine.step(350)
                app.render()
            }
            report[key + "_flipped"] = app.pet.facingLeft
            report[key + "_tiles"] = [UInt32]()
            report[key + "_clip"] = ""
            if let touch {
                let point = local(touch, app)
                guard app.pet.hitTest(point) === app.pet else { return }
                let p = base.flip(app.panel.convertPoint(toScreen: point))
                try mouse(.leftMouseDown, app, at: p)
                try expect(app.gesture.isDown && app.pet.pressed, "实体点击未按下")
                try mouse(.leftMouseUp, app, at: p)
                let deadline = try require(app.gesture.deadline, "未进入单击判定")
                let ticket = app.gesture.pendingTouch
                let before = engine.frame
                app.settleClick(at: deadline)
                if let ticket {
                    try expect(engine.commit(ticket) == PV_PACK_REJECTED, "凭据能重复提交")
                } else {
                    try expect(engine.frame.input_stamp == before.input_stamp && engine.frame.mood == before.mood &&
                               !engine.frame.poseChanged(since: before), "空部位误触或改变状态")
                }
            } else {
                guard let index = titles.indices.last else { return }
                if reduced { app.trigger(.reduceMotion) }
                try selectPerformance(app, index: index)
            }
            report[key + "_clip"] = pack.text(PV_TEXT_CLIP_ID, engine.frame.clip)
            var tiles: [UInt32] = [], clips: [String] = [], remaining: [UInt32] = []
            var previous = 0
            for sample in samples {
                if sample > previous {
                    clock += Double(sample - previous) / 1000
                    app.advanceFrame()
                    previous = sample
                }
                let frame = engine.frame
                let image = try capturePose(app, scale: 1)
                if sample == 0 && (key == "face" || key == "menu") {
                    try write(image, key)
                }
                tiles.append(frame.physical)
                clips.append(pack.text(PV_TEXT_CLIP_ID, frame.clip))
                remaining.append(frame.next_ms)
            }
            report[key + "_tiles"] = tiles
            report[key + "_clips"] = clips
            report[key + "_next_ms"] = remaining
            if key == "menu" || titles.isEmpty && key == "face" { report["end_clip"] = clips.last }
        }
        PackStage.mark(.menuReplay)
        try replay("menu")
        PackStage.mark(.face)
        try replay("face", touch: face)
        PackStage.mark(.zone)
        try replay("zone", touch: zone)
        PackStage.mark(.reduced)
        try replay("reduced", reduced: true)
        PackStage.mark(.turned)
        try replay("turned_zone", touch: zone, turn: true)
        PackStage.mark(.opposite)
        try replay("opposite", touch: CGPoint(x: 1 - zone.x, y: zone.y))

        let conversation = try scene()
        defer { conversation.stop() }
        let mood = conversation.engine.frame.mood
        PackStage.mark(.chat)
        conversation.showInteraction()
        let chat = try require(conversation.interaction?.view, "本地互动未打开")
        try expect(chat.message == conversation.engine.speech.welcome.text && chat.line.style == .cloud, "欢迎语与框架不符")
        report["welcome_text"] = chat.message
        report["welcome_bubble"] = chat.line.style.code
        PackStage.mark(.greeting)
        chat.choices[0].performClick(nil)
        report["greet_reply"] = chat.message
        report["greet_bubble"] = chat.line.style.code
        report["greet_clip"] = pack.text(PV_TEXT_CLIP_ID, conversation.engine.frame.clip)
        try expect(conversation.engine.frame.mood == mood, "对话误触奖励")
        _ = try capturePose(conversation)

        PackStage.mark(.passive)
        let passive = try scene()
        defer { passive.stop() }
        let still = passive.engine.frame
        report["can_walk"] = still.has(PV_FLAG_CAN_WALK)
        report["can_run"] = still.has(PV_FLAG_CAN_RUN)
        var started: [String] = []
        var moved = false
        func advancePassive() throws {
            let before = passive.engine.frame
            try expect(passive.engine.step(100), "自主回放停止")
            let after = passive.engine.frame
            moved = moved || after.rect != still.rect
            if before.idle && !after.idle { started.append(pack.text(PV_TEXT_CLIP_ID, after.clip)) }
        }
        for _ in 0..<250 { try advancePassive() }
        report["autonomous_starts"] = started
        // A second draw may repeat. Keep the same pet and cadence through
        // the actual third start, with a hard limit of 60 s from adoption.
        for _ in 250..<600 {
            if started.count >= 3 { break }
            try advancePassive()
        }
        report["autonomous_coverage"] = started
        report["autonomous_moved"] = moved

        // Exercise the same sleep and wake path even for old/minimal packs.
        // No clip ID or package name participates in the selection.
        let calendar = Clock()
        PackStage.mark(.adoption)
        let returning = try lifeHost(calendar, storage: .preview)
        defer { returning.stop() }
        let resting = returning.engine.frame
        returning.environmentChanged(Notification(name: NSWorkspace.willSleepNotification))
        calendar.advance(4 * 3_600_000)
        PackStage.mark(.wake)
        returning.environmentChanged(Notification(name: NSWorkspace.didWakeNotification))
        calendar.advance(750)
        returning.advanceFrame()
        let state = try require(returning.engine.life, "角色包重逢缺少快照")
        let active = state.flags & PV_LIFE_REUNION_ACTIVE != 0
        report["reunion_clip"] = active ? pack.text(PV_TEXT_CLIP_ID, returning.engine.frame.clip) : ""
        report["reunion_day"] = state.days
        try expect(returning.interaction == nil && (!active || returning.engine.frame.rect == resting.rect),
                   "角色包重逢占用界面或发生位移")
        _ = try capturePose(returning)

        PackStage.mark(.ledge)
        let engine = first.engine
        engine.drag(to: CGPoint(x: 420, y: edge.top - pack.foot(96) + 2))
        first.render()
        try expect(engine.frame.has(PV_FLAG_HELD), "缺少抓取状态")
        report["hold_tile"] = engine.frame.physical
        if !pack.supports(PV_EVT_DRAG_HOLD) {
            try expect(pack.capability(PV_EVT_DRAG_HOLD) == PV_CAP_SAFE_POSE && engine.frame.event == PV_EVT_DRAG_HOLD,
                       "缺少抓取专图未使用安全画面或改变了物理状态")
        }
        _ = try capturePose(first)
        engine.windows([edge])
        engine.release(velocity: .zero)
        engine.step(350)
        first.render()
        let error = abs(engine.frame.y + pack.foot(96) - edge.top)
        try expect(engine.frame.idle && engine.support == edge.id && error <= 1e-6, "窗沿基线不正确")
        report["ledge_error_pt"] = error
        first.trigger(.size104)
        let largeError = abs(engine.frame.y + pack.foot(104) - edge.top)
        try expect(engine.frame.size == 104 && engine.support == edge.id && largeError <= 1e-6, "缩放时脚底离开窗沿")
        report["ledge_error_104_pt"] = largeError
        if !pack.supports(PV_EVT_TOUCH_PAT) && !pack.supports(PV_EVT_TOUCH_PART) && alpha {
            let silent = try scene()
            defer { silent.stop() }
            let p = base.flip(silent.panel.convertPoint(toScreen: local(face, silent)))
            for click in 1...2 {
                try mouse(.leftMouseDown, silent, at: p, clicks: click)
                try mouse(.leftMouseUp, silent, at: p, clicks: click)
            }
            try expect(silent.interaction != nil && silent.gesture.pendingTouch == nil, "零票吞掉了双击")
            silent.closeInteraction()
            try mouse(.leftMouseDown, silent, at: p)
            try mouse(.leftMouseDragged, silent, at: CGPoint(x: p.x - 24, y: p.y - 50))
            try expect(silent.gesture.dragging && silent.engine.frame.has(PV_FLAG_HELD), "零票吞掉了拖动")
            silent.cancelGesture()
            try expect(!silent.gesture.isDown && !silent.engine.frame.has(PV_FLAG_EDGE), "取消拖动错误贴边")
        }
        if pack.info.clip_count == 1 && !pack.supports(PV_EVT_AIR_RISE) && !pack.supports(PV_EVT_AIR_FALL) {
            let minimal = try scene()
            defer { minimal.stop() }
            try checkFallbackFlight(minimal)
        }
        try expect(!NSApp.isActive && NSApp.keyWindow == nil && !NSApp.windows.contains(where: \.isVisible),
                   "角色包自测窗口意外显示或激活")
        report["passed"] = true
        PackStage.mark(.report)
        let json = try JSONSerialization.data(withJSONObject: report, options: [.prettyPrinted, .sortedKeys])
        try json.write(to: output.appendingPathComponent("report.json"), options: .atomic)
        PackStage.mark(.cleanup)
    }

    /// On the single-picture fixture the physical state and deadlines
    /// must advance even though the rendered character never changes.
    private func checkFallbackFlight(_ app: DesktopController) throws {
        let engine = app.engine, pack = engine.art.pack
        let idle = engine.frame
        let poses = [PV_EVT_AIR_RISE, PV_EVT_AIR_FALL, PV_EVT_LAND,
                     PV_EVT_LAND_THROW, PV_EVT_LAND_HARD, PV_EVT_LAND_SOFT]
        try expect(poses.allSatisfy { pack.capability($0) == PV_CAP_SAFE_POSE },
                   "最小包的借图被当作作者授权")
        // Keep this vertical throw to the right of the synthetic ledge.
        let start = CGPoint(x: 980, y: 250)
        engine.drag(to: start)
        engine.release(velocity: CGPoint(x: 0, y: -420))
        var events: [UInt32] = []
        var highest = start.y
        for _ in 0..<200 where !engine.frame.idle {
            let frame = engine.frame
            highest = min(highest, frame.y)
            try expect(frame.physical == idle.physical && frame.input_stamp != 0 && frame.next_ms > 0 &&
                       frame.x == start.x && pack.capability(frame.event) == PV_CAP_SAFE_POSE &&
                       !frame.has(PV_FLAG_TAPPABLE) && !frame.has(PV_FLAG_EDGE), "安全画面吞掉物理状态或开放了触摸")
            if frame.event != events.last {
                events.append(frame.event)
                app.render()
                _ = try capturePose(app, scale: 1)
            }
            try expect(engine.step(min(frame.next_ms, 16)), "安全画面物理时钟停滞")
        }
        try expect(events.count == 3 && events[0] == PV_EVT_AIR_RISE && events[1] == PV_EVT_AIR_FALL &&
                   [PV_EVT_LAND_THROW, PV_EVT_LAND_HARD].contains(events[2]) && highest < start.y &&
                   engine.frame.idle && engine.support == 0 && engine.frame.y == idle.y &&
                   engine.frame.physical == idle.physical, "缺少专图的上抛、下落或落地阶段错误")
    }

    func selectPerformance(_ app: DesktopController, index: Int, status: Bool = false) throws {
        try app.withKeyboard(inMenuBar: status) { root in
            let hasInvite = app.art.pack.hasInvite
            if hasInvite && index == 0 {
                let i = root.indexOfItem(withTitle: "击掌")
                try expect(i >= 0 && root.items[i].isEnabled, "缺少有效框架击掌")
                root.performActionForItem(at: i)
            } else {
                let menu = try require(root.item(withTitle: "包内表演")?.submenu, "缺少作者表演子菜单")
                let local = index - (hasInvite ? 1 : 0)
                try expect(menu.items.indices.contains(local) && menu.items[local].isEnabled &&
                           root.items.contains(where: { $0.submenu === menu && $0.isEnabled }) &&
                           menu.items.map(\.title) == Array(app.engine.menuLabels.dropFirst(hasInvite ? 1 : 0)),
                           "作者条目顺序或状态错误")
                menu.performActionForItem(at: local)
            }
        }
        try expect(app.lastPerformance == UInt32(index), "菜单项未被核心接受")
        try observe(app.engine.frame)
    }
}
