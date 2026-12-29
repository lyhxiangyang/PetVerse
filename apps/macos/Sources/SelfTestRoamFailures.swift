import AppKit
import SQLite3

extension SelfTest {
    // Long interruption sequences need a reproducible temperament. Only
    // seed the closed synthetic profile, before any desktop replay.
    func interruptedFixture(in temp: URL, exhausted: Bool = false) throws -> RoamFixture {
        let file = temp.appendingPathComponent("interrupt-\(UUID()).sqlite3")
        let clock = RoamFixture.Scene(returning: true).clock
        do {
            let initial = try Engine(art: art, storage: .single(file), uptime: { clock.uptime },
                                     calendarClock: clock.calendar)
            try expect(initial.save(name: "", renaming: false) && initial.sync(PV_HOST_EXIT), "中断夹具领养失败")
        }
        do {
            var db: OpaquePointer?
            defer { sqlite3_close(db) }
            let rest = exhausted ? ", energy=0, mind=\(PV_MIND_RESTING), rest_ms=0" : ""
            let sql = """
                BEGIN;
                UPDATE pet SET seed=4;
                UPDATE pet_life SET rng_state=4\(rest);
                COMMIT;
                """
            try expect(sqlite3_open_v2(file.path, &db, SQLITE_OPEN_READWRITE, nil) == SQLITE_OK &&
                       sqlite3_exec(db, sql, nil, nil, nil) == SQLITE_OK, "中断夹具写入失败")
        }
        return try RoamFixture(self, role: .starmoon, size: 96, file: file, fresh: false)
    }

    func testRestBeforeFlight(in temp: URL) throws {
        let f = try interruptedFixture(in: temp, exhausted: true)
        defer { f.launch.stop() }
        f.scene.windows = [f.target()]
        try f.check(f.engine.life?.energy == 0 && f.engine.life?.mind == PV_MIND_RESTING, "重开没有保留小憩")
        // Rest and stretch also replenish energy. Measure from the first
        // actual wake out of RESTING, never from an assumed rest duration.
        try f.run(60_000) { f.engine.life?.mind != PV_MIND_RESTING }
        let rested = try require(f.engine.life, "小憩快照缺失")
        let wake = f.ms
        try f.check(rested.energy >= 45 && rested.mind != PV_MIND_RESTING &&
                    f.scene.probes.isEmpty && !f.frame.flying, "疲劳期间提前找窗或未恢复")
        try f.run(90_000) { f.engine.support != 0 }
        try f.check((f.scene.probes.first ?? 0) >= wake + 25_000 && f.engine.support == 71,
                    "小憩时间计入自主进度或恢复后无法上窗，恢复 \(wake)，采窗 \(f.scene.probes.prefix(3))")
    }
}

extension SelfTest.RoamFixture {
    func checkEmptyAndBlocked() throws {
        try run(600_000)
        try check((1...20).contains(scene.probes.count) &&
                  zip(scene.probes, scene.probes.dropFirst()).allSatisfy { $1 - $0 >= 30_000 } &&
                  engine.support == 0 && frame.y == floor && scene.signals.idleReads == 0, "空桌面扫描过密或误读空闲")
        var narrow = target(), high = target()
        narrow.right = narrow.left + 40
        high.id = 72
        high.top = work.minY + 12
        for bad in [[narrow], [high], [high, target()], [target(), target()]] {
            scene.windows = bad
            let prior = scene.probes.count
            try run(90_000) { scene.probes.count > prior }
            try run(1500)
            try check(scene.probes.count == prior + 1 && engine.support == 0 &&
                      !frame.flying && frame.y == floor, "窄窗、顶部、遮挡或重复样本未拒绝")
        }
        scene.windows = [target()]
        for failed in [false, true] {
            scene.cost = failed ? 0 : 101
            scene.reliable = !failed
            let prior = scene.probes.count
            try run(90_000) { scene.probes.count > prior }
            try run(1500)
            try check(scene.probes.count == prior + 1 && !frame.flying && engine.support == 0,
                      "超时或不可靠采样被当作有效空窗")
        }
    }

