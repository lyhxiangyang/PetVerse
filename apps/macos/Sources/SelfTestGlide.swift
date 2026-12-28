import AppKit

extension SelfTest {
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

        func toss(x: CGFloat, y: CGFloat, sign: CGFloat, up: Bool = true) throws {
            app.trigger(.recover)
            let rect = desktop.flip(app.panel.frame)
            let offset = CGPoint(x: rect.width * 0.5, y: rect.height * 0.44)
            let grip = CGPoint(x: rect.minX + offset.x, y: rect.minY + offset.y)
            let end = CGPoint(x: x + offset.x, y: y + offset.y)
            let start = CGPoint(x: end.x - sign * 48, y: end.y + (up ? 48 : 0))
            try mouse(.leftMouseDown, app, at: grip)
            try mouse(.leftMouseDragged, app, at: start, after: 0.25)
            try mouse(.leftMouseUp, app, at: end, after: 0.075)
            try expect(engine.frame.flying && abs(engine.frame.x - x) < 0.01 && abs(engine.frame.y - y) < 0.01,
                       "斜甩起点或释放状态错误")
        }
        func tick(limit: TimeInterval = 1) throws {
            time += min(limit, try require(app.nextWake, "滑翔、爬墙或承托时停表"))
            app.advanceFrame()
            try observe(engine.frame)
            try expect(area.contains(app.panel.frame), "滑翔或爬墙时面板越界")
        }

        var contacts: [Int] = []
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
                           app.pet.facingLeft == right && abs(elapsed - 196) <= 4, "空中撞墙没有及时转身抓住侧沿")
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
                try toss(x: wall - sign * 20, y: floor - 20, sign: sign, up: false)
                for _ in 0..<80 where engine.frame.flying { try tick() }
                try expect(engine.frame.action == 8 && engine.frame.y == floor && abs(engine.frame.x - wall) < 1,
                           "接近地面时撞墙没有直接落稳")

                // 同一条长斜甩，先在下降段插入可见窗沿，再撤去承托。
                try toss(x: wall - sign * 350, y: 400, sign: sign)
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
        facts["glide_ledge_catches"] = ledgeCatches
    }
}
