import AppKit

extension SelfTest {
    func testVelocity() throws {
        let limits = PetGesture.Limits(doubleClick: 0.5, movement: 3)
        // 时间用毫秒，位置用逻辑点。末点只在松手事件里到达。
        typealias Sample = (ms: Double, x: Double, y: Double)
        func release(_ samples: [Sample], seam: Int? = nil) throws -> CGPoint {
            var gesture = PetGesture()
            _ = gesture.down(at: .zero, origin: .zero, time: 0, clickCount: 1, limits: limits)
            for (index, sample) in samples.enumerated() {
                _ = gesture.move(to: CGPoint(x: sample.x, y: sample.y), time: sample.ms / 1000)
                if index == seam { gesture.crossedDisplay() }
            }
            let last = try require(samples.last, "缺少松手样本")
            guard case .release(let speed) = gesture.up(at: CGPoint(x: last.x, y: last.y), time: last.ms / 1000) else {
                throw PetError.test("末段取速时没有拖动")
            }
            return speed
        }
        let slow = try release([(48, 72, -72), (96, 76, -76)])
        let fast = try release([(48, 4, -4), (96, 76, -76)])
        let turn = try release([(48, 72, -72), (96, 48, -24)])
        let interpolated = try release([(40, 40, 0), (60, 80, 0)])
        let short = try release([(20, 40, 0)])
        try expect(abs(interpolated.x - 68 / 0.048) < 0.01 && abs(short.x - 2000) < 0.01,
                   "48 毫秒插值或 20 毫秒短甩取速错误")
        let shallow = try release([(40, 9.6, -4.6)])
        let swift = try release([(40, 72, -12)])
        try expect(abs(shallow.x - 240) < 0.01 && abs(shallow.y + 115) < 0.01 &&
                   abs(swift.x - 1800) < 0.01 && abs(swift.y + 300) < 0.01, "小角度斜甩被原生端截平")
        try expect(abs(slow.x - 83.3333) < 0.01 && abs(fast.x - 1500) < 0.01 && slow.y > fast.y,
                   "先快后慢与先慢后快没有按末段区分")
        try expect(abs(turn.x + 500) < 0.01 && abs(turn.y - 1000) < 0.01, "甩动急转弯没有采用末段方向")
        let stopped = try release([(48, 72, 30), (98, 72.3, 30.1)])
        let noise = try release([(48, 72, 30), (96, 72.3, 30.1)])
        let gap = try release([(48, 72, 30), (149, 120, 40)])
        let merged = try release([(48, 200, -300), (48, 12, 24), (96, 36, 0)])
        try expect(stopped == .zero && noise == .zero && gap == .zero &&
                   abs(merged.x - 500) < 0.01 && abs(merged.y + 500) < 0.01,
                   "停稳、抖动、时间戳跳跃或同刻合并处理错误")
        let cross = try release([(20, -1300, -900), (44, -1288, -900)], seam: 0)
        let instant = try release([(20, -1300, -900)], seam: 0)
        try expect(abs(cross.x - 500) < 0.01 && cross.y == 0 && instant == .zero, "跨屏后仍混入上屏速度")
        var maxError = 0.0
        let rates = [30, 60, 90, 120, 144, 240, 500, 1000, 2000]
        for rate in rates {
            let step = 1000 / Double(rate)
            let samples: [Sample] = (1...Int(ceil(140 / step))).map { index in
                let t = min(140, Double(index) * step)
                return (t, t * 0.64, -t * 0.32)
            }
            let speed = try release(samples)
            maxError = max(maxError, abs(speed.x - 640), abs(speed.y + 320))
        }
        let sparse = try release([(100, 64, -32), (132, 84.48, -42.24)])
        try expect(maxError < 0.01 && abs(sparse.x - 640) < 0.01 && abs(sparse.y + 320) < 0.01,
                   "同速不同采样频率的二维速度不一致")
        facts["velocity_hz"] = rates
        facts["velocity_max_error_pt_per_second"] = maxError
        facts["velocity_slow_fast_reverse_x"] = [slow.x, fast.x, turn.x]
        facts["velocity_interpolated_short_x"] = [interpolated.x, short.x]
    }

