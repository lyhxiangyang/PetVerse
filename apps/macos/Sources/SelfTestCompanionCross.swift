import AppKit

extension SelfTest {
    func companionLiftChecks(_ temp: URL) throws {
        for low in [false, true] {
            for fault in ["session", "coverage", "unreliable", "101ms", "100ms"] {
                try autoreleasepool {
                    let f = try CompanionRun(self, temp, seed: 4)
                    defer { f.app.stop() }
                    let top = low ? 720 - f.frame.size * 4/3 + art.pack.foot(f.frame.size) : 360
                    f.scene.rows = [PvWindow(id: 1, left: 32, top: top, right: 968, bottom: 705)]
                    let ready = low ? PV_EVT_ROAM_HOP_READY : PV_EVT_ROAM_FLY_READY
                    try f.run(60_000) { f.event == ready }
                    let at = f.ms, energy = f.engine.life?.energy
                    try f.check(f.event == ready && f.scene.reads.count == 2, "上窗缺少前两次取表")
                    switch fault {
                    case "session": f.scene.input.gate = PV_PRO_UNKNOWN
                    case "coverage":
                        f.scene.input.reliable = false
                        f.app.checkCoverage()
                    case "unreliable": f.scene.reliable = false
                    case "101ms": f.scene.cost = 101
                    default: f.scene.cost = 100
                    }
                    try f.run(619)
                    try f.check(f.event == ready && f.scene.reads.count == 2, "上窗提前撤案或放行")
                    try f.run(1)
                    let accepted = fault == "100ms"
                    try f.check(f.scene.reads.count == 3 && f.scene.reads.last?.time == at+620 &&
                                f.frame.flying == accepted && f.frame.has(PV_FLAG_ROAM_AIR) == accepted &&
                                f.event != ready && f.engine.support == 0 && (f.engine.life?.energy == energy) != accepted,
                                "最后一表未按时结算 \(fault)")
                    print("lift ready=\(ready) fault=\(fault) reads=\(f.scene.reads.map(\.time)) event=\(f.event) air=\(f.frame.flying)")
                    try f.stop()
                }
            }
        }
    }
}

extension SelfTest.CompanionRun {
    func point(automatic: Bool = true) throws {
        try run(60_000) { event == PV_EVT_CROSS_POINT }
        arrival = ms
        stageStart = ms
        try check(history.contains(PV_EVT_ROAM_FLY_READY) && history.contains(PV_EVT_ROAM_FLY_UP) &&
                  history.contains(PV_EVT_LAND_CATCH_LEDGE) && trace.isEmpty && engine.support == (left ? 2 : 1) &&
                  event == PV_EVT_CROSS_POINT && frame.zone_set == 0 && app.pet.facingLeft == left &&
                  engine.life?.quiet_left_ms == 0 && !state.active && app.menuVisit == nil, "没有自主上窗指向")
        if automatic {
            try check(ledge.phase == PV_LEDGE_PHASE_POINT && ledge.token != 0 && ledge.contact_ms == 480 &&
                      ledge.directions == (left ? PV_LEDGE_DIR_LEFT : PV_LEDGE_DIR_RIGHT), "没有锁定唯一方向")
        } else {
            try check(ledge.phase == PV_LEDGE_PHASE_IDLE && ledge.token == 0, "单纯指向也取得起飞票")
        }
    }

    func verify(point: Bool, cost: Int = 0, late: Int = 0) throws {
        let limit = point ? 480 : 420, token = ledge.token
        let due = point ? PV_LEDGE_PHASE_POINT_DUE : PV_LEDGE_PHASE_DUE
        let start = ms
        try run(limit-1)
        try check(ledge.token == token && !frame.flying && (point ? ledge.contact_ms == 1 : ledge.contact_ms == 0),
                  "准备期间普通采样换票或起飞")
        let before = scene.reads.count
        scene.cost = cost
        scene.advance(late + 1)
        try scene.fire()
        scene.cost = 0
        try inspect()
        let accepted = cost <= 100 && late + cost <= 150
        if late <= 150 && cost + late <= 150 {
            try check(scene.reads.count == before+1 && scene.reads.last?.phase == due &&
                      scene.reads.last?.time == start+limit+late, "VERIFY 未独立取表或同轮重复取样")
        }
        try check(ledge.phase == (accepted ? (point ? PV_LEDGE_PHASE_READY : PV_LEDGE_PHASE_AIR) : PV_LEDGE_PHASE_IDLE) &&
                  ledge.token != token && frame.flying == (accepted && !point), "阶段验票错误 cost=\(cost) late=\(late)")
        if accepted {
            try check((point ? (event == PV_EVT_CROSS_READY && frame.zone_set == 0) :
                       (event == PV_EVT_CROSS_AIR && frame.has(PV_FLAG_CROSS_AIR))) &&
                      ledge.token != 0 && app.pet.facingLeft == left, "复验后朝向或原格不符")
        }
        stageStart = ms
    }

