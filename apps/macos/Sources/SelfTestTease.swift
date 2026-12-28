import AppKit

extension SelfTest {
    private enum Tease: String, CaseIterable {
        case stalk = "伏低盯住", swat = "近处轻拨", run = "低位追跑", leap = "远扑落稳"
        case floor = "踏空到底", ledge = "下层接住"
        case near = "近处盯住", high = "近处上挑", edge = "屏边留步"
        case cover = "遮挡处停步", crossing = "途中接住"

        var misses: Bool { self == .floor || self == .ledge }
        var onWindow: Bool { misses || self == .cover || self == .crossing }
        var offsets: [(Double, Double)] {
            switch self {
            case .stalk: return [(256, -12), (256, -36)]
            case .swat: return [(120, 8), (108, 8), (96, 8)]
            case .run: return [(152, 8), (168, 8), (152, 8)]
            case .near: return [(120, -12), (120, -36)]
            case .high: return [(120, -12), (120, -36), (120, -58)]
            case .edge: return [(165, -12), (165, -36), (165, -60)]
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
                try testTeaseControl(size: size, left: left)
                var seen = Set<Int>()
                for trial in Tease.allCases {
                    let poses = try playTease(trial, size: size, left: left, traces: &traces)
                    seen.formUnion(poses.map(\.tile))
                    if trial == .floor { floor += 1 }
                    if trial == .ledge { ledge += 1 }
                    guard size == 96 && !left else { continue }
                    if trial.misses {
                        let key = [135, 143, 144, 145, 235, 236, 237, 238, 34, 42, 95]
                        board.append((trial.rawValue, key.compactMap { tile in poses.first { $0.tile == tile } }))
                    } else if [.stalk, .swat, .run, .leap].contains(trial) {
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
        facts["tease_sequences"] = traces.count
        return drawn
    }

    private func playTease(_ trial: Tease, size: Int, left: Bool, traces: inout [[String: Any]]) throws -> [Pose] {
        let area = CGRect(x: 0, y: 0, width: 1000, height: 720)
        let desktop = Desktop(top: 720, displays: [.init(id: 1, frame: area, usable: area)])
        let s = Double(size), k = s / 96, direction = left ? -1.0 : 1.0
        let x = trial == .edge ? (left ? 120 * k : area.width - s - 120 * k) : 400
        let cx = x + s / 2, halfBody = s * 5 / 12
        let upper = PvWindow(id: 81, left: left ? cx - halfBody : 120, top: 300,
                             right: left ? 840 : cx + halfBody, bottom: 480)
        let lower = PvWindow(id: 82, left: 36, top: 540, right: 964, bottom: 680)
        var windows = trial.onWindow ? [upper] : []
        if trial == .ledge && left { windows.append(lower) }
        if trial == .cover {
            windows = [PvWindow(id: 83, left: left ? 36 : cx + 62 * k, top: 120,
                                right: left ? cx - 62 * k : 964, bottom: 440),
                       PvWindow(id: 81, left: 60, top: upper.top, right: 940, bottom: upper.bottom)]
        }
        var time: TimeInterval = 100
        var reads = 0, snapshots = 0
        var lastCheck = time
        var detachedChecks = Set<UInt32>()
        var location: CGPoint?
        let input = DesktopController.PointerInput(buttonDown: { false }, location: { reads += 1; return location })
        let engine = try Engine(storage: .memory, uptime: { time })
        engine.bounds(area)
        try expect(engine.save(name: "", renaming: false), "追玩测试未能领养")
        engine.send(size == 96 ? .size96 : .size104)
        engine.windows(windows)
        engine.drag(to: CGPoint(x: x, y: trial.onWindow ? upper.top - s * 250 / 256 + 2 : 720 - s))
        engine.release(velocity: .zero)
        engine.step(350)
        let app = DesktopController(engine: engine, art: art, testDesktop: desktop, testPointer: input) { _ in
            snapshots += 1
            lastCheck = time
            if engine.support == 0 { detachedChecks.insert(engine.frame.action) }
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
            if trial.onWindow && (engine.frame.action == 20 || engine.frame.flying) {
                try expect(time - lastCheck <= 0.1001, "\(label) 离窗前后窗沿采样间隔超过 100 毫秒")
            }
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
            if trial == .stalk || trial == .near {
                try expect(frame.action == 15 && frame.rect == origin, "\(label) 单段移动触发了扑跑")
                if ms > 500 && tile < 223 { break }
            } else if trial == .cover {
                try expect(engine.support == upper.id && distance <= 22 * k + 0.01, "\(label) 钻进遮挡边")
                if frame.idle { break }
            } else if trial.misses || trial == .crossing {
                if frame.action == 8 { landed = true }
                if landed && frame.idle { break }
                if !landed {
                    try expect([6, 7, 20].contains(frame.action) && tile != 150 &&
                               (ms < 125 || engine.support == 0), "\(label) 半空出现支撑、站姿或收势")
                    // Add the lower ledge only after detachment on rightward trials.
                    if ms >= 180 && trial == .ledge && windows.count == 1 { windows.append(lower) }
                    // A higher window appears after take-off, before the apex.
                    // The descending arc should land directly, without a miss.
                    if ms >= 260 && trial == .crossing && windows.count == 1 {
                        windows.insert(PvWindow(id: 84, left: left ? 36 : cx + 52 * k, top: 240,
                                                right: left ? cx - 52 * k : 964, bottom: 510), at: 0)
                    }
                }
            } else if frame.idle && ms >= 400 {
                break
            }
            try tick()
        }
        traces.append(["name": trial.rawValue, "size_pt": size, "initial_left": left,
                       "window_reads_total": snapshots, "frames": records])
        if !trial.onWindow { try expect(snapshots == 0, "\(label) 平地追玩不应枚举窗口") }
        let tiles = poses.map(\.tile)
        try expect(engine.frame.idle && ms < 4000 && reads > startReads, "\(label) 未落稳或播放期间停采")
        switch trial {
        case .stalk, .near:
            try expect(tiles.prefix(4).elementsEqual(231...234) && poses.prefix(4).map(\.ms) == [0, 42, 84, 125]
                       && engine.pointerDelay == 180, "\(label) 伏低节拍或静止降频错误")
        case .swat:
            try expect(tiles.prefix(4).elementsEqual(4...7) && ms == 400 && abs(distance) < 0.01,
                       "\(label) 轻拨错误")
        case .run:
            try expect(poses.count > 8 && tiles.prefix(8).elementsEqual(119...126) && poses[8].ms == 334 &&
                       distance >= 48 * k && poses.allSatisfy { $0.frame.y == origin.minY },
                       "\(label) 未贴地追跑")
            if size == 96 && !left { facts["tease_run_dx_pt"] = distance }
        case .leap:
            try expect(tiles == Array(135...150) + [95] && ms == 667 && distance >= 128 * k &&
                       poses[9].ms == 375 && poses[9].frame.y < origin.minY - 64 * k &&
                       poses[15].frame.rect == engine.frame.rect && reads - startReads >= 10,
                       "\(label) 没有持续取样、跃起或落到新位置")
            if size == 96 && !left { facts["tease_far_dx_pt"] = distance }
        case .high, .edge, .cover:
            let expected = trial == .high ? 57.6 : (trial == .edge ? 102.6 : 22)
            try expect(tiles == Array(135...150) + [95] && ms == 667 && abs(distance - expected * k) < 0.01 &&
                       engine.frame.y == origin.minY, "\(label) 实际位移 \(distance) 与预期不符")
        case .crossing:
            try expect(landed && engine.support == 84 && abs(engine.frame.y + s * 250 / 256 - 240) < 0.01 &&
                       poses.allSatisfy { !$0.frame.flying }, "\(label) 追扑途中穿过新窗口")
        case .floor, .ledge:
            try expect(detachedChecks.isSuperset(of: [20, 6, 7]), "\(label) 离窗后追扑、踏空或滑翔漏采窗口")
            let miss = poses.filter { (235...238).contains($0.tile) }
            let reach = poses.filter { (143...145).contains($0.tile) }
            let support = trial == .ledge ? lower.id : 0
            let y = trial == .ledge ? lower.top - s * 250 / 256 : 720 - s
            try expect(reach.map(\.ms) == [334, 404, 473] && reach.last?.left == left &&
                       miss.map(\.tile) == Array(235...238) && miss.map(\.ms) == [542, 584, 626, 667] &&
                       poses.first { $0.frame.action == 7 }?.ms == 709 && snapshots - startSnapshots >= 7 &&
                       landed && engine.support == support && abs(engine.frame.y - y) < 0.01 && distance >= 128 * k,
                       "\(label) 未正确踏空滑翔或落脚，支撑 \(engine.support)，高度 \(engine.frame.y)")
        }
        return poses
    }

    /// A slow run loop skips deadlines. It must observe one current point,
    /// never replay older positions or restart sampling on every panel move.
    private func testTeaseControl(size: Int, left: Bool) throws {
        let s = Double(size), k = s / 96, d = left ? -1.0 : 1.0
        let area = CGRect(x: 0, y: 0, width: 1000, height: 720)
        let other = area.offsetBy(dx: 1000, dy: 0)
        let desktop = Desktop(top: 720, displays: [.init(id: 1, frame: area, usable: area),
                                                   .init(id: 2, frame: other, usable: other)])
        var time: TimeInterval = 100, minimum: TimeInterval = 0
        var reads = 0, snapshots = 0
        var windows = [PvWindow]()
        var location: CGPoint?
        var button = false
        let input = DesktopController.PointerInput(buttonDown: { button }, location: { reads += 1; return location })
        let engine = try Engine(storage: .memory, uptime: { time })
        engine.bounds(area)
        try expect(engine.save(name: "", renaming: false), "连续逗玩未能领养")
        engine.send(size == 96 ? .size96 : .size104)
        let app = DesktopController(engine: engine, art: art, testDesktop: desktop, testPointer: input) { _ in
            snapshots += 1
            return windows
        }
        app.start()
        defer { app.stop() }
        let initial = CGRect(x: 400, y: area.maxY - s, width: s, height: s)
        func place(on support: PvWindow? = nil) {
            app.cancelGesture()
            let y = support.map { $0.top - s * 250 / 256 + 2 } ?? initial.minY
            engine.drag(to: CGPoint(x: initial.minX, y: y))
            windows = support.map { [$0] } ?? []
            engine.windows(windows)
            engine.release(velocity: .zero)
            engine.step(350)
            app.render()
        }
        func target(_ dx: Double, _ dy: Double) -> CGPoint {
            desktop.flip(CGPoint(x: initial.midX + d * dx * k, y: initial.midY + dy * k))
        }
        func tick() throws {
            let before = reads
            time += max(minimum, try require(app.nextWake, "追玩应继续观察"))
            app.advanceFrame()
            try expect(reads - before <= 1 && area.contains(engine.frame.rect), "回放过期位置或追出屏幕")
        }
        func observe(_ point: CGPoint?) throws {
            location = point
            let before = reads
            for _ in 0..<24 where reads == before { try tick() }
            try expect(reads == before + 1, "追玩时钟被动画占用")
        }
        func lure(_ direction: Double) throws {
            let box = engine.frame.rect
            for dy in [-12.0, -36, -60] {
                try observe(desktop.flip(CGPoint(x: box.midX + direction * 256 * k, y: box.midY + dy * k)))
            }
            try expect(engine.frame.action == 20 && engine.frame.tile == 135, "未开始远扑蓄力")
        }
        func windUp() throws {
            place()
            try lure(d)
        }
        place()
        let restingReads = snapshots
        try observe(target(321, 0))
        try expect(engine.pointerDelay == 180, "超过四身位仍在快速观察")
        try observe(target(319, 0))
        try expect(engine.pointerDelay == 60, "四身位内没有提高取样频率")
        for dx in [300.0, 280, 260, 240, 192, 136, 64, 8, -64, -120, -176, -232, -288, -344] {
            try observe(target(dx, -10))
            try expect(engine.frame.idle && engine.frame.rect == initial, "横穿外圈或扫过身体后触发了追逐")
        }
        try expect(snapshots == restingReads, "地面静止时枚举了窗口")

        // Clear a real wind-up, then hold the original target still.
        for interruption in ["按键", "遮挡", "跨屏", "不可用", "透明角"] {
            try windUp()
            let before = reads
            switch interruption {
            case "按键":
                button = true
                try tick()
                button = false
                try expect(reads == before, "按键时读取了鼠标位置")
            case "遮挡":
                app.updateVisibility(false)
                time += 10
                app.advanceFrame()
                try expect(app.nextWake == nil && reads == before, "完全遮挡期间仍观察指针")
                app.updateVisibility(true)
            case "跨屏": try observe(CGPoint(x: other.midX, y: other.midY))
            case "透明角": try observe(target(46, -46))
            default: try observe(nil)
            }
            try expect(engine.frame.idle && engine.frame.rect == initial && engine.pointerDelay == 180,
                       "\(interruption) 没有取消蓄力或降频")
            try observe(target(256, -60))
            try expect(engine.frame.idle, "\(interruption) 后继续使用旧的追玩候选")
        }
        place()
        for dx in [152.0, 168, 152] { try observe(target(dx, 8)) }
        try tick()
        let arrested = engine.frame.rect
        try expect(engine.frame.action == 18 && arrested != initial, "没有进入低位追跑")
        button = true
        try tick()
        button = false
        try expect(engine.frame.idle && engine.frame.rect == arrested, "按键未立即停住追跑")

        minimum = 0.1
        try windUp()
        let launch = time, start = reads, mood = engine.frame.mood
        var peak = 0.0, reversed = false
        for i in 0..<32 {
            // The reverse target is 256 points left of the expected landing,
            // independent of the current frame's position.
            if i >= 3 && !reversed { location = target(-62.4, [-12, -36, -60, -36][i % 4]) }
            try tick()
            peak = max(peak, (engine.frame.x - initial.minX) * d)
            if !reversed && engine.frame.action == 20 && app.pet.facingLeft != left {
                reversed = true
                try expect(time - launch <= 1.1 && reads - start >= 6, "空中停采或转身过迟")
            }
            if reversed && engine.frame.idle { break }
        }
        try expect(reversed && peak >= 128 * k && abs(engine.frame.x - initial.minX) < 0.01 &&
                   engine.frame.mood == mood, "低帧率下没能反向追扑或出现额外奖励")
        let landing = engine.frame.rect
        for _ in 0..<7 {
            try tick()
            try expect(engine.frame.rect == landing && engine.frame.idle, "停止引导后自行再次追逐")
        }
        try expect(engine.pointerDelay == 180, "停止引导后未恢复低频")
        try expect(snapshots == restingReads, "平地按键打断、转身再扑或落稳时枚举了窗口")

        // Before takeoff a button cancels the leap. Once detached, it stops
        // pointer reads but must not suppress pre-step collision checks.
        minimum = 0
        let cx = initial.midX
        let upper = PvWindow(id: 81, left: left ? cx - 40 * k : 120, top: 300,
                             right: left ? 840 : cx + 40 * k, bottom: 480)
        place(on: upper)
        try lure(d)
        button = true
        let before = reads
        try tick()
        try expect(engine.frame.idle && engine.support == upper.id && reads == before &&
                   !engine.chasingFromWindow, "窗沿按键未及时取消蓄力")
        button = false
        app.render()
        try lure(d)
        let takeoff = time
        for _ in 0..<16 where engine.support != 0 { try tick() }
        try expect(engine.support == 0 && engine.frame.action == 20, "未从窗角起跳")
        button = true
        let airReads = reads
        try tick()
        let detached = snapshots
        app.updateDisplays(desktop)
        try expect(snapshots == detached + 1 && engine.support == 0 && engine.frame.action == 20,
                   "刷新显示器后漏查离窗的追扑")
        time = takeoff + 0.375
        app.advanceFrame()
        let atApex = snapshots
        windows.insert(PvWindow(id: 84, left: left ? 36 : cx + 52 * k, top: 240,
                                right: left ? cx - 52 * k : 964, bottom: 510), at: 0)
        time += 0.260
        app.advanceFrame()
        try expect(snapshots == atApex + 1 && reads == airReads && engine.support == 84 &&
                   engine.frame.action == 8 && !engine.chasingFromWindow, "按键或长帧导致追扑穿过新窗沿")

        // Remove the new support, land, and immediately lure back on the floor.
        windows.removeAll()
        for _ in 0..<360 where engine.support != 0 || !engine.frame.idle { try tick() }
        try expect(engine.support == 0 && engine.frame.y == initial.minY && engine.frame.idle,
                   "移除承托后没有落稳")
        button = false
        app.render()
        let floorReads = snapshots, floorX = engine.frame.x
        try lure(-d)
        for _ in 0..<80 where engine.frame.action == 20 { try tick() }
        try expect(engine.frame.idle && abs(engine.frame.x - floorX) >= 128 * k && snapshots == floorReads,
                   "重新落地后的追扑沿用了窗沿采样")
    }
}