    /// 通过同一个面板派发最后一段甩动。计时器和窗沿采样走实际调度，窗口全部来自局部夹具。
    func testGlide() throws {
        let area = CGRect(x: 0, y: 0, width: 1000, height: 720)
        let desktop = Desktop(top: 720, displays: [.init(id: 7, frame: area, usable: area)])
        var time: TimeInterval = 10
        var windows: [PvWindow] = []
        let engine = try Engine(storage: .memory, uptime: { time })
        engine.bounds(area)
        try expect(engine.save(name: "", renaming: false), "滑翔测试领养失败")
        let app = DesktopController(engine: engine, art: art, testDesktop: desktop) { _ in windows }
        app.start()
        defer { app.stop() }
        app.panel.level = NSWindow.Level(Int(CGWindowLevelForKey(.minimumWindow)) + 1)
        app.panel.orderFrontRegardless()
        app.panel.display()

        func toss(x: CGFloat, y: CGFloat, sign: CGFloat, speed: CGFloat = 640, vy: CGFloat? = nil) throws {
            app.trigger(.recover)
            let rect = desktop.flip(app.panel.frame)
            let offset = CGPoint(x: rect.width * 0.5, y: rect.height * 0.44)
            let grip = CGPoint(x: rect.minX + offset.x, y: rect.minY + offset.y)
            let end = CGPoint(x: x + offset.x, y: y + offset.y)
            let duration = min(0.075, 48 / speed)
            let start = CGPoint(x: end.x - sign * speed * duration, y: end.y - (vy ?? -speed) * duration)
            try mouse(.leftMouseDown, app, at: grip)
            try mouse(.leftMouseDragged, app, at: start, after: 0.25)
            try mouse(.leftMouseUp, app, at: end, after: duration)
            try expect(engine.frame.flying && abs(engine.frame.x - x) < 0.01 && abs(engine.frame.y - y) < 0.01,
                       "斜甩起点或释放状态错误")
        }
        func tick(limit: TimeInterval = 1) throws {
            time += min(limit, try require(app.nextWake, "滑翔、爬墙或承托时停表"))
            app.advanceFrame()
            try observe(engine.frame)
            try expect(area.contains(app.panel.frame), "滑翔或爬墙时面板越界")
        }

        // 相同起点和斜率，只改变最后 48 点的用时。高速也应保留快慢差异。
        let speeds: [CGFloat] = [640, 800, 1100, 1600, 2100]
        var rises: [Double] = [], reaches: [Double] = []
        var flights: [Int] = []
        for speed in speeds {
            try toss(x: 400, y: 624, sign: 1, speed: speed)
            let launch = time
            for _ in 0..<600 where engine.frame.action == 6 { try tick(limit: 0.002) }
            let apex = engine.frame
            let rise = 624 - apex.y
            try expect(apex.action == 7 && rise > (rises.last ?? 0) && rise < 200, "斜甩升高没有随速度递增")
            for _ in 0..<800 where engine.frame.flying { try tick(limit: 0.002) }
            let reach = engine.frame.x - 400
            let ms = Int(((time - launch) * 1000).rounded())
            try expect(engine.frame.action == 8 && engine.frame.y == 624 && reach > (reaches.last ?? 0) &&
                       reach < 400 && ms > (flights.last ?? 0), "滑翔距离和滞空时间没有随速度递增")
            if speed == 640 {
                try expect(abs(apex.x - 531.072) < 1 && abs(apex.y - 542.08) < 0.1 &&
                           abs(reach - 288.5422) < 0.1 && abs(ms - 886) <= 2, "640 点每秒的惯性轨迹错误")
            } else if speed == 800 {
                try expect(abs(rise - 98) < 0.1 && abs(reach - 320.4154) < 0.1 && abs(ms - 1007) <= 2,
                           "800 点每秒的惯性轨迹错误")
            } else if speed == 1600 {
                try expect(abs(rise - 139.90) < 0.1 && abs(reach - 361.9174) < 0.1 && abs(ms - 1314) <= 2,
                           "1600 点每秒的惯性轨迹错误")
            }
            rises.append(rise)
            reaches.append(reach)
            flights.append(ms)
        }
        facts["throw_axis_pt_per_second"] = speeds
        facts["throw_rise_pt"] = rises
        facts["throw_reach_pt"] = reaches
        facts["throw_flight_ms"] = flights

        var shallowReaches: [Double] = []
        for (vx, vy, distance) in [(240.0, -115.0, 32.408), (1800, -300, 91.145)] {
            try toss(x: 400, y: 624, sign: 1, speed: vx, vy: vy)
            for _ in 0..<100 where engine.frame.action == 6 { try tick(limit: 0.002) }
            try expect(engine.frame.action == 7 && abs(engine.frame.y - 620) < 0.2,
                       "小角度斜甩没有保留垂直速度")
            for _ in 0..<100 where engine.frame.flying { try tick() }
            try expect(engine.frame.action == 8 && abs(engine.frame.x - 400 - distance) < 0.1,
                       "小角度斜甩横向距离错误")
            shallowReaches.append(engine.frame.x - 400)
        }
        facts["shallow_throw_reach_pt"] = shallowReaches

        var contacts: [Int] = [], descendingContacts: [Int] = []
        var ledgeCatches = 0
        for size: CGFloat in [96, 104] {
            app.trigger(size == 96 ? .size96 : .size104)
            let floor = area.maxY - size
            for right in [true, false] {
                let sign: CGFloat = right ? 1 : -1
                let wall = right ? area.maxX - size : 0
                windows = []
                try toss(x: wall - sign * 100, y: 400, sign: sign)
                let start = time
                for _ in 0..<300 where engine.frame.flying { try tick(limit: 0.004) }
                let elapsed = Int(((time - start) * 1000).rounded())
                try expect(engine.frame.action == 13 && engine.frame.x == wall && engine.frame.y < 400 &&
                           app.pet.facingLeft == right && abs(elapsed - (size == 96 ? 245 : 234)) <= 4,
                           "空中撞墙没有及时转身抓住侧沿")
                contacts.append(elapsed)
                let startY = engine.frame.y
                var held = false, stepped = false
                for _ in 0..<500 where engine.frame.action == 13 {
                    let y = engine.frame.y
                    try tick()
                    try expect(engine.frame.x == wall && engine.frame.y >= y, "抓墙后偏离侧边或向上跳动")
                    held = held || engine.frame.y == y
                    stepped = stepped || engine.frame.y > startY + 20
                }
                try expect(held && stepped && engine.frame.action == 8 && engine.frame.y == floor,
                           "撞墙后没有抓稳、逐级爬降并落地")

                // 余高不足时没有爬降空间，不能为了探头再向上瞬移。
                try toss(x: wall - sign * 20, y: floor - 20, sign: sign, vy: 0)
                for _ in 0..<80 where engine.frame.flying { try tick() }
                try expect(engine.frame.action == 8 && engine.frame.y == floor && abs(engine.frame.x - wall) < 1,
                           "接近地面时撞墙没有直接落稳")

                // 同一条长斜甩，先确认展翅后撞墙，再于下降段插入可见窗沿截停。
                try toss(x: wall - sign * 250, y: 400, sign: sign)
                let launch = time
                for _ in 0..<80 where engine.frame.action == 6 { try tick() }
                try expect(engine.frame.action == 7, "撞墙前没有展翅")
                for _ in 0..<200 where engine.frame.flying { try tick(limit: 0.004) }
                let contact = Int(((time - launch) * 1000).rounded())
                try expect(engine.frame.action == 13 && engine.frame.x == wall && app.pet.facingLeft == right &&
                           abs(contact - (size == 96 ? 674 : 630)) <= 4,
                           "慢滑碰边时机或动作错误，\(size) 点第 \(contact) 毫秒动作 \(engine.frame.action)")
                descendingContacts.append(contact)
                try toss(x: wall - sign * 250, y: 400, sign: sign)
                for _ in 0..<80 where engine.frame.action == 6 { try tick() }
                try expect(engine.frame.action == 7, "到达顶点时没有展翅")
                let ledge = PvWindow(id: 72, left: 0, top: engine.frame.y + size * 250 / 256 + 15,
                                     right: area.width, bottom: area.maxY)
                windows = [ledge]
                for _ in 0..<100 where engine.frame.flying { try tick() }
                try expect(engine.frame.action == 8 && engine.support == ledge.id &&
                           abs(engine.frame.y + size * 250 / 256 - ledge.top) < 0.01 &&
                           abs(engine.frame.x - wall) > 1, "窗沿先命中时没有截住滑翔")
                ledgeCatches += 1
                if size == 96 && right {
                    try exportWindow(app.pet, frame: engine.frame, windows: windows,
                                     reference: CGRect(x: 500, y: ledge.top, width: 500, height: 150),
                                     name: "window-glide")
                }
                windows = []
                for _ in 0..<20 where engine.support != 0 { try tick() }
                try expect(engine.support == 0 && engine.frame.flying, "滑翔接住后撤去窗沿未继续下落")
                for _ in 0..<500 where !engine.frame.idle { try tick() }
                try expect(engine.frame.idle && engine.frame.y == floor, "撤去窗沿后没有落回地面")
            }
        }
        facts["wall_contact_ms"] = contacts
        facts["glide_wall_contact_ms"] = descendingContacts
        facts["glide_ledge_catches"] = ledgeCatches
    }
}