    func journey() throws {
        try point()
        try picture("point")
        try verify(point: true)
        try picture("ready")
        try verify(point: false)
        try picture("air")
        let flight = ms, contact = Int(ledge.contact_ms), before = scene.reads.count
        try run(79)
        try check(scene.reads.count == before && contact > 80, "过早重采或没有接脚预测")
        try run(1)
        try check(scene.reads.count == before+1 && scene.reads.last?.phase == PV_LEDGE_PHASE_AIR,
                  "80 ms 未更新空中落点")
        try run(contact-81)
        try check(frame.flying && ledge.contact_ms == 1, "预测触地偏移")
        let penultimate = scene.reads.count
        try run(1)
        stageStart = ms
        try check(event == PV_EVT_CROSS_LAND && engine.support == (left ? 1 : 2) &&
                  ledge.phase == PV_LEDGE_PHASE_IDLE && engine.life?.quiet_left_ms == 0 &&
                  scene.reads.count == penultimate+1 && scene.reads.last?.phase == PV_LEDGE_PHASE_AIR &&
                  abs(frame.y + suite.art.pack.foot(frame.size)-360) < 0.001, "对岸接脚或采样来源错误")
        try picture("land")
        try run(349)
        try check(event == PV_EVT_CROSS_LAND, "落地收势不足 350 ms")
        try run(1)
        try check(event != PV_EVT_CROSS_LAND && engine.life?.quiet_left_ms == 0, "自主落稳出现手放保护")
        let bank = ms
        try run(90_000) { engine.support == 0 }
        let departure = ms
        try check((35_000...80_000).contains(departure-bank) && frame.flying &&
                  history.filter { (1711...1714).contains($0) } == Array(1711...1714) &&
                  scene.reads.last?.time == ms, "提前离窗、没有按期离开或反跳")
        try run(6000) { !frame.flying }
        try check(engine.support == 0 && frame.y == 720-frame.size && !frame.flying &&
                  engine.life?.quiet_left_ms == 0 && trace.isEmpty, "没有自动回到地面")
        print("cross \(name) \(size) \(direction) point=\(arrival) verify=\(scene.reads.filter { [3,7].contains($0.phase) }) air=\(flight) contact=\(contact) leave=\(departure) floor=\(ms)")
    }

    func catchInFlight() throws {
        try point()
        try verify(point: true)
        try verify(point: false)
        try run(120)
        let p = try body()
        try mouse(.mouseMoved, p)
        try check(app.handVisible && frame.has(PV_FLAG_CROSS_AIR), "空中悬停打落伙伴")
        try mouse(.leftMouseDown, p)
        let q = CGPoint(x: p.x + 28, y: p.y + 18)
        try mouse(.leftMouseDragged, q, after: 30)
        try check(frame.has(PV_FLAG_HELD) && app.gesture.dragging && event == PV_EVT_DRAG_CATCH &&
                  !frame.has(PV_FLAG_CROSS_AIR), "真实拖动没有接住自主跨窗")
        scene.rows = []
        try mouse(.leftMouseUp, q, after: 85)
        try run(4000) { !frame.flying && (engine.life?.quiet_left_ms ?? 0) > 0 }
        try check(!frame.flying && engine.support == 0 && frame.y == 720-frame.size &&
                  (engine.life?.quiet_left_ms ?? 0) >= 300_000, "手接后没有按手放收尾")
    }

