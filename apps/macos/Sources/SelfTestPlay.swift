import AppKit

extension SelfTest {
    /// A real controller with an injected awake clock and synthetic geometry.
    /// All windows remain ordered out, including the keyboard panel.
    @MainActor final class PlayFixture {
        final class Scene { var windows = [PvWindow]() }
        let test: SelfTest
        let role: Builtin
        let app: DesktopController
        let scene = Scene()
        let clock = Clock()
        var engine: Engine { app.engine }
        var frame: PvFrameEx { engine.frame }
        var star: Bool { role == .starmoon }
        var prefix: String { "\(star ? "star" : "qingya")-\(Int(frame.size))" }
        private(set) var proofs = Set<String>()
        var grip = CGPoint.zero

        init(_ test: SelfTest, role: Builtin, size: Int, in temp: URL) throws {
            self.test = test
            self.role = role
            let file = temp.appendingPathComponent("play-\(role.directory)-\(size).sqlite3")
            let engine = try Engine(art: test.art, storage: .single(file), uptime: { [clock] in clock.uptime },
                                    calendarClock: clock.calendar)
            try test.expect(engine.identity?.packID == role.rawValue && engine.epoch == 0, "虚构档角色错误")
            engine.bounds(test.base.flip(test.base.displays[0].usable))
            try test.expect(engine.save(name: "", renaming: false), "临时互动角色领养失败")
            app = DesktopController(engine: engine, testDesktop: test.base, testWindows: { [scene] _ in scene.windows })
            app.start(recover: true)
            app.trigger(size == 104 ? .size104 : .size96)
            app.trigger(.recover)
            try test.expect(Int(frame.size) == size && frame.idle && !app.panel.isVisible, "互动初态错误")
        }

        func check(_ ok: Bool, _ message: String, line: Int = #line) throws {
            try test.expect(ok, "\(prefix) \(message) [\(frame.event)/\(frame.tile), \(frame.next_ms) ms]", line: line)
        }

        func prove(_ key: String, _ ok: Bool, line: Int = #line) throws {
            try check(ok, "未通过 \(key)", line: line)
            proofs.insert(key)
        }

        func tick(_ ms: Int) throws {
            clock.advance(ms)
            app.advanceFrame()
            try test.observe(frame)
            try check(app.pet.tile == frame.tile && app.pet.facingLeft == (frame.facing_left != 0), "显示与核心不同步")
        }

        func pose(_ event: UInt32, _ tile: UInt32, _ name: String) throws {
            try check(frame.event == event && frame.tile == tile && !frame.has(PV_FLAG_TRANSITION),
                      "\(name) 首格、语义或过渡标记错误")
            for scale in [1, 2] {
                let image = try test.capturePose(app, scale: scale)
                try test.write(image, "play/extra/\(prefix)-\(name)@\(scale)x")
            }
        }

        func mouse(_ type: NSEvent.EventType, _ point: CGPoint, after ms: Int = 0, clicks: Int = 1) throws {
            clock.advance(ms)
            try test.mouse(type, app, at: point, clicks: clicks, atTime: clock.uptime)
        }

        func body() throws -> CGPoint {
            let box = app.desktop.flip(app.panel.frame)
            let half = Int(frame.size / 2)
            for dy in 0..<half {
                for y in [half + dy, half - dy] {
                    let local = CGPoint(x: half, y: y)
                    if app.pet.containsBody(local) {
                        grip = CGPoint(x: half, y: Int(frame.size) - y)
                        return CGPoint(x: box.minX + grip.x, y: box.minY + grip.y)
                    }
                }
            }
            throw PetError.test("互动姿势没有可按实体")
        }

        func move(_ x: CGFloat, _ y: CGFloat, after ms: Int, up: Bool = false) throws {
            try mouse(up ? .leftMouseUp : .leftMouseDragged, CGPoint(x: x + grip.x, y: y + grip.y), after: ms)
        }

        func grab(_ x: CGFloat, _ y: CGFloat, delay: Int = 200) throws {
            try mouse(.leftMouseDown, body())
            try check(app.gesture.isDown && !app.gesture.dragging, "按下即误判为拖动")
            try move(x, y, after: delay)
            try check(frame.has(PV_FLAG_HELD) && app.gesture.dragging, "未进入真拖动")
        }

