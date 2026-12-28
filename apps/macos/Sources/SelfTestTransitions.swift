import AppKit

extension SelfTest {
    private struct Pose {
        let ms: Int
        let frame: PvFrame
        let image: CGImage

        var tile: Int { Int(frame.tile) }
        var left: Bool { frame.facing_left != 0 }

        func record(since start: Int) -> [String: Any] {
            ["ms": ms - start, "action": frame.action, "tile": tile, "facing_left": frame.facing_left,
             "x": frame.x, "y": frame.y, "next_ms": frame.next_ms]
        }
    }

    private typealias Strip = (title: String, poses: [Pose])

    /// 每个样本都来自正常调度后 PetView 的离屏重绘。图板和时序不再按格号去图集取图。
    func testTransitions() throws {
        var board: [Strip] = []
        var traces: [[String: Any]] = []
        var seen = Set<Int>()
        for size in [96, 104] {
            for left in [false, true] {
                let shown = try playTransitions(size: size, left: left, board: &board, traces: &traces)
                try expect(shown == Set(223...230), "\(size) 点、镜像 \(left) 未实际绘制全部 8 个过渡格")
                seen.formUnion(shown)
            }
        }
        try drawTransitions(board)
        let json = try JSONSerialization.data(withJSONObject: traces, options: [.prettyPrinted, .sortedKeys])
        try json.write(to: output.appendingPathComponent("transitions.json"), options: .atomic)
        facts["transition_seen"] = seen.sorted()
        facts["transition_sequences"] = traces.count
    }

