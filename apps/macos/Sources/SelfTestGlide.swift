import AppKit

extension SelfTest {
    func testShortCues() throws {
        let e = try makeEngine(storage: .memory, uptime: { 0 })
        let bounds = CGRect(x: 0, y: 0, width: 1200, height: 720)
        e.bounds(bounds)
        try expect(e.save(name: "", renaming: false), "短动作测试领养失败")
        let world = Desktop(top: 720, displays: [.init(id: 1, frame: bounds, usable: bounds)])
        var rows: [PvWindow] = []
        let app = DesktopController(engine: e, testDesktop: world, testWindows: { _ in rows })
        defer { app.stop() }
        app.start(recover: true)
        func verify(_ code: UInt32, _ event: UInt32, _ frames: [UInt32], _ ms: [UInt32]) throws {
            for (tile, duration) in zip(frames, ms) {
                app.render()
                let f = e.frame
                try expect(f.action == code && f.event == event && f.tile == tile && f.next_ms > 0 &&
                           f.next_ms <= duration, "短动作或时钟不符，动作 \(code)，实际 \(f.action) 格 \(f.tile)")
                _ = try capturePose(app)
                e.step(duration - 1)
                try expect(e.frame.tile == tile, "短动作提前换帧")
                e.step(1)
            }
        }
        e.drag(to: CGPoint(x:400, y:400))
        e.release(velocity: CGPoint(x:0, y:-640))
        e.step(10)
        e.drag(to: CGPoint(x:450, y:300))
        try verify(27, PV_EVT_DRAG_CATCH, [32,30,28], [50,60,50])
        try expect(e.frame.has(PV_FLAG_HELD), "接住后没有保持抓取")
        e.step(1039)
        try expect(e.frame.event == PV_EVT_DRAG_HOLD, "久握提前播放")
        e.step(1)
        try verify(28, PV_EVT_DRAG_WAIT, [186,187,188], [55,65,60])
        e.release(velocity: CGPoint(x:0, y:-640))
        try verify(29, PV_EVT_THROW_UP, [34,36], [32,32])
        e.drag(to: CGPoint(x:400, y:574))
        e.release(velocity: .zero)
        for _ in 0..<250 where e.frame.flying { e.step(1) }
        try verify(30, PV_EVT_LAND_HARD, [43,44,45], [89,40,54])
        e.drag(to: CGPoint(x:500, y:624))
        e.release(velocity: .zero)
        try verify(31, PV_EVT_LAND_SOFT, [44,45], [75,108])
        let ledge = PvWindow(id: 20,left: 0,top: 360,right: 950,bottom: 700)
        e.drag(to: CGPoint(x:400, y:360-art.pack.foot(96)+3))
        e.windows([ledge])
        e.release(velocity: .zero)
        e.step(350)
        try expect(e.support == ledge.id, "未在自有窗沿落稳")
        e.windows([])
        try verify(32, PV_EVT_LEDGE_LOST, [190,192], [40,40])
        try expect(e.frame.flying && e.support == 0, "失撑动作改变了物理状态")
        e.drag(to: CGPoint(x: 400, y: 8))
        e.release(velocity: CGPoint(x: 0, y: -640))
        e.step(100)
        try verify(52, PV_EVT_AIR_CEILING, [230, 30], [85, 80])

        rows = [ledge]
        e.drag(to: CGPoint(x: 400, y: ledge.top - art.pack.foot(96) + 3))
        e.windows(rows)
        e.release(velocity: .zero)
        e.step(350)
        rows.insert(PvWindow(id: 21, left: 0, top: 300, right: 440, bottom: 600), at: 0)
        e.windows(rows)
        try expect(e.support == ledge.id && e.frame.x == 432, "遮挡纠偏越界")
        try verify(61, PV_EVT_LEDGE_ADJUST, [217, 45], [85, 95])
        e.drag(to: CGPoint(x: 400, y: 260))
        try verify(46, PV_EVT_DRAG_LIFT, [32, 25], [70, 90])
    }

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
        let area = CGRect(x: 0, y: 0, width: 3000, height: 720)
        let desktop = Desktop(top: 720, displays: [.init(id: 7, frame: area, usable: area)])
        var time: TimeInterval = 10
        var windows: [PvWindow] = []
        let engine = try makeEngine(storage: .memory, uptime: { time })
        engine.bounds(area)
        try expect(engine.save(name: "", renaming: false), "滑翔测试领养失败")
        let app = DesktopController(engine: engine, testDesktop: desktop, testWindows: { _ in windows })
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
            let correctCue = vy == 0 ? (engine.frame.action == 49 && engine.frame.event == PV_EVT_THROW_LEVEL) :
                engine.frame.action == 29 && engine.frame.event == PV_EVT_THROW_UP
            try expect(engine.frame.flying && correctCue &&
                       abs(engine.frame.x - x) < 0.01 && abs(engine.frame.y - y) < 0.01,
                       "斜甩起点或释放状态错误，速度 \(speed)，垂直 \(vy ?? -speed)，动作 \(engine.frame.action)")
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
            for _ in 0..<600 where engine.frame.flying && engine.frame.event != PV_EVT_AIR_APEX { try tick(limit: 0.002) }
            let apex = engine.frame
            let rise = 624 - apex.y
            try expect(apex.action == 51 && rise > (rises.last ?? 0) && rise < 200, "斜甩升高没有随速度递增")
            for _ in 0..<800 where engine.frame.flying { try tick(limit: 0.002) }
            let reach = engine.frame.x - 400
            let ms = Int(((time - launch) * 1000).rounded())
            try expect(engine.frame.action == 58 && engine.frame.event == PV_EVT_LAND_GLIDE && engine.frame.y == 624 && reach > (reaches.last ?? 0) &&
                       ms > (flights.last ?? 0), "滑翔距离和滞空时间没有随速度递增")
            if speed == 640 {
                try expect(abs(apex.x - 524.05356) < 1 && abs(apex.y - 542.08) < 0.1 &&
                           abs(reach - 270.97453) < 0.1 && abs(ms - 886) <= 2, "640 点每秒的惯性轨迹错误")
            } else if speed == 800 {
                try expect(abs(rise - 98) < 0.1 && abs(reach - 307.415) < 0.1 && abs(ms - 1007) <= 2,
                           "800 点每秒的惯性轨迹错误")
            } else if speed == 1600 {
                try expect(abs(rise - 139.90) < 0.1 && abs(reach - 385.426) < 0.1 && abs(ms - 1314) <= 2,
                           "1600 点每秒的惯性轨迹错误")
            }
            if speed == 2100 { try expect(abs(reach - 406.00479) < 0.01, "高速斜上甩横移过早停止") }
            rises.append(rise)
            reaches.append(reach)
            flights.append(ms)
        }
        facts["throw_axis_pt_per_second"] = speeds
        facts["throw_rise_pt"] = rises
        facts["throw_reach_pt"] = reaches
        facts["throw_flight_ms"] = flights

        var shallowReaches: [Double] = []
        for (vx, vy, distance) in [(240.0, -115.0, 32.29094), (1800, -300, 88.65793)] {
            try toss(x: 400, y: 624, sign: 1, speed: vx, vy: vy)
            for _ in 0..<100 where engine.frame.flying && engine.frame.event != PV_EVT_AIR_APEX { try tick(limit: 0.002) }
            try expect(engine.frame.action == 51 && abs(engine.frame.y - 620) < 0.2,
                       "小角度斜甩没有保留垂直速度")
            for _ in 0..<100 where engine.frame.flying { try tick() }
            try expect(engine.frame.action == 58 && abs(engine.frame.x - 400 - distance) < 0.1,
                       "小角度斜甩横向距离错误")
            shallowReaches.append(engine.frame.x - 400)
        }
        facts["shallow_throw_reach_pt"] = shallowReaches

        var tails: [Double] = [], quarters: [Double] = [], totals: [Double] = []
        var contacts: [Int] = [], descendingContacts: [Int] = []
        var ledgeCatches = 0
        for size: CGFloat in [96, 104] {
            app.trigger(size == 96 ? .size96 : .size104)
            let floor = area.maxY - size
            try toss(x: 1200, y: 250, sign: 0)
            for _ in 0..<400 where engine.frame.flying {
                try tick()
                try expect(engine.frame.x == 1200, "纯竖抛发生横漂")
            }
            try expect(engine.frame.action == 58, "竖抛没有落地")
            for right in [true, false] {
                let sign: CGFloat = right ? 1 : -1
                let wall = right ? area.maxX - size : 0
                windows = []
                try toss(x: 1200, y: 250, sign: sign)
                var xs = [engine.frame.x]
                while engine.frame.flying && xs.count < 5000 {
                    try expect(engine.step(1) && (engine.frame.x - xs.last!) * sign > 0, "宽场斜甩反向或提前停住")
                    xs.append(engine.frame.x)
                }
                let duration = xs.count - 1
                try expect(engine.frame.action == 58 && duration == (size == 96 ? 3011 : 2760), "斜甩落地时刻错误")
                let total = abs(xs[duration] - xs[0])
                let tail = abs(xs[duration] - xs[duration - 400])
                let quarter = abs(xs[duration] - xs[duration * 3 / 4]) / total
                try expect(abs(total - (size == 96 ? 508.83118 : 517.13325)) < 0.001 &&
                           abs(tail - (size == 96 ? 35.72 : 38.63)) < 0.01 &&
                           (0.12...0.26).contains(quarter), "滑翔尾段位移异常")
                totals.append(total)
                tails.append(tail)
                quarters.append(quarter)
                // Repeat the gesture with late wakeups through the production controller.
                try toss(x: 1200, y: 250, sign: sign)
                var t = 0
                while t < duration {
                    let dt = min(167, duration - t)
                    time += Double(dt) / 1000
                    t += dt
                    app.advanceFrame()
                    try expect(abs(engine.frame.x - xs[t]) < 1e-6 && engine.frame.flying == (t < duration),
                               "低帧率下的斜甩轨迹与逐毫秒回放不符")
                }
                try toss(x: wall - sign * 100, y: 400, sign: sign)
                let start = time
                for _ in 0..<300 where engine.frame.flying { try tick(limit: 0.001) }
                let elapsed = Int(((time - start) * 1000).rounded())
                try expect(engine.frame.action == 53 && engine.frame.event == PV_EVT_AIR_WALL_UP && engine.frame.has(PV_FLAG_EDGE) &&
                           engine.frame.x == wall && engine.frame.y < 400 &&
                           app.pet.facingLeft == right && elapsed == (size == 96 ? 253 : 242),
                           "空中撞墙没有及时转身抓住侧沿")
                contacts.append(elapsed)
                let startY = engine.frame.y
                var held = false, stepped = false
                for _ in 0..<30 where engine.frame.event == PV_EVT_AIR_WALL_UP { try tick() }
                try expect(engine.frame.action == 13 && engine.frame.x == wall, "撞墙反应后未接续爬降")
                for _ in 0..<500 where engine.frame.action == 13 {
                    let y = engine.frame.y
                    try tick()
                    try expect(engine.frame.x == wall && engine.frame.y >= y, "抓墙后偏离侧边或向上跳动")
                    held = held || engine.frame.y == y
                    stepped = stepped || engine.frame.y > startY + 20
                }
                try expect(held && stepped && engine.frame.action == 57 && engine.frame.event == PV_EVT_LAND_CLIMB && engine.frame.y == floor,
                           "撞墙后没有抓稳、逐级爬降并落地")

                // 余高不足时没有爬降空间，不能为了探头再向上瞬移。
                try toss(x: wall - sign * 20, y: floor - 20, sign: sign, vy: 0)
                for _ in 0..<80 where engine.frame.flying { try tick() }
                try expect(engine.frame.action == 59 && engine.frame.event == PV_EVT_LAND_THROW && engine.frame.y == floor && abs(engine.frame.x - wall) < 1,
                           "接近地面时撞墙没有直接落稳")

                // 同一条长斜甩，先确认展翅后撞墙，再于下降段插入可见窗沿截停。
                try toss(x: wall - sign * 250, y: 400, sign: sign)
                let launch = time
                for _ in 0..<80 where engine.frame.flying && engine.frame.action != 7 { try tick() }
                try expect(engine.frame.action == 7, "撞墙前没有展翅")
                for _ in 0..<600 where engine.frame.flying { try tick(limit: 0.001) }
                let contact = Int(((time - launch) * 1000).rounded())
                try expect(engine.frame.action == 54 && engine.frame.event == PV_EVT_AIR_WALL_DOWN && engine.frame.has(PV_FLAG_EDGE) &&
                           engine.frame.x == wall && app.pet.facingLeft == right &&
                           contact == (size == 96 ? 780 : 719),
                           "慢滑碰边时机或动作错误，\(size) 点第 \(contact) 毫秒动作 \(engine.frame.action)")
                descendingContacts.append(contact)
                try toss(x: wall - sign * 250, y: 400, sign: sign)
                for _ in 0..<80 where engine.frame.flying && engine.frame.action != 7 { try tick() }
                try expect(engine.frame.action == 7, "到达顶点时没有展翅")
                let ledge = PvWindow(id: 72, left: 0, top: engine.frame.y + art.pack.foot(size) + 15,
                                     right: area.width, bottom: area.maxY)
                windows = [ledge]
                for _ in 0..<100 where engine.frame.flying { try tick() }
                try expect(engine.frame.event == PV_EVT_LAND_CATCH_LEDGE && engine.frame.action == 34 &&
                           engine.support == ledge.id &&
                           abs(engine.frame.y + art.pack.foot(size) - ledge.top) < 0.01 &&
                           abs(engine.frame.x - wall) > 1, "窗沿先命中时没有截住滑翔")
                ledgeCatches += 1
                if size == 96 && right {
                    try exportWindow(app.pet, frame: engine.frame, windows: windows,
                                     reference: CGRect(x: area.width - 500, y: ledge.top, width: 500, height: 150),
                                     name: "window-glide")
                }
                windows = []
                for _ in 0..<20 where engine.support != 0 { try tick() }
                try expect(engine.support == 0 && engine.frame.flying, "滑翔接住后撤去窗沿未继续下落")
                for _ in 0..<500 where !engine.frame.idle { try tick() }
                try expect(engine.frame.idle && engine.frame.y == floor, "撤去窗沿后没有落回地面")
            }
        }
        facts["glide_tail_pt"] = tails
        facts["glide_last_quarter"] = quarters
        facts["glide_reach_pt"] = totals
        facts["wall_contact_ms"] = contacts
        facts["glide_wall_contact_ms"] = descendingContacts
        facts["glide_ledge_catches"] = ledgeCatches
    }
}