        func land(gentle: Bool) throws {
            app.trigger(.recover)
            scene.windows = [PvWindow(id: 42, left: 100, top: 430, right: 1000, bottom: 680)]
            let y = gentle ? 430 - test.art.pack.foot(frame.size) + 3 : 130
            try grab(400, y)
            try move(400, y, after: 60, up: true)
            if !gentle {
                try check(frame.flying, "高放直接吸附")
                for _ in 0..<4000 where frame.flying { try tick(1) }
                try check(!frame.flying && engine.support == 42, "4 秒内没有落到指定窗沿")
            }
            let event = gentle ? PV_EVT_LAND_PLACE_LEDGE : PV_EVT_LAND_CATCH_LEDGE
            let tile: UInt32 = gentle ? (star ? 213 : 100) : (star ? 219 : 127)
            try pose(event, tile, gentle ? "place" : "catch-ledge")
            try check(engine.support == 42 && abs(frame.y + test.art.pack.foot(frame.size) - 430) < 0.1,
                      "落点偏离支撑窗")
            try tick(70)
            if gentle { try check(frame.tile == (star ? 214 : 3) && !frame.has(PV_FLAG_TRANSITION), "轻放被当作转身") }
            try tick(112)
            try check(frame.event == event && !frame.has(PV_FLAG_TRANSITION), "183 ms 前被抢断")
            try tick(168)
            try check(frame.idle && engine.support == 42, "350 ms 尚未落稳")
            try tick(250)
        }

        func translate(_ dx: CGFloat, _ dy: CGFloat, after ms: Int) throws {
            var rect = scene.windows[0]
            rect.left += dx
            rect.right += dx
            rect.top += dy
            rect.bottom += dy
            scene.windows = [rect]
            let before = frame.rect
            try tick(ms)
            try check(engine.support == rect.id && abs(frame.x - before.minX - dx) < 0.01 &&
                      abs(frame.y - before.minY - dy) < 0.01, "沿窗平移失准")
        }

        func testRide() throws {
            try land(gentle: true)
            try prove("place", engine.support == 42)
            let facing = app.pet.facingLeft
            try translate(1, 0, after: 250)
            try check(frame.event != PV_EVT_RIDE_RIGHT, "微抖冒充乘窗")
            try translate(60, 0, after: 250)
            try pose(PV_EVT_RIDE_RIGHT, star ? 215 : 123, "right")
            try check(!app.pet.facingLeft, "右行被翻转")
            try translate(12, 0, after: 100)
            try check(frame.event == PV_EVT_RIDE_RIGHT && frame.tile == (star ? 216 : 124), "续持重新播放")
            try translate(0, -60, after: 100)
            try pose(PV_EVT_RIDE_UP, star ? 42 : 3, "up")
            try check(app.pet.facingLeft == facing, "上行改朝向")
            try translate(0, 60, after: 100)
            try pose(PV_EVT_RIDE_DOWN, star ? 217 : 125, "down")
            try check(app.pet.facingLeft == facing, "下行改朝向")
            try translate(-60, 0, after: 100)
            try pose(PV_EVT_RIDE_LEFT, star ? 215 : 123, "left")
            try prove("ride", app.pet.facingLeft)
            try tick(319)
            try check(frame.event == PV_EVT_RIDE_LEFT && frame.next_ms == 1, "319 ms 丢掉复核截止")
            try tick(1)
            try check(frame.event == PV_EVT_RIDE_LEFT && (app.nextWake ?? 0) > 0.09, "用旧标本刹车或忙等")
            try tick(99)
            try pose(PV_EVT_RIDE_STOP, star ? 218 : 126, "stop")
            try check(app.pet.facingLeft, "刹车丢掉本次镜像")
            try tick(240)
            try prove("brake", frame.event != PV_EVT_RIDE_STOP && app.pet.facingLeft == facing)
            try translate(-60, 0, after: 250)
            try check(frame.event != PV_EVT_RIDE_LEFT, "收势冷却期间重播")
            let y = frame.y
            scene.windows = []
            try tick(250)
            try check(engine.support == 0 && frame.flying && frame.y == y, "失撑后补落或补刹车")
            try tick(80)
            try check(frame.y > y, "失撑后冻结")
            try tick(3000)
            try land(gentle: false)
            app.trackMenu(true)
            try translate(60, 0, after: 250)
            try check(frame.event != PV_EVT_RIDE_RIGHT, "菜单期间乘窗")
            app.trackMenu(false)
            try translate(-60, 0, after: 250)
            try check(frame.event == PV_EVT_RIDE_LEFT, "菜单关闭后无法乘窗")
            app.environmentChanged(Notification(name: NSWorkspace.activeSpaceDidChangeNotification))
            try check(frame.event != PV_EVT_RIDE_LEFT, "同边界 Space 切换残留姿势")
            for gap in [600, 601] {
                try tick(3100)
                try land(gentle: true)
                try translate(25, 0, after: 250)
                try check(frame.event != PV_EVT_RIDE_RIGHT, "单次小位移触发乘窗")
                try translate(25, 0, after: 200)
                try check(frame.event == PV_EVT_RIDE_RIGHT, "连续两次平移未触发")
                try tick(gap)
                try check((frame.event == PV_EVT_RIDE_STOP) == (gap == 600) && frame.event != PV_EVT_RIDE_RIGHT,
                          "迟到 \(gap) ms 的新标本刹车判断错误")
            }
            try translate(-60, 0, after: 250)
            try check(frame.event != PV_EVT_RIDE_LEFT && frame.event != PV_EVT_RIDE_STOP, "超时中断未保留冷却")
            try tick(2750)
            try land(gentle: true)
            try translate(-60, 0, after: 250)
            try check(frame.event == PV_EVT_RIDE_LEFT, "冷却后无法重新起步")
            scene.windows[0].right -= 12
            try tick(100)
            try check(engine.support == 42 && frame.event != PV_EVT_RIDE_LEFT && frame.event != PV_EVT_RIDE_STOP,
                      "窗口缩放没有撤姿势")
            scene.windows.insert(PvWindow(id: 43, left: 100, top: 375, right: 1000, bottom: 700), at: 0)
            try tick(250)
            try check(frame.flying && engine.support == 0 && frame.event != PV_EVT_RIDE_STOP, "遮挡后错误收势")
            scene.windows = []
        }
    }

