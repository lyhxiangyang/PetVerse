import AppKit

extension SelfTest {
    private enum Tease: String, CaseIterable {
        case stalk = "伏低盯住", swat = "近处轻拨", run = "低位追跑", leap = "远扑落稳"
        case floor = "踏空到底", ledge = "下层接住"

        var onWindow: Bool { self == .floor || self == .ledge }
        var offsets: [(Double, Double)] {
            switch self {
            case .stalk: return [(256, -12), (256, -36)]
            case .swat: return [(120, 8), (108, 8), (96, 8)]
            case .run: return [(152, 8), (168, 8), (152, 8)]
            case .ledge: return [(256, 36), (256, 60), (256, 84)]
            default: return [(256, -12), (256, -36), (256, -60)]
            }
        }
    }

    /// Use the controller clock and synthetic AppKit coordinates throughout.
    /// C stays fixed during each trial, even while the rendered panel moves.
    func testTease() throws -> Set<Int> {
        var board: [Strip] = []
        var traces: [[String: Any]] = []
        var floor = 0, ledge = 0
        let tiles = Set(231...238)
        var drawn = Set<Int>()
        for size in [96, 104] {
            for left in [false, true] {
                var seen = Set<Int>()
                for trial in Tease.allCases {
                    let poses = try playTease(trial, size: size, left: left, traces: &traces)
                    seen.formUnion(poses.map(\.tile))
                    if trial == .floor { floor += 1 }
                    if trial == .ledge { ledge += 1 }
                    guard size == 96 && !left else { continue }
                    if trial.onWindow {
                        let key = [135, 143, 145, 235, 236, 237, 238, 34, 42, 95]
                        board.append((trial.rawValue, key.compactMap { tile in poses.first { $0.tile == tile } }))
                    } else {
                        board.append((trial.rawValue, poses))
                    }
                }
                drawn.formUnion(seen.intersection(tiles))
                try expect(seen.isSuperset(of: tiles), "\(size) 点、镜像 \(left) 未实播全部伏低与踏空格")
            }
        }
        try drawTransitions(board, name: "tease", title: "星月追鼠标")
        let json = try JSONSerialization.data(withJSONObject: traces, options: [.prettyPrinted, .sortedKeys])
        try json.write(to: output.appendingPathComponent("tease.json"), options: .atomic)
        facts["tease_miss_floor"] = floor
        facts["tease_miss_ledge"] = ledge
        return drawn
    }