    func patBeforeFlight(ready: Bool, busyFirst: Bool = false) throws {
        try point(automatic: seed != 26)
        if ready { try verify(point: true) }
        let p = try body()
        let old = app.pet.displayed
        try check(old.zone_set == 0 && old.has(PV_FLAG_CAN_PAT), "跨窗格不应带部位")
        if busyFirst {
            // No intervening step, including step(0). A truly redrawn base
            // is checked separately through real mouse-move delivery.
            try check(pv_roam_scene(engine.handle, engine.epoch, PV_ROAM_BUSY, nil, 0) == PV_PACK_OK,
                      "同刻 BUSY 未接受")
        }
        try mouse(.leftMouseDown, p)
        try mouse(.leftMouseUp, p, after: 30)
        try check(ledge.phase == PV_LEDGE_PHASE_IDLE && app.gesture.pendingTouch != nil, "按下没有普通票")
        try run(500)
        try check(event == PV_EVT_TOUCH_PAT && engine.support == (left ? 2 : 1) && !frame.flying &&
                  !app.chain.visible && !history.contains(PV_EVT_CROSS_AIR), "原帧普通抚摸被改成部位或跨窗")
    }
}

extension SelfTest {
    func companionCrossChecks(_ temp: URL) throws {
        func test(seed: Int = 4, energy: Int = 90, _ action: (CompanionRun) throws -> Void) throws {
            try autoreleasepool {
                let f = try CompanionRun(self, temp, seed: seed, cross: true, energy: energy)
                defer { f.app.stop() }
                try action(f)
                try f.stop()
            }
        }
        try test(seed: 26) { try $0.patBeforeFlight(ready: false, busyFirst: true) }
        try test(energy: 45) { f in
            try f.point(automatic: false)
            try f.check((f.engine.life?.energy ?? .max) < 45, "不是低精力样本")
            try f.run(1600)
            try f.check(!f.history.contains(PV_EVT_CROSS_READY) && !f.frame.flying, "精力不足仍起跳")
        }
        for point in [true, false] {
            for (cost, late) in [(100,0), (101,0), (0,150), (0,151), (100,50), (100,51)] {
                try test { f in
                    try f.point()
                    if !point { try f.verify(point: true) }
                    try f.verify(point: point, cost: cost, late: late)
                    if point && cost+late <= 150 && cost <= 100 { try f.verify(point: false) }
                    print("verify \(point ? "point" : "ready") cost=\(cost) late=\(late) final=\(f.ledge.phase)")
                }
            }
            for fault in ["hover", "move", "gone", "busy", "unreliable", "cover", "menu", "space"] {
                try test { f in
                    try f.point()
                    if !point { try f.verify(point: true) }
                    let original = f.ledge
                    switch fault {
                    case "hover": try f.mouse(.mouseMoved, f.body())
                    case "move": f.scene.rows[0].top += 1
                    case "gone": f.scene.rows = []
                    case "busy": f.scene.input.gate = PV_PRO_UNKNOWN
                    case "unreliable": f.scene.reliable = false
                    case "cover": f.scene.rows.insert(PvWindow(id: 3, left: 20, top: 250, right: 510, bottom: 600), at: 0)
                    case "menu": f.app.trackMenu(true); f.app.trackMenu(false)
                    default: f.app.environmentChanged(Notification(name: NSWorkspace.activeSpaceDidChangeNotification))
                    }
                    try f.run(250)
                    try f.check(f.ledge.phase == PV_LEDGE_PHASE_IDLE && f.ledge.token == 0 &&
                                f.engine.ledge(PV_LEDGE_VERIFY, token: original.token, rows: f.scene.rows) == nil,
                                "普通样本或中断未撤案 \(fault)")
                    try f.run(750)
                    try f.check(!f.history.contains(PV_EVT_CROSS_AIR) && f.engine.life?.quiet_left_ms == 0,
                                "撤案后又跳或伪造手放保护 \(fault)")
                }
            }
        }
        for dt in [150,151] {
            try test { f in
                try f.point()
                try f.verify(point: true)
                try f.verify(point: false)
                try f.run(340)
                let n = f.scene.reads.count
                f.scene.advance(dt)
                try f.scene.fire()
                try f.check(f.scene.reads.count == n+(dt == 150 ? 1 : 0) && (f.engine.support == 1) == (dt == 150) &&
                            f.engine.life?.quiet_left_ms == 0, "空中 150 / 151 边界不符")
            }
        }
        try test { f in
            try f.point()
            try f.verify(point: true)
            try f.verify(point: false)
            f.scene.rows = []
            try f.run(80)
            try f.check(f.ledge.contact_ms == 0 && f.frame.has(PV_FLAG_CROSS_AIR), "换岸后保留预测")
            try f.run(2000) { !f.frame.flying }
            try f.check(f.engine.support == 0 && f.frame.y == 720-f.frame.size &&
                        f.engine.life?.quiet_left_ms == 0 && f.event != PV_EVT_CROSS_LAND, "撤窗空落伪造成功或手放")
        }
    }
}
