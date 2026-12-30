import AppKit

extension SelfTest {
    // 在画面上独立选点，覆盖两翼和趴卧时不对称的翅尖。坐姿和抬头共用一组。
    private typealias Touch = (u: CGFloat, v: CGFloat, action: UInt32)

    private static let seated: [Touch] = [
        (0.44, 0.24, 4), (0.50, 0.44, 26), (0.50, 0.68, 24),
        (0.22, 0.60, 25), (0.78, 0.60, 25),
        (0.36, 0.87, 2), (0.64, 0.87, 2), (0.76, 0.84, 4)
    ]
    private static let loaf: [Touch] = [
        (0.44, 0.56, 4), (0.50, 0.74, 26), (0.50, 0.90, 2),
        (0.20, 0.80, 25), (0.78, 0.71, 25), (0.76, 0.84, 4)
    ]

    private func testTouchPixels(in temp: URL) throws {
        let view = PetView()
        let panel = PetPanel(view: view)
        defer { panel.close() }
        let engine = try seededEngine(in: temp, uptime: { 0 })
        engine.bounds(base.flip(base.displays[0].usable))
        var samples = 0
        for size in [96, 104] {
            engine.send(size == 96 ? .size96 : .size104)
            panel.setContentSize(CGSize(width: size, height: size))
            for scale in [1, 2] {
                for tile in 95...118 {
                    let loaf = (103...110).contains(tile)
                    for left in [false, true] {
                        for hit in loaf ? Self.loaf : Self.seated {
                            // Generate this pose through ordinary motion. A hand-built
                            // frame would fail the core's displayed-frame check.
                            engine.drag(to: CGPoint(x: 500, y: 740 - size))
                            engine.release(velocity: CGPoint(x: left ? -450 : 450, y: 0))
                            engine.step(350)
                            if loaf {
                                // A scheduled activity may interrupt this cycle. Wait
                                // for the actual target frame, never assume its age.
                                for _ in 0..<600 where engine.frame.tile != tile { engine.step(engine.frame.next_ms) }
                            } else if tile >= 111 {
                                engine.send(.pointerEnter)
                                engine.step(200)
                                engine.send(.pointerLeave)
                            }
                            if !loaf { engine.step(UInt32((tile - 95) % 8 * (tile >= 111 ? 125 : 250))) }
                            let frame = engine.frame
                            try expect(frame.tile == tile && (frame.facing_left != 0) == left, "分区姿势未就绪 \(tile)")
                            let sprite = try require(art.sprite(physical: frame.physical, pixels: size * scale), "分区原图缺失")
                            view.display(sprite: sprite, frame: frame)
                            let clear = CGPoint(x: 2, y: 2)
                            try expect(view.hitTest(clear) == nil && view.touch(at: clear, engine: engine) == nil,
                                       "透明区域参与分区")
                            let point = CGPoint(x: (left ? 1 - hit.u : hit.u) * CGFloat(size),
                                                y: (1 - hit.v) * CGFloat(size))
                            let ticket = try require(view.touch(at: point, engine: engine), "实体分区缺少凭据")
                            try expect(view.hitTest(point) === view && engine.commit(ticket) >= 0 &&
                                       engine.frame.action == hit.action, "逻辑帧 \(tile) 的分区错误，镜像 \(left)")
                            if tile >= 111 { engine.step(6000) }
                            samples += 1
                        }
                    }
                }
            }
        }
        facts["touch_pixel_samples"] = samples
    }