    func checkLate(_ dt: Int) throws {
        try takeoff(low: false)
        let reads = scene.probes.count
        try advance(0)
        try advance(79)
        try check(scene.probes.count == reads, "读帧或未达 80ms 时重采")
        try advance(1)
        try check(scene.probes.count == reads + 1 && frame.has(PV_FLAG_ROAM_AIR), "80ms 未刷新同值样本")
        try advance(dt)
        let live = dt <= 150
        try check(frame.has(PV_FLAG_ROAM_AIR) == live &&
                  scene.probes.count == reads + (live ? 2 : 1), "迟帧倒灌样本或丢弃合法边界")
        if live {
            // This step starts with an already old pre-step capture. Closing
            // the target here must be observed before advancing even 1 ms.
            scene.windows = []
            try advance(1)
            try check(scene.probes.count == reads + 3 && !frame.has(PV_FLAG_ROAM_AIR), "误用步后采样时基")
        }
        try run(5000) { !frame.flying }
        try check(engine.support == 0 && frame.y == floor, "过期目标仍命中或悬空")
    }

    func checkLedgeFailure() throws {
        try takeoff(low: false)
        try run(4000) { engine.support != 0 }
        let at = frame.rect
        try check(engine.support == 71, "无承托故障起点")
        scene.windows = []
        scene.reliable = false
        let attempts = scene.passive.count
        try run(1000)
        try check(engine.support == 71 && frame.rect == at && frame.event != PV_EVT_RIDE_STOP &&
                  (3...5).contains(scene.passive.count - attempts), "失败采样伪造刹停、失撑或忙循环")
        scene.reliable = true
        try run(250) { engine.support == 0 }
        try check(engine.support == 0 && frame.flying && frame.y == at.minY, "可靠关窗未按触发点失撑")
        try run(6000) { !frame.flying }
        try check(frame.y == floor && !frame.flying, "失窗没有安全落地")
    }

    func checkTakeover() throws {
        try takeoff(low: false)
        try run(320)
        let p = try body()
        try test.mouse(.mouseMoved, app, at: p, atTime: clock.uptime)
        try check(app.handVisible && frame.has(PV_FLAG_ROAM_AIR), "纯悬停打落空中伙伴")
        try test.mouse(.leftMouseDown, app, at: p, atTime: clock.uptime)
        clock.advance(30)
        let q = CGPoint(x: p.x + (p.x < work.midX ? 30 : -30), y: p.y + 20)
        try test.mouse(.leftMouseDragged, app, at: q, atTime: clock.uptime)
        try check(frame.has(PV_FLAG_HELD) && !frame.has(PV_FLAG_ROAM_AIR) &&
                  frame.event == PV_EVT_DRAG_CATCH && app.gesture.dragging, "未真实接管空中飞行")
        app.cancelGesture()
        try check(!frame.has(PV_FLAG_ROAM_AIR) && !app.gesture.isDown, "丢捕获后补飞")
    }

    func body() throws -> CGPoint {
        let rect = app.desktop.flip(app.panel.frame)
        let half = Int(frame.size / 2)
        for dy in 0..<half {
            for y in [half + dy, half - dy] {
                let local = CGPoint(x: half, y: y)
                if app.pet.containsBody(local) {
                    return CGPoint(x: rect.minX + local.x, y: rect.maxY - local.y)
                }
            }
        }
        throw PetError.test("\(id) 无可按实体")
    }

    func checkBoundaries() throws {
        scene.windows = [target()]
        try run(60_000) { frame.event == PV_EVT_ROAM_FLY_READY }
        try check(frame.event == PV_EVT_ROAM_FLY_READY, "没有可打断的准备")
        let energy = engine.life?.energy
        let p = try body()
        try test.mouse(.leftMouseDown, app, at: p, atTime: clock.uptime)
        try check(app.gesture.isDown && frame.event != PV_EVT_ROAM_FLY_READY, "按下未撤准备")
        clock.advance(1200)
        app.cancelGesture()
        try check(engine.life?.energy == energy, "撤案扣能")
        let count = scene.probes.count
        app.trackMenu(true)
        let held = frame
        clock.advance(40_000)
        app.advanceFrame()
        try check(app.nextWake == nil && !frame.poseChanged(since: held) && frame.next_ms == held.next_ms &&
                  engine.life?.energy == energy && !frame.flying, "菜单跟踪期间偷走清醒时间")
        app.trackMenu(false)
        app.showInteraction()
        clock.advance(40_000)
        app.closeInteraction()
        app.trigger(.pause)
        clock.advance(40_000)
        app.trigger(.resume)
        app.trigger(.reduceMotion)
        clock.advance(40_000)
        app.trigger(.normalMotion)
        try check(!frame.flying && scene.probes.count == count, "忙碌补飞")
        try run(90_000) { frame.event == PV_EVT_ROAM_FLY_READY }
        try check(frame.event == PV_EVT_ROAM_FLY_READY, "没有为断代准备")
        let events = [NSWorkspace.willSleepNotification, NSWorkspace.sessionDidResignActiveNotification]
        for name in events { app.environmentChanged(Notification(name: name)) }
        clock.advance(600_000)
        app.environmentChanged(Notification(name: NSWorkspace.didWakeNotification))
        try check(app.dormant && app.nextWake == nil, "解锁前误唤醒")
        app.environmentChanged(Notification(name: NSWorkspace.sessionDidBecomeActiveNotification))
        try check(!app.dormant && frame.event != PV_EVT_ROAM_FLY_READY && !frame.flying, "跨睡眠补飞")
        let before = scene.probes.count
        try run(1500)
        try check(scene.probes.count == before && !frame.flying, "恢复后沿用旧资格")
        try run(90_000) { frame.has(PV_FLAG_ROAM_AIR) }
        try check(frame.has(PV_FLAG_ROAM_AIR), "恢复后未重建候选")
        try run(200)
        app.backingChanged()
        try check(!frame.has(PV_FLAG_ROAM_AIR) && frame.flying, "换倍率延用旧目标或瞬移")
        try run(5000) { !frame.flying }
        try check(engine.support == 0 && frame.y == floor, "倍率切换后追旧窗")
    }
}

