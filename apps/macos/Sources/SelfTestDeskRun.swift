import AppKit

extension SelfTest {
    /// Only this fixture supplies protected rectangles. The live source and
    /// even a synthetic SINGLE database cannot opt into precise positioning.
    @MainActor
    final class DeskRun {
        final class Input {
            var extra = PvDesktopInput()
            func writing(_ flags: UInt32 = PV_DESK_TYPING) {
                extra = PvDesktopInput()
                extra.flags = PV_DESK_PRECISE | flags
                extra.editor = .init(left: 250, top: 100, right: 900, bottom: 660)
                extra.caret = .init(left: 810, top: 635, right: 812, bottom: 655)
            }
        }

        let suite: SelfTest
        let source = CompanionScene()
        let input = Input()
        let app: DesktopController
        let file: URL?
        var engine: Engine { app.engine }
        var frame: PvFrameEx { engine.frame }
        var state: PvDesktopState { app.desk.state ?? PvDesktopState() }
        var ms: Int { source.ms }
        var phases = [UInt32]()
        var scenes = [UInt32]()
        let window = PvWindow(id: 1, left: 200, top: 50, right: 950, bottom: 680)

        init(_ suite: SelfTest, file: URL? = nil, size: Int = 96, width: Int = 1200,
             scale: CGFloat = 1, cost: Int = 0, unix: Int64? = nil) throws {
            self.suite = suite
            self.file = file
            source.input.gate = PV_PRO_CLEAR
            let clock = source.clock
            let offset = (unix ?? clock.unixMS) - clock.unixMS
            let engine = try Engine(art: suite.art, storage: file.map(Engine.Storage.single) ?? .preview,
                                    uptime: { clock.uptime }, calendarClock: {
                                        let local = clock.calendar()
                                        return (local.0 + offset, local.1)
                                    })
            try suite.expect(engine.sync(0), "无法同步虚构时钟")
            if !engine.frame.hasPet { try suite.expect(engine.save(name: "团子", renaming: false), "合成领养失败") }
            if size == 104 { engine.send(.size104) }
            let rect = CGRect(x: 0, y: 0, width: width, height: 800)
            let desktop = Desktop(top: 800, displays: [.init(id: 1, frame: rect, usable: rect, fixtureScale: scale)])
            engine.bounds(rect)
            engine.send(.recover)
            source.engine = engine
            source.cost = cost
            app = DesktopController(engine: engine, testDesktop: desktop, testSignals: source.input.signals,
                                    testPresenter: source.input.present, testSnapshot: source.read,
                                    testScene: source.read, testTimers: source.timers, previewFixture: file == nil,
                                    testDesk: { [input] in input.extra })
            app.start()
            try check(state.has(PV_DESK_ENABLED) && !app.panel.isVisible && !app.panel.canBecomeKey &&
                      !app.panel.canBecomeMain && app.panel.styleMask.contains(.nonactivatingPanel),
                      "Desktop 绑定或窗口激活不正确")
        }

        func check(_ condition: Bool, _ message: String, line: Int = #line) throws {
            let tag = "\(ms) ms, phase \(state.phase), scene \(state.scene), flags \(state.flags), event \(frame.event)"
            try suite.expect(condition, "\(tag) \(message)", line: line)
        }

        func inspect() throws {
            let s = state
            if engine.mode == PV_OPEN_SINGLE {
                suite.deskProof.frames += 1
                if s.has(PV_DESK_EXACT) { suite.deskProof.exact += 1 }
            }
            if phases.last != s.phase { phases.append(s.phase) }
            if scenes.last != s.scene { scenes.append(s.scene) }
            try check(s.has(PV_DESK_ENABLED) && !app.dormant && !app.panel.isVisible &&
                      app.pet.withdrawn == s.has(PV_DESK_HIDE) && app.pet.displayed.input_stamp == frame.input_stamp &&
                      !NSApp.isActive && NSApp.keyWindow == nil && source.input.idleReads == 0 &&
                      engine.hostFlags == 0, "样本、显示、无焦点或空闲授权越界")
        }

        /// Drive the actual one-shot timers to their deadlines. Explicit cuts
        /// at measurement boundaries use the same controller advance method.
        func run(_ duration: Int, until done: () -> Bool = { false }) throws {
            let end = ms + duration
            while ms < end && !done() {
                let next = try suite.require(source.next, "\(ms) ms 停表，\(state.phase) / \(state.next_ms)")
                let delta = min(end, next) - ms
                try check(delta > 0, "定时器空转")
                source.advance(delta)
                if next <= end { try source.fire() } else { app.advanceFrame() }
                try inspect()
            }
        }

        func body() throws -> CGPoint {
            let bounds = app.desktop.flip(app.panel.frame), x = bounds.width / 2
            // Aim for the centre of the body, away from moving ears and
            // narrow transparent holes at the silhouette's upper edge.
            for y in [bounds.height * 0.67, bounds.height * 0.55] +
                Array(stride(from: bounds.height / 3, to: bounds.height, by: 1)) {
                if app.pet.hitTest(CGPoint(x: x, y: bounds.height - y)) === app.pet {
                    return CGPoint(x: bounds.minX + x, y: bounds.minY + y)
                }
            }
            throw PetError.test("找不到主体")
        }

        func mouse(_ type: NSEvent.EventType, at p: CGPoint, after delay: Int = 0, clicks: Int = 1) throws {
            source.advance(delay)
            if type == .leftMouseDown { source.buttonUp = false }
            if type == .leftMouseUp { source.buttonUp = true }
            try suite.mouse(type, app, at: p, clicks: clicks, atTime: source.clock.uptime)
        }

        func tap(twice: Bool = false) throws {
            let p = try body()
            try mouse(.leftMouseDown, at: p)
            try mouse(.leftMouseUp, at: p, after: 20)
            if twice {
                try mouse(.leftMouseDown, at: p, after: 65, clicks: 2)
                try mouse(.leftMouseUp, at: p, after: 18, clicks: 2)
            }
        }

        func resetAndRead() {
            app.desk.reset()
            app.checkCoverage()
        }

        func picture(_ label: String) throws {
            let scale = Int(app.display?.fixtureScale ?? 1)
            try check(!app.pet.withdrawn && app.pet.tile == frame.tile && app.pet.sprite?.side == Int(frame.size) * scale,
                      "显示动作、像素大小或可见性错误")
            try suite.export(app.pet, "desktop-extra/" + label, scale: scale)
        }
    }
}