    func testDesktopPlay(in temp: URL) throws {
        try FileManager.default.createDirectory(at: output.appendingPathComponent("play/extra"),
                                                withIntermediateDirectories: true)
        var runs = [Set<String>]()
        var packs = [String]()
        var sizes = Set<Int>()
        var events = Set<UInt32>()
        let ranges: [ClosedRange<UInt32>] = [1000...1020, 1101...1128, 1201...1209, 1301...1303,
                                            1401...1412, 1501...1506, 1511...1513, 1601...1606, 1701...1706, 1711...1714]
        for role in Builtin.allCases {
            let suite = role == .starmoon ? self : SelfTest(art: try Artwork.bundled(role), output: output)
            let pack = suite.art.pack
            let id = try require(Builtin(rawValue: pack.text(PV_TEXT_ID)), "内置角色身份丢失")
            try expect(role == id && pack.info.clip_count == (role == .starmoon ? 84 : 95), "内置角色动作数不符")
            packs.append(id.directory)
            for event in ranges.joined() {
                var kind = UInt32.max
                try expect(pv_pack_capability(pack.handle, event, &kind) == PV_PACK_OK && kind == PV_CAP_DIRECT,
                           "事件 \(event) 不可查询")
                events.insert(event)
            }
            for size in [96, 104] {
                let fixture = try PlayFixture(suite, role: role, size: size, in: temp)
                defer { fixture.app.stop() }
                sizes.insert(Int(fixture.frame.size))
                try fixture.testRide()
                try fixture.testHeld()
                try fixture.testEcho()
                runs.append(fixture.proofs)
            }
            includeAssertions(from: suite)
        }
        try expect(events.count == 98 && runs.count == 4 && pv_echo_api_version() == 1, "互动矩阵未跑全")
        var images = Set<Data>()
        for role in ["star", "qingya"] {
            for moment in ["input", "replay"] {
                let url = output.appendingPathComponent("play/\(role)-\(moment).png")
                let png = try Data(contentsOf: url)
                let bitmap = try require(NSBitmapImageRep(data: png), "节奏实绘 PNG 无法解码")
                try expect(bitmap.pixelsWide == 612 && bitmap.pixelsHigh == 416 && images.insert(png).inserted,
                           "节奏实绘尺寸错误或重复")
            }
        }
        var report: [String: Any] = ["api": pv_echo_api_version(), "events": events.count,
                                     "sizes": sizes.sorted(), "packs": packs]
        for key in ["ride", "brake", "catch", "place", "swing", "release", "echo", "keyboard", "cancel", "reduced", "stale"] {
            let passed = runs.allSatisfy { $0.contains(key) }
            try expect(passed, "互动缺项 \(key)")
            report[key] = passed
        }
        facts["play"] = report
    }
}
