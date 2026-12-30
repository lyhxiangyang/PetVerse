import AppKit

extension SelfTest {
    struct Pose {
        let ms: Int
        let frame: PvFrameEx
        let image: CGImage

        var tile: Int { Int(frame.tile) }
        var left: Bool { frame.facing_left != 0 }

        func record(since start: Int) -> [String: Any] {
            ["ms": ms - start, "action": frame.action, "tile": tile, "facing_left": frame.facing_left,
             "x": frame.x, "y": frame.y, "next_ms": frame.next_ms]
        }
    }

    typealias Strip = (title: String, poses: [Pose])

    /// 每个样本都来自正常调度后 PetView 的离屏重绘。图板和时序不再按格号去图集取图。
    func testTransitions(in temp: URL) throws {
        var board: [Strip] = []
        var traces: [[String: Any]] = []
        var seen = Set<Int>()
        var presses = 0
        for size in [96, 104] {
            for left in [false, true] {
                let shown = try playTransitions(in: temp, size: size, left: left, board: &board, traces: &traces,
                                                presses: &presses)
                try expect(shown == Set(207...214), "\(size) 点、镜像 \(left) 未实际绘制全部 8 个过渡格")
                seen.formUnion(shown)
            }
        }
        try drawTransitions(board)
        let json = try JSONSerialization.data(withJSONObject: traces, options: [.prettyPrinted, .sortedKeys])
        try json.write(to: output.appendingPathComponent("transitions.json"), options: .atomic)
        try expect(seen == Set(Self.transitionTiles), "未实际播完全部过渡格")
        facts["transition_seen"] = seen.sorted()
        facts["transition_sequences"] = traces.count
        facts["transition_presses"] = presses
    }