    func testTouches(in temp: URL) throws {
        try testTouchPixels(in: temp)
        let area = base.flip(base.displays[0].usable)
        let engine = try makeEngine(storage: .memory, uptime: { 100 })
        engine.bounds(area)
        try expect(engine.save(name: "", renaming: false), "分区测试领养失败")
        let app = DesktopController(engine: engine, testDesktop: base)
        // 自测截获光标状态变化，不调用系统光标 API。
        var hand: [Bool] = []
        app.onHandChange = { hand.append($0) }
        app.start()
        defer { app.stop() }
        app.trigger(.recover)
        app.panel.level = NSWindow.Level(Int(CGWindowLevelForKey(.minimumWindow)) + 1)
        app.panel.orderFrontRegardless()
        app.panel.display()
        func point(_ u: CGFloat, _ v: CGFloat) -> CGPoint {
            let box = base.flip(app.panel.frame)
            return CGPoint(x: box.minX + box.width * (app.pet.facingLeft ? 1 - u : u),
                           y: box.minY + box.height * v)
        }
        func tap(_ down: CGPoint, up: CGPoint? = nil) throws -> TimeInterval {
            let mood = engine.frame.mood, tile = engine.frame.tile
            try mouse(.leftMouseDown, app, at: down)
            try expect(app.pet.pressed && app.gesture.isDown, "按下没有锁定当前姿势")
            try mouse(.leftMouseUp, app, at: up ?? down)
            let deadline = try require(app.gesture.deadline, "分区点击未等待系统双击窗口")
            app.settleClick(at: deadline - 0.001)
            try expect(engine.frame.tile == tile && engine.frame.mood == mood, "尚未确认单击就触发了动作")
            return deadline
        }
        var taps = 0
        for size in [96, 104] {
            app.trigger(size == 96 ? .size96 : .size104)
            for left in [false, true] {
                // 用实际的左右落地方向建立姿势，后续单击只发给这个非激活面板。
                engine.drag(to: CGPoint(x: 500, y: area.maxY - CGFloat(size) - 40))
                engine.release(velocity: CGPoint(x: left ? -450 : 450, y: 0))
                engine.step(1200)
                app.trigger(.pause)
                for hit in Self.seated {
                    app.trigger(.sit)
                    try finishTransition(app, action: 15)
                    try expect(app.pet.facingLeft == left && engine.frame.action == 15, "分区测试朝向错误")
                    let center = point(hit.u, hit.v), clear = point(0.02, 0.02)
                    let n = hand.count
                    try mouse(.mouseMoved, app, at: clear)
                    try mouse(.mouseMoved, app, at: center)
                    try mouse(.mouseMoved, app, at: center)
                    try mouse(.mouseMoved, app, at: clear)
                    try expect(hand.dropFirst(n).elementsEqual([true, false]) && app.hoverPoint == nil,
                               "小手在透明处未恢复、停留时重复设置或打断暂停")
                    let deadline = try tap(center)
                    try expect(app.gesture.pendingTouch != nil, "未保存按下时的分区")
                    app.settleClick(at: deadline)
                    try observe(engine.frame)
                    try expect(engine.frame.action == hit.action && engine.frame.paused == 1 &&
                               app.gesture.deadline == nil, "分区动作与按下时不符或改变了暂停设置")
                    if hit.action == 2 {
                        try expect(!engine.frame.idle, "轻拨仍被当作待机姿势")
                        let menu = NSMenu()
                        app.populate(menu, inMenuBar: false)
                        try expect(menu.item(withTitle: "站起来") == nil, "轻拨仍显示旧坐姿菜单")
                        if size == 96 && !left {
                            for tile in 4...7 {
                                try expect(engine.frame.action == 2 && engine.frame.tile == tile, "点爪轻拨未逐拍播放")
                                try sampleLiveTile(app)
                                engine.step(100)
                            }
                            try expect(engine.frame.idle && engine.frame.paused == 1, "轻拨结束后没有恢复暂停")
                        }
                    }
                    taps += 1
                }
                app.trigger(.resume)
            }
        }

        app.trigger(.sit)
        try finishTransition(app, action: 15)
        // 跨越脸和肚子的边界，松手后姿势也发生变化。仍应按按下时的鼻脸回应。
        let boundary = try tap(point(0.5, 0.535), up: point(0.5, 0.545))
        engine.step(250)
        app.render()
        app.settleClick(at: boundary)
        try expect(engine.frame.action == 26, "松手位置或等待期间的新姿势覆盖了原分区")

        app.trigger(.sit)
        try finishTransition(app, action: 15)
        let clear = point(0.02, 0.02), nose = point(0.5, 0.44)
        try mouse(.leftMouseDown, app, at: clear)
        try mouse(.leftMouseUp, app, at: clear)
        try expect(!app.gesture.isDown && app.gesture.deadline == nil, "透明处发生点击")
        let oldMood = engine.frame.mood
        try mouse(.leftMouseDown, app, at: nose)
        app.pet.cancelOperation(nil)
        try mouse(.leftMouseUp, app, at: nose)
        try expect(!app.pet.pressed && app.gesture.deadline == nil, "失去捕获后仍安排单击")
        try mouse(.leftMouseDown, app, at: nose)
        try mouse(.leftMouseDragged, app, at: CGPoint(x: 4000, y: 4000))
        try mouse(.leftMouseUp, app, at: nose)
        try expect(!app.gesture.isDown && app.gesture.deadline == nil && engine.frame.action == 15,
                   "越出所有屏幕后仍在拖动或点击")

        let cancelled = try tap(nose)
        try mouse(.mouseMoved, app, at: nose)
        try expect(app.handVisible, "等待双击时小手消失")
        try app.withMenu(inMenuBar: false) { held in
            app.menuWillOpen(held)
            app.settleClick(at: cancelled)
            try expect(!app.handVisible && app.gesture.deadline == nil && engine.frame.action == 15 &&
                       engine.frame.mood == oldMood, "菜单打开时留下小手或结算了旧点击")
            app.menuDidClose(NSMenu())
            try expect(app.busy, "异根关闭打断当前菜单")
            app.menuDidClose(held)
        }
        try mouse(.mouseMoved, app, at: nose)
        try expect(app.handVisible && engine.frame.has(PV_FLAG_HOVER_PENDING), "问候等待时小手未出现")
        engine.step(200)
        app.render()
        try expect(app.handVisible && engine.frame.action == 17, "非激活面板移入实体后没有小手或抬头")
        let hoverTap = try tap(point(0.5, 0.68))
        app.settleClick(at: hoverTap)
        try expect(engine.frame.action == 24, "抬头时点肚子没有打滚")

        app.trigger(.reduceMotion)
        app.trigger(.sit)
        let still = try tap(point(0.36, 0.87))
        app.settleClick(at: still)
        try expect(engine.frame.action == 2 && engine.frame.tile == 6, "减弱动效下轻拨关键帧不正确")
        engine.step(200)
        try expect(engine.frame.tile == 6 && !engine.frame.has(PV_FLAG_HOVER_PENDING), "减弱动效仍在播放轻拨或观察指针")
        engine.step(200)
        app.render()
        try expect(engine.frame.idle && app.chain.visible && engine.frame.next_ms == 6000 && app.nextWake == 6,
                   "减弱动效下轻拨后应只有静态提示截止")
        engine.step(6000)
        app.render()
        try expect(engine.frame.idle && !app.chain.visible && app.nextWake == nil, "减弱动效下提示结束后没有停表")
        app.trigger(.sit)
        try mouse(.mouseMoved, app, at: nose)
        try mouse(.leftMouseDown, app, at: nose)
        let moved = CGPoint(x: nose.x - 40, y: nose.y - 50)
        try mouse(.leftMouseDragged, app, at: moved, after: 0.2)
        try mouse(.leftMouseUp, app, at: moved, after: 0.1)
        try expect(!app.handVisible && app.gesture.deadline == nil && engine.frame.flying, "拖动后残留小手或分区点击")
        app.trigger(.recover)
        try mouse(.mouseMoved, app, at: point(0.5, 0.44))
        try expect(app.handVisible, "减弱动效时无法识别指针")
        app.stop()
        try expect(!app.handVisible && hand.last == false && !NSApp.isActive, "关闭后遗留小手或抢焦点")
        facts["touch_clicks"] = taps
        facts["hand_transitions"] = hand.count
    }
}