    private func playTransitions(size: Int, left: Bool, board: inout [Strip],
                                 traces: inout [[String: Any]]) throws -> Set<Int> {
        var time: TimeInterval = 100
        var ms: Int { Int(((time - 100) * 1000).rounded()) }
        let engine = try Engine(storage: .memory, uptime: { time })
        let area = base.flip(base.displays[0].usable)
        engine.bounds(area)
        try expect(engine.save(name: "星月", renaming: false), "过渡自测领养失败")
        let app = DesktopController(engine: engine, art: art, testDesktop: base)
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
                if Artwork.transitionTiles.contains(pose.tile) {
                    try expect((1...42).contains(pose.frame.next_ms), "过渡停留过久")
                    seen.insert(pose.tile)
                }
                return pose
            }
        }
        func tick() throws {
            let wake = try require(app.nextWake, "过渡期间丢失唤醒")
            try expect(abs(wake * 1000 - Double(engine.frame.next_ms)) < 0.001,
                       "客户端没有采用核心给出的最近换帧时间")
            time += wake
            app.advanceFrame()
            try observe(engine.frame)
        }
        func play(_ title: String, after prior: Pose? = nil, until done: () -> Bool) throws -> [Pose] {
            let start = ms
            var poses = prior.map { [$0] } ?? []
            for step in 0..<180 {
                let frame = engine.frame
                if step == 0 || poses.last?.tile != Int(frame.tile) ||
                    poses.last?.frame.action != frame.action || poses.last?.left != (frame.facing_left != 0) {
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
        func staticChange(_ title: String, after prior: Pose, path: [Int]) throws -> [Pose] {
            let clips = try play(title, after: prior) { engine.frame.tile < 223 }
            try expect(clips.dropFirst().map(\.tile) == path &&
                       clips.dropFirst().map { $0.ms - clips[1].ms } == [0, 42, 84, 125, 167] &&
                       clips.allSatisfy { $0.frame.rect == prior.frame.rect && $0.left == left },
                       "「\(title)」的逐格顺序、位置、方向或时钟不符")
            return clips
        }

        place(500)
        let landing = try play("落地坐稳") { engine.frame.idle }
        try expect(landing.map(\.tile) == [42, 43, 44, 45, 230, 229, 228, 227, 95] &&
                   landing.last!.ms - landing[0].ms == 350 &&
                   landing.dropLast().allSatisfy { $0.frame.action == 8 && $0.left == left },
                   "落地收势未在 350 毫秒内接到正坐")
        show("落地坐稳", Array(landing.suffix(6)))

        // 手动放置后的安静期仍会自然换姿。记录真正的上一格，不能预设恰好是第 95 格。
        var previous = try snap()
        for _ in 0..<180 where engine.frame.action != 16 {
            previous = try snap()
            try tick()
        }
        try expect(previous.frame.action == 15 && engine.frame.action == 16, "没有从正坐开始趴卧")
        let settle = try staticChange("正坐趴下", after: previous, path: [223, 224, 225, 226, 103])
        show("正坐趴下", settle)
        app.trigger(.sit)
        let up = try staticChange("趴卧起身", after: settle.last!, path: [226, 225, 224, 223, 95])
        show("趴卧起身", up)
        app.trigger(.stand)
        let turn = try staticChange("站起来", after: up.last!, path: [227, 228, 229, 230, 0])
        show("向右站起", turn)
        show("向左站起", turn, mirror: true)
        app.trigger(.sit)
        let sit = try staticChange("转身坐下", after: turn.last!, path: [230, 229, 228, 227, 95])
        show("转身坐下", sit)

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
            let moving = trip.dropFirst().prefix { $0.frame.action == (run ? 18 : 3) }
            let duration = run ? 1000 : 1250
            let gait = run ? 119...126 : 8...17
            try expect(start.tile == 95 && moving.count > 12 &&
                       Set(moving.map(\.tile)).isSuperset(of: gait) &&
                       trip[moving.count + 1].ms - start.ms == duration &&
                       trip.suffix(5).map(\.tile) == [230, 229, 228, 227, 95], "\(name)漏步、超时或没有坐稳")
            for pose in moving {
                let distance = speed * Double(pose.ms - start.ms) / 1000
                let expected = x + (left ? -1 : 1) * min(distance, 2 * room - distance)
                try expect(abs(pose.frame.x - expected) < 0.01 && pose.frame.y == start.frame.y,
                           "\(name)过渡改变了原定轨迹")
            }
            let pivot = try require(moving.firstIndex { $0.left != left }, "\(name)未切换朝向")
            try expect(pivot >= 3 && pivot + 2 <= moving.endIndex &&
                       trip[(pivot - 2)...(pivot + 1)].map(\.tile) == [230, 227, 227, 230] &&
                       trip[pivot - 1].left == left && trip[pivot + 1].left != left &&
                       abs(trip[pivot].ms - start.ms - 600) <= 1, "\(name)折返没有跨过正面姿势")
            try expect(moving.prefix(2).map(\.tile) == [227, 229] &&
                       trip[3].ms - start.ms == (run ? 32 : 42) && gait.contains(trip[3].tile),
                       "\(name)起步过慢或漏过渡")
            show(name + "起步", Array(trip.prefix(6)))
            show(name + "折返", Array(trip[(pivot - 3)...(pivot + 2)]))
            if run { show("跑后坐稳", Array(trip.suffix(6))) }
        }

        place(500)
        for _ in 0..<180 where engine.frame.tile != 103 { try tick() }
        let loaf = try snap()
        try expect(loaf.tile == 103, "悬停前未等到趴卧")
        let box = base.flip(app.panel.frame)
        try mouse(.mouseMoved, app, at: CGPoint(x: box.midX, y: box.minY + box.height * 0.74))
        let hover = try play("趴卧抬头举爪", after: loaf) { engine.frame.awaitingHighFive }
        try expect(hover.map(\.tile) == [103, 226, 224] + Array(111...118) + [95] + Array(151...156) &&
                   hover[11].ms - loaf.ms == 1000 && hover[12].ms - loaf.ms == 1200 &&
                   hover.last!.ms - loaf.ms == 1617, "趴卧悬停后回趴、遗漏抬头帧或推迟举爪")
        show("趴卧抬头", Array(hover.prefix(6)))
        show("抬头举爪", Array(hover.suffix(8)))
        try mouse(.mouseMoved, app, at: CGPoint(x: box.minX + 2, y: box.minY + 2))
        let withdraw = try play("收爪正坐") { engine.frame.idle }
        try expect(withdraw.last?.tile == 95 && ms - loaf.ms == 4917, "收爪后没有准时保持正坐")
        return seen
    }

    private func drawTransitions(_ board: [Strip]) throws {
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
        label("星月的动作衔接   ·   96 点", x: 18, y: Int(size.height) - 34, pt: 17, strong: true)
        label("逻辑格  /  相对本行首格的毫秒数", x: Int(size.width) - 228, y: Int(size.height) - 30, pt: 12)
        for (index, strip) in board.enumerated() {
            let y = (board.count - index - 1) * 128
            cg.setFillColor(NSColor(hex: index.isMultiple(of: 2) ? 0xFFFBF5 : 0xF9F6FC).cgColor)
            cg.fill(CGRect(x: 0, y: y, width: Int(size.width), height: 127))
            label(strip.title, x: 18, y: y + 56, pt: 15, strong: true)
            for (i, pose) in strip.poses.enumerated() {
                let x = 108 + i * 108
                cg.draw(pose.image, in: CGRect(x: x, y: y + 25, width: 96, height: 96))
                label("\(pose.tile)  /  \(pose.ms - strip.poses[0].ms) ms", x: x + 10, y: y + 6, pt: 11)
            }
        }
        try write(sheet, "transitions")
    }
}