    private func playTransitions(in temp: URL, size: Int, left: Bool, board: inout [Strip],
                                 traces: inout [[String: Any]], presses: inout Int) throws -> Set<Int> {
        var time: TimeInterval = 100
        var ms: Int { Int(((time - 100) * 1000).rounded()) }
        let engine = try seededEngine(in: temp, uptime: { time })
        let area = base.flip(base.displays[0].usable)
        engine.bounds(area)
        let app = DesktopController(engine: engine, testDesktop: base)
        app.start()
        defer { app.stop() }
        app.trigger(size == 96 ? .size96 : .size104)
        app.panel.level = NSWindow.Level(Int(CGWindowLevelForKey(.minimumWindow)) + 1)
        app.panel.orderFrontRegardless()
        app.panel.display()

        var seen = Set<Int>()
        func snap() throws -> Pose {
            try autoreleasepool {
                let image = try require(try capturePose(app).cgImage, "过渡重绘失败")
                let pose = Pose(ms: ms, frame: engine.frame, image: image)
                try expect(pose.frame.size == Double(size) && app.pet.bounds.size == pose.frame.rect.size,
                           "过渡中改变了显示尺寸")
                if pose.frame.has(PV_FLAG_TRANSITION) {
                    try expect(Self.transitionTiles.contains(pose.tile), "过渡格超出已确认范围")
                    try expect((1...42).contains(pose.frame.next_ms), "过渡停留过久")
                    seen.insert(pose.tile)
                }
                return pose
            }
        }
        func tick() throws {
            let wake = try require(app.nextWake, "过渡期间丢失唤醒")
            // 下落时共用计时器可能先到达窗沿采样点。
            let delta = wake * 1000 - Double(engine.frame.next_ms)
            try expect(abs(delta) < 0.001 || (engine.frame.flying && delta < 0),
                       "格 \(engine.frame.tile) 计划等 \(wake * 1000) 毫秒，核心给出 \(engine.frame.next_ms)")
            time += wake
            app.advanceFrame()
            try observe(engine.frame)
        }
        func play(_ title: String, after prior: Pose? = nil, until done: () -> Bool) throws -> [Pose] {
            let start = ms
            var poses = prior.map { [$0] } ?? []
            for step in 0..<180 {
                let frame = engine.frame
                if step == 0 || frame.poseChanged(since: poses[poses.count - 1].frame) {
                    poses.append(try snap())
                }
                if done() {
                    traces.append(["name": title, "size_pt": size, "initial_left": left,
                                   "frames": poses.map { $0.record(since: start) }])
                    return poses
                }
                try tick()
            }
            throw PetError.test("「\(title)」未按期结束")
        }
        func show(_ title: String, _ poses: [Pose], mirror: Bool = false) {
            if size == 96 && left == mirror { board.append((title, poses)) }
        }
        func place(_ x: Double) {
            engine.drag(to: CGPoint(x: x, y: area.maxY - CGFloat(size)))
            engine.release(velocity: CGPoint(x: left ? -450 : 450, y: 0))
            app.render()
        }
        func loaf() throws -> Pose {
            place(500)
            for _ in 0..<180 where engine.frame.tile != 103 { try tick() }
            try expect(engine.frame.tile == 103 && app.pet.facingLeft == left, "未等到指定朝向的趴卧")
            return try snap()
        }
        func staticChange(_ title: String, after prior: Pose, path: [Int]) throws -> [Pose] {
            let clips = try play(title, after: prior) { engine.frame.tile < 207 && !engine.frame.has(PV_FLAG_TRANSITION) }
            try expect(clips.dropFirst().map(\.tile) == path &&
                       clips.dropFirst().map { $0.ms - clips[1].ms } == [0, 42, 84, 125, 167] &&
                       clips.allSatisfy { $0.frame.rect == prior.frame.rect && $0.left == left },
                       "「\(title)」的逐格顺序、位置、方向或时钟不符")
            return clips
        }

        place(500)
        let landing = try play("落地坐稳") { engine.frame.idle }
        try expect(landing.map(\.tile) == [42, 43, 44, 45, 214, 213, 212, 211, 95] &&
                   landing.last!.ms - landing[0].ms == 350 &&
                   landing.dropLast().allSatisfy { $0.frame.action == 8 && $0.left == left },
                   "落地收势未在 350 毫秒内接到正坐")
        show("落地坐稳", Array(landing.suffix(6)))

        // 手动放置后的安静期仍会自然换姿。记录真正的上一格，不能预设恰好是第 95 格。
        var previous = landing.last!
        for _ in 0..<180 where engine.frame.action != 16 {
            previous = try snap()
            try tick()
        }
        try expect(previous.frame.action == 15 && engine.frame.action == 16, "没有从正坐开始趴卧")
        let settle = try staticChange("正坐趴下", after: previous, path: [207, 208, 209, 210, 103])
        show("正坐趴下", settle)
        app.trigger(.sit)
        let up = try staticChange("趴卧起身", after: settle.last!, path: [210, 209, 208, 207, 95])
        show("趴卧起身", up)
        app.trigger(.stand)
        let turn = try staticChange("站起来", after: up.last!, path: [211, 212, 213, 214, 0])
        show("向右站起", turn)
        show("向左站起", turn, mirror: true)
        app.trigger(.sit)
        let sit = try staticChange("转身坐下", after: turn.last!, path: [214, 213, 212, 211, 95])
        show("转身坐下", sit)
        app.trigger(.stand)
        try tick()
        try tick()
        let interrupted = try snap()
        app.trigger(.sit)
        let back = try play("站起中途坐回") { engine.frame.tile == 95 }
        try expect(interrupted.tile == 213 && back.map(\.tile) == [213, 212, 211, 95] &&
                   back[0].left == interrupted.left && ms - interrupted.ms <= 125, "中途坐回没有沿当前姿势倒放")

        // 给行走和小跑分别预留 0.6 秒的直线距离，两次都应在行程内折返。
        for run in [false, true] {
            let name = run ? "小跑" : "散步"
            let speed = Double(size) * 5 / 6 * (run ? 2.5 : 1)
            let room = speed * 0.6
            let x = left ? area.minX + room : area.maxX - Double(size) - room
            place(x)
            for _ in 0..<16 where !engine.frame.idle { try tick() }
            let start = try snap()
            app.trigger(run ? .run : .walk)
            let trip = try play(name, after: start) { engine.frame.tile == 95 }
            let moving = trip.dropFirst().prefix { $0.frame.action == (run ? 18 : 3) || $0.frame.event == PV_EVT_TRAVEL_TURN }
            let duration = run ? 1000 : 1250
            let gait = run ? 119...126 : 8...17
            try expect(start.tile == 95 && moving.count > 12 &&
                       Set(moving.map(\.tile)).isSuperset(of: gait) &&
                       trip[moving.count + 1].ms - start.ms == duration &&
                       trip.suffix(5).map(\.tile) == [214, 213, 212, 211, 95], "\(name)漏步、超时或没有坐稳")
            for pose in moving {
                let distance = speed * Double(pose.ms - start.ms) / 1000
                let expected = x + (left ? -1 : 1) * min(distance, 2 * room - distance)
                try expect(abs(pose.frame.x - expected) < 0.01 && pose.frame.y == start.frame.y,
                           "\(name)过渡改变了原定轨迹")
            }
            // 起步和转弯可选取不同数量的中间姿势，按实际方向、顺序和截止时间验收。
            let intro = moving.prefix { (211...214).contains($0.tile) }
            let first = try require(moving.dropFirst(intro.count).first, "\(name)没有进入步态")
            try expect(!intro.isEmpty && intro.map(\.tile) == intro.map(\.tile).sorted() &&
                       first.ms - start.ms == (run ? 32 : 42) && gait.contains(first.tile) && first.left == left,
                       "\(name)起步过慢或漏过渡")
            let pivot = try require(moving.firstIndex { $0.left != left }, "\(name)未切换朝向")
            let entering = moving[..<pivot].reversed().prefix { (211...214).contains($0.tile) }
            let leaving = moving[pivot...].prefix { (211...214).contains($0.tile) }
            let begin = pivot - entering.count, end = pivot + leaving.count
            let turn = moving[end...].prefix { $0.frame.event == PV_EVT_TRAVEL_TURN }
            try expect(turn.map(\.tile) == [0, 217] && trip[end + 1].ms - trip[end].ms == 40 &&
                       trip[end + 2].ms - trip[end].ms == 80, "折返回应没有逐格显示")
            let before = trip[pivot - 1].frame, after = trip[pivot].frame
            try expect(before.action == after.action && before.tile == after.tile &&
                       before.facing_left != after.facing_left && after.poseChanged(since: before) &&
                       trip[pivot + 1].ms - trip[pivot].ms == (run ? 16 : 21),
                       "\(name)折返同格翻面没有取得新的换帧截止时间")
            try expect(entering.count >= 2 && entering.map(\.tile) == leaving.map(\.tile) &&
                       leaving.map(\.tile) == leaving.map(\.tile).sorted() &&
                       moving[pivot...].allSatisfy { $0.left != left } &&
                       abs(trip[pivot].ms - start.ms - 600) <= 1 &&
                       gait.contains(trip[begin - 1].tile) && gait.contains(trip[end + turn.count].tile),
                       "\(name)折返没有按期转向或镜像错误")
            show(name + "起步", Array(trip.prefix(8)))
            show(name + "折返", Array(trip[(begin - 1)...end]))
            if run { show("跑后坐稳", Array(trip.suffix(6))) }
        }

        func checkRise(_ poses: [Pose], action: UInt32, first: Int) throws -> [Pose] {
            let entered = poses.drop(while: { $0.frame.action != action })
            let rise = entered.prefix { (207...210).contains($0.tile) }
            let rest = Array(entered.dropFirst(rise.count))
            try expect(!rise.isEmpty && rise.map(\.tile) == rise.map(\.tile).sorted(by: >) &&
                       rise.allSatisfy { $0.frame.action == action && $0.left == left } &&
                       rest.first?.ms == rise.first!.ms + 84 && rest.first?.tile == first,
                       "从趴卧进入动作 \(action) 时丢失起身、延长节拍或跳过首格")
            return rest
        }
        for (index, title, first) in [(1, "起身洗脸", 147), (2, "伸懒腰", 159)] {
            let prior = try loaf()
            try selectPerformance(app, index: index)
            let clips = try play(title, after: prior) { engine.frame.idle }
            let poses = try checkRise(clips, action: UInt32(index == 0 ? 20 : 21 + index), first: first)
            let range = first..<(first + 12)
            try expect(poses.map(\.tile) == Array(range) + [95] && ms - prior.ms == 1500 &&
                       clips.allSatisfy { $0.frame.rect == prior.frame.rect && $0.left == left },
                       "「\(title)」从趴卧起身后漏帧、超时或改变了落点")
            show(title, Array(clips.prefix(8)))
        }

        let resting = try loaf()
        let box = base.flip(app.panel.frame)
        try mouse(.mouseMoved, app, at: CGPoint(x: box.midX, y: box.minY + box.height * 0.74))
        try expect(engine.frame.has(PV_FLAG_HOVER_PENDING), "趴卧时没有等待实体停留")
        let hover = try play("趴卧抬头举爪", after: resting) { engine.frame.awaitingHighFive }
        let greeting = try require(hover.first { $0.frame.has(PV_FLAG_HOVER_GREETING) }, "缺少问候首拍")
        try expect(greeting.ms - resting.ms == 200, "趴卧问候提前或超时")
        let offer = try checkRise(hover, action: 17, first: 111)
        try expect(offer.map(\.tile) == Array(111...118) + Array(135...140) &&
                   offer[8].ms - resting.ms == 1200 &&
                   ms - resting.ms == 1617, "趴卧悬停后回趴、遗漏抬头帧或推迟举爪")
        show("趴卧抬头", Array(hover.prefix(8)))
        show("竖耳", Array(offer.prefix(8)))
        show("准备击掌", Array(offer.suffix(8)))
        try mouse(.mouseMoved, app, at: CGPoint(x: box.minX + 2, y: box.minY + 2))
        let withdraw = try play("收爪正坐") { engine.frame.idle }
        try expect(withdraw.first { $0.frame.event == PV_EVT_INVITE_TIMEOUT }?.ms == resting.ms + 4917 &&
                   withdraw.last?.tile == 95 && ms - resting.ms == 5367, "收爪后没有准时保持正坐")

        _ = try loaf()
        presses += try testTransitionInput(app, tick: tick)
        return seen
    }