    private func playTease(_ trial: Tease, size: Int, left: Bool, traces: inout [[String: Any]]) throws -> [Pose] {
        let area = CGRect(x: 0, y: 0, width: 1000, height: 720)
        let desktop = Desktop(top: 720, displays: [.init(id: 1, frame: area, usable: area)])
        let s = Double(size), k = s / 96, direction = left ? -1.0 : 1.0
        let cx = 400 + s / 2, halfBody = s * 5 / 12
        let upper = PvWindow(id: 81, left: left ? cx - halfBody : 120, top: 300,
                             right: left ? 840 : cx + halfBody, bottom: 480)
        let lower = PvWindow(id: 82, left: 36, top: 540, right: 964, bottom: 680)
        var windows = trial.onWindow ? [upper] : []
        if trial == .ledge && left { windows.append(lower) }
        var time: TimeInterval = 100
        var reads = 0, snapshots = 0
        var location: CGPoint?
        let input = DesktopController.PointerInput(buttonDown: { false }, location: { reads += 1; return location })
        let engine = try Engine(storage: .memory, uptime: { time })
        engine.bounds(area)
        try expect(engine.save(name: "", renaming: false), "追玩测试未能领养")
        engine.send(size == 96 ? .size96 : .size104)
        engine.windows(windows)
        engine.drag(to: CGPoint(x: 400, y: trial.onWindow ? upper.top - s * 250 / 256 + 2 : 720 - s))
        engine.release(velocity: .zero)
        engine.step(350)
        let app = DesktopController(engine: engine, art: art, testDesktop: desktop, testPointer: input) { _ in
            snapshots += 1
            return windows
        }
        app.start()
        defer { app.stop() }
        let origin = engine.frame.rect, mood = engine.frame.mood
        let label = "\(trial.rawValue) \(size) 点向\(left ? "左" : "右")"
        try expect(engine.support == (trial.onWindow ? upper.id : 0) && origin.midX == cx &&
                   engine.frame.tile == 95 && engine.pointerDelay == 180, "\(label) 初态或承托错误")
        func tick() throws {
            time += try require(app.nextWake, "\(label) 意外停表")
            let before = reads
            app.advanceFrame()
            try expect(reads - before <= 1 && area.contains(engine.frame.rect) && area.contains(app.panel.frame) &&
                       engine.frame.mood == mood && app.interaction == nil, "\(label) 回放输入、越界或额外奖励")
        }
        for (i, p) in trial.offsets.enumerated() {
            let prior = reads, began = time
            location = desktop.flip(CGPoint(x: cx + p.0 * k * direction, y: origin.midY + p.1 * k))
            for _ in 0..<20 where prior == reads { try tick() }
            try expect(reads == prior + 1 && abs(time - began - (i == 0 ? 0.18 : 0.06)) < 0.0001,
                       "\(label) 观察间隔错误")
        }
        let launched = time, startReads = reads, startSnapshots = snapshots
        var poses: [Pose] = []
        var records: [[String: Any]] = []
        var ms: Int { Int(((time - launched) * 1000).rounded()) }
        var landed = false
        var distance: Double { (engine.frame.x - origin.minX) * direction }
        for _ in 0..<420 {
            let frame = engine.frame, tile = Int(frame.tile)
            if poses.last.map({ frame.poseChanged(since: $0.frame) }) ?? true {
                let image = try autoreleasepool { try require(try capturePose(app).cgImage, "\(label) 重绘失败") }
                let pose = Pose(ms: ms, frame: frame, image: image)
                poses.append(pose)
                var record = pose.record(since: 0)
                record["support"] = engine.support
                record["pointer_delay_ms"] = engine.pointerDelay
                record["pointer_reads"] = reads - startReads
                record["window_reads"] = snapshots - startSnapshots
                records.append(record)
            }
            if trial == .stalk {
                try expect(frame.action == 15 && frame.rect == origin, "\(label) 单段移动触发了扑跑")
                if ms > 500 && tile < 223 { break }
            } else if trial.onWindow {
                if frame.action == 8 { landed = true }
                if landed && frame.idle { break }
                if !landed {
                    try expect([6, 7, 20].contains(frame.action) && tile != 150 &&
                               (ms < 125 || engine.support == 0), "\(label) 半空出现支撑、站姿或收势")
                    // Add the lower ledge only after detachment on rightward trials.
                    if ms >= 180 && trial == .ledge && windows.count == 1 { windows.append(lower) }
                }
            } else if frame.idle && ms >= 400 {
                break
            }
            try tick()
        }
        traces.append(["name": trial.rawValue, "size_pt": size, "initial_left": left, "frames": records])
        let tiles = poses.map(\.tile)
        try expect(engine.frame.idle && ms < 4000 && reads > startReads, "\(label) 未落稳或播放期间停采")
        switch trial {
        case .stalk:
            try expect(tiles.prefix(4).elementsEqual(231...234) && poses.prefix(4).map(\.ms) == [0, 42, 84, 125]
                       && engine.pointerDelay == 180, "\(label) 伏低节拍或静止降频错误")
        case .swat:
            try expect(tiles.prefix(4).elementsEqual(4...7) && ms == 400 && abs(distance) < 0.01,
                       "\(label) 轻拨错误")
        case .run:
            try expect(tiles.prefix(8).elementsEqual(119...126) && poses[8].ms == 334 &&
                       distance >= 48 * k && poses.allSatisfy { $0.frame.y == origin.minY },
                       "\(label) 未贴地追跑")
            if size == 96 && !left { facts["tease_run_dx_pt"] = distance }
        case .leap:
            try expect(tiles == Array(135...150) + [95] && ms == 667 && distance >= 128 * k &&
                       poses[9].ms == 375 && poses[9].frame.y < origin.minY - 64 * k &&
                       poses[15].frame.rect == engine.frame.rect && reads - startReads >= 10,
                       "\(label) 没有持续取样、跃起或落到新位置")
            if size == 96 && !left { facts["tease_far_dx_pt"] = distance }
        case .floor, .ledge:
            let miss = poses.filter { (235...238).contains($0.tile) }
            let support = trial == .ledge ? lower.id : 0
            let y = trial == .ledge ? lower.top - s * 250 / 256 : 720 - s
            try expect(miss.map(\.tile) == Array(235...238) && miss.map(\.ms) == [542, 584, 626, 667] &&
                       poses.first { $0.frame.action == 7 }?.ms == 709 && snapshots - startSnapshots >= 7 &&
                       landed && engine.support == support && abs(engine.frame.y - y) < 0.01 && distance >= 128 * k,
                       "\(label) 未正确踏空滑翔或落脚，支撑 \(engine.support)，高度 \(engine.frame.y)")
        }
        return poses
    }
}