extension SelfTest.RoamFixture {
    func checkManualWindow() throws {
        try run(1000)
        let ledge = target()
        scene.activeFrom = 0
        scene.windows = [ledge]
        let p = try body()
        let box = app.desktop.flip(app.panel.frame)
        let drop = CGPoint(x: work.midX - frame.size / 2 + p.x - box.minX,
                           y: ledge.top - foot + 3 + p.y - box.minY)
        try test.mouse(.leftMouseDown, app, at: p, atTime: clock.uptime)
        clock.advance(200)
        try test.mouse(.leftMouseDragged, app, at: drop, atTime: clock.uptime)
        clock.advance(80)
        try test.mouse(.leftMouseUp, app, at: drop, atTime: clock.uptime)
        try check(frame.event == PV_EVT_LAND_PLACE_LEDGE && engine.support == ledge.id, "手放未接窗")
        try run(350)
        try check(engine.life?.quiet_left_ms == 300_000, "落稳保护没有足五分钟")
        try advance(299_999)
        try check(engine.support == ledge.id && engine.life?.quiet_left_ms == 1 &&
                  scene.probes.isEmpty, "保护期末提前离窗")
        try advance(1)
        scene.reliable = false
        try advance(85_000)
        try check(engine.life?.quiet_left_ms == 0 && engine.support == ledge.id && !frame.flying,
                  "没有可靠复核就主动离窗")
        scene.reliable = true
        try run(12_000) { frame.flying }
        try check(frame.flying && engine.support == 0 && scene.passive.last == ms, "可靠复核后未按期离窗")
    }

    func checkLowerWindow() throws {
        try takeoff(low: false)
        try run(500)
        let lower = target(low: true, id: 72)
        let oldY = frame.y
        scene.windows = [lower]
        try advance(80)
        try check(frame.flying && !frame.has(PV_FLAG_ROAM_AIR) && frame.y >= oldY &&
                  frame.y + foot < lower.top, "目标消失仍在追窗或瞬移")
        try run(5000) { !frame.flying }
        try check(engine.support == lower.id && abs(frame.y + foot - lower.top) < 0.001,
                  "新鲜样本中的低窗未能接住")
    }

    func checkSpaceAndCover() throws {
        scene.windows = [target()]
        try run(60_000) { frame.event == PV_EVT_ROAM_FLY_READY }
        try check(frame.event == PV_EVT_ROAM_FLY_READY, "换空间前没有准备姿势")
        app.environmentChanged(Notification(name: NSWorkspace.activeSpaceDidChangeNotification))
        try run(800)
        try check(scene.probes.count == 2 && frame.event != PV_EVT_ROAM_FLY_READY && !frame.flying,
                  "同屏同窗换空间仍沿用准备")
        let screen = app.desktop.flip(scene.desktop.displays[0].frame)
        scene.windows = [PvWindow(id: 80, left: screen.minX, top: screen.minY,
                                  right: screen.maxX, bottom: screen.maxY)]
        try run(90_000) { app.dormant }
        try check(app.dormant && app.nextWake == nil && !frame.flying, "全屏遮挡没有撤案并停表")
        let count = scene.probes.count
        clock.advance(600_000)
        scene.windows = [target()]
        app.checkCoverage()
        try run(1000)
        try check(!app.dormant && scene.probes.count == count && !frame.flying, "全屏期间计时或恢复后补飞")
    }
}