    private func testTransitionInput(_ app: DesktopController, tick: () throws -> Void) throws -> Int {
        let engine = app.engine
        let box = base.flip(app.panel.frame)
        let clear = CGPoint(x: box.minX + 2, y: box.minY + 2)
        let body = CGPoint(x: box.midX, y: box.minY + box.height * 0.68)
        var pressed = Set<UInt32>()
        try expect(engine.frame.tile == 103, "未能从趴卧测试过渡单击")
        for event in [PetEvent.sit, .stand] {
            app.trigger(event)
            for _ in 0..<4 {
                let frame = engine.frame
                try mouse(.leftMouseDown, app, at: clear)
                try mouse(.leftMouseUp, app, at: clear)
                try expect(!app.gesture.isDown && app.gesture.deadline == nil, "过渡透明区吞掉点击")
                try mouse(.leftMouseDown, app, at: body)
                try expect(app.pet.pressed && app.nextWake == nil && app.pet.tile == frame.tile, "按下时跳过当前姿势")
                try mouse(.leftMouseUp, app, at: body)
                try expect(app.gesture.pendingTouch != nil && frame.zone_set == 0 && engine.frame.mood == frame.mood,
                           "过渡时按下套用了前后动作的分区")
                pressed.insert(frame.tile)
                app.cancelGesture()
                try tick()
            }
        }
        try expect(pressed == Set(207...214), "按下测试没有经过全部 8 个过渡格")

        // 最后一格转身时按下，等系统双击期限期间已坐稳。同一个点此时属于肚子。
        app.trigger(.sit)
        for _ in 0..<3 { try tick() }
        try expect(app.pet.tile == 211, "没有到达坐下前的最后一格")
        try mouse(.leftMouseDown, app, at: body)
        try mouse(.leftMouseUp, app, at: body)
        let deadline = try require(app.gesture.deadline, "过渡格按下未进入单击判定")
        try tick()
        try expect(app.pet.tile == 95 && engine.frame.zone_set != 0 && app.gesture.pendingTouch != nil, "等待期间新分区覆盖了按下时的抚摸")
        app.settleClick(at: deadline)
        try expect(engine.frame.action == 4 && app.gesture.deadline == nil, "过渡抚摸延迟或误触打滚")

        app.trigger(.pause)
        app.trigger(.sit)
        app.trigger(.resume)
        app.trigger(.stand)
        try tick()
        try expect(app.pet.tile == 212, "拖动前的过渡格错误")
        try mouse(.leftMouseDown, app, at: body)
        let moved = CGPoint(x: body.x, y: body.y - 60)
        try mouse(.leftMouseDragged, app, at: moved, after: 0.2)
        try expect(engine.frame.action == 5 && (25...29).contains(app.pet.tile), "拖动没有直接接管过渡")
        try mouse(.leftMouseUp, app, at: moved, after: 0.1)
        try expect(engine.frame.flying && app.gesture.deadline == nil, "拖动松手后遗留了过渡或单击")
        for _ in 0..<80 where !engine.frame.idle { try tick() }
        for mode in [PetEvent.pause, .reduceMotion, .openChat] {
            app.trigger(.stand)
            try tick()
            try expect(app.pet.tile == 212, "安静模式前没有开始转身")
            app.trigger(mode)
            if mode == .openChat {
                try expect(engine.frame.event == PV_EVT_CHAT_OPEN && !engine.frame.has(PV_FLAG_TRANSITION),
                           "打开互动没有取代未完成的转身")
                for _ in 0..<16 where !engine.frame.idle { try tick() }
            }
            try expect(engine.frame.next_ms == 0 && app.nextWake == nil && app.pet.tile < 207 &&
                       !engine.frame.has(PV_FLAG_TRANSITION) &&
                       !engine.frame.has(PV_FLAG_HOVER_PENDING), "安静模式下过渡未停表")
            app.trigger(.sit)
            try expect(app.pet.tile == 95 && app.nextWake == nil, "安静模式下坐姿唤醒了计时器")
            app.trigger(mode == .pause ? .resume : (mode == .openChat ? .closeChat : .normalMotion))
        }
        return pressed.count
    }

    func drawTransitions(_ board: [Strip], name: String = "transitions", title: String = "星月的动作衔接") throws {
        let columns = board.map { $0.poses.count }.max() ?? 0
        let size = CGSize(width: 110 + columns * 108, height: board.count * 128 + 48)
        let sheet = try bitmap(size)
        let graphics = try require(NSGraphicsContext(bitmapImageRep: sheet), "无法绘制过渡预览")
        NSGraphicsContext.saveGraphicsState()
        defer { NSGraphicsContext.restoreGraphicsState() }
        NSGraphicsContext.current = graphics
        let cg = graphics.cgContext
        func label(_ text: String, x: Int, y: Int, pt: CGFloat, strong: Bool = false) {
            (text as NSString).draw(at: CGPoint(x: x, y: y), withAttributes: [
                .font: NSFont.systemFont(ofSize: pt, weight: strong ? .semibold : .regular),
                .foregroundColor: NSColor(hex: strong ? 0x463662 : 0x69597E)
            ])
        }
        cg.setFillColor(NSColor(hex: 0xF2EEF7).cgColor)
        cg.fill(CGRect(origin: .zero, size: size))
        label(title + "   ·   96 点", x: 18, y: Int(size.height) - 34, pt: 17, strong: true)
        label("逻辑格  /  相对本行首格的毫秒数", x: Int(size.width) - 212, y: Int(size.height) - 30, pt: 12)
        for (index, strip) in board.enumerated() {
            let y = (board.count - index - 1) * 128
            cg.setFillColor(NSColor(hex: index.isMultiple(of: 2) ? 0xFFFBF5 : 0xF9F6FC).cgColor)
            cg.fill(CGRect(x: 0, y: y, width: Int(size.width), height: 127))
            label(strip.title, x: 18, y: y + 56, pt: 15, strong: true)
            for (i, pose) in strip.poses.enumerated() {
                let step = columns * 108 / strip.poses.count
                let x = 104 + i * step + (step - 96) / 2
                cg.draw(pose.image, in: CGRect(x: x, y: y + 25, width: 96, height: 96))
                label("\(pose.tile)  /  \(pose.ms - strip.poses[0].ms) ms", x: x + 10, y: y + 6, pt: 11)
            }
        }
        try write(sheet, name)
    }
}
