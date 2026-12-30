import AppKit

extension SelfTest.LedgeFixture {
    var wide: PvWindow { PvWindow(id: 1, left: 100, top: 360, right: 900, bottom: 600) }

    func show(_ code: UInt32, _ name: String) throws {
        let corner = code == PV_EVT_CORNER_NEST
        try place(corner ? [] : [wide], center: corner ? (left ? 995 - size / 2 : 5 + size / 2) :
                  (left ? 600 : 400), top: 360)
        let reads = scene.reads
        let at = frame.rect
        try run(16_000) { CharacterPack.ledgeEvents.contains(event) }
        let started = time - landing
        try check((7_000...16_000).contains(started) && event == code, "\(name) 时间或选择错误")
        try beat(code, name)
        try finish(code)
        try check(frame.rect == at && engine.life?.quiet_left_ms == UInt32(300_000 - (time - landing)),
                  "原地节目移动或重算保护")
        let settled = time
        try run(1_800) { CharacterPack.ledgeEvents.contains(event) || (1201...1209).contains(event) }
        try check(time - settled == 1_800 && !CharacterPack.ledgeEvents.contains(event) &&
                  !(1201...1209).contains(event), "节目后补播")
        if corner { try check(scene.reads == reads, "角落主动枚举窗口") }
        else { try check(scene.reads > reads && scene.reads - reads <= (time - landing) / 250 + 1,
                         "承托未复核或逐帧枚举") }
        proofs.formUnion([name, "protected"])
    }

    func sides(balance: Bool) throws {
        var front = PvWindow(id: 2, left: 0, top: 300, right: 300, bottom: 600)
        var support = wide
        let narrow = bodyWidth * 0.65
        if balance {
            if left { support.right = 500 + narrow }
            else { front.right = 500 - narrow }
        }
        try place([front, support], center: 500, top: 360)
        let old = frame.rect
        try run(800) { CharacterPack.ledgeEvents.contains(event) }
        try check(time - landing == 800 && !CharacterPack.ledgeEvents.contains(event), "本来窄或未收紧即触发")
        if left { scene.rows[0].right = 500 - narrow }
        else { scene.rows[1].right = 500 + narrow }
        let start = time
        try run(1_200) { CharacterPack.ledgeEvents.contains(event) }
        try check(time - start >= 300 && frame.rect == old, "未稳定或发生了纠偏")
        if balance {
            try beat(PV_EVT_LEDGE_BALANCE, "balance")
            proofs.insert("balance")
        } else {
            try beat(PV_EVT_LEDGE_HIDE, "hide")
            scene.rows = [front, support]
            try run(1_500) { event == PV_EVT_LEDGE_REVEAL }
            try beat(PV_EVT_LEDGE_REVEAL, "reveal", saveFirst: true)
            proofs.formUnion(["hide", "reveal"])
        }
        try check(engine.support == 1 && frame.rect == old, "真实侧挡造成瞬移或失撑")
    }

    var banks: [PvWindow] {
        [PvWindow(id: 1, left: left ? 700 : 100, top: 174, right: left ? 900 : 300, bottom: 600),
         PvWindow(id: 2, left: left ? 468 : 332, top: 174, right: left ? 668 : 532, bottom: 600)]
    }

    func point() throws {
        try place(banks, center: left ? 752 : 248, top: 174)
        try run(1_900) { event == PV_EVT_CROSS_POINT }
        try check(time - landing >= 1_000 && !frame.flying && engine.support == 1, "提前指向或自动跨窗")
        try beat(PV_EVT_CROSS_POINT, "point")
        try finish(PV_EVT_CROSS_POINT)
        try check(phase == PV_LEDGE_PHASE_IDLE && !frame.flying && engine.support == 1, "指向后自行准备")
        proofs.insert("point")
    }

    func item(_ root: NSMenu) throws -> NSMenu {
        let jumps = root.items.filter { $0.title.hasSuffix("跳") }
        try check(root.item(withTitle: "学节奏…") != nil && root.item(withTitle: "吹泡泡…") != nil &&
                  jumps.map(\.title) == ["向左跳", "向右跳"] && jumps.map(\.isEnabled) == [left, !left] &&
                  phase == PV_LEDGE_PHASE_MENU && app.busy && !app.panel.canBecomeKey, "方向、菜单或焦点异常")
        return root
    }

    func select(_ root: NSMenu) throws {
        let jump = try item(root)
        if left { app.menuDidClose(root) }
        jump.performActionForItem(at: jump.indexOfItem(withTitle: left ? "向左跳" : "向右跳"))
        if !left { app.menuDidClose(root) }
        try check(phase == PV_LEDGE_PHASE_MENU && !frame.flying, "原生菜单返回前提前准备")
    }

    func prepare() throws {
        let reads = scene.reads
        let quiet = engine.life?.quiet_left_ms
        var token: UInt64?
        try app.withKeyboard(inMenuBar: left) { root in
            token = engine.ledgeState?.token
            let held = frame
            try check(scene.reads == reads+1 && (token ?? 0) != 0, "OPEN 未独立取样")
            try check(abs((app.nextWake ?? 0)-12) < 0.001, "跟踪时仍在轮询")
            clock.advance(6_000)
            try check(!held.poseChanged(since: frame) && frame.next_ms == held.next_ms &&
                      scene.reads == reads+1 && engine.life?.quiet_left_ms == quiet, "长菜单补时或重复取窗")
            try select(root)
        }
        try check(engine.ledgeState?.token != token && phase == PV_LEDGE_PHASE_READY &&
                  scene.reads == reads+2 && engine.life?.quiet_left_ms == quiet && !app.busy,
                  "选择未按原票独立复核或补计菜单时间")
        proofs.insert("menu")
    }

    func launch() throws {
        try prepare()
        let selected = time
        let token = engine.ledgeState?.token
        let reads = scene.reads
        try beat(PV_EVT_CROSS_READY, "ready")
        try run(419 - (time - selected))
        try check(event == PV_EVT_CROSS_READY && phase == PV_LEDGE_PHASE_READY &&
                  scene.reads == reads+1 && !frame.flying, "常规采样替代起跳复核")
        try tick(1)
        try check(event == PV_EVT_CROSS_AIR && phase == PV_LEDGE_PHASE_AIR &&
                  engine.ledgeState?.token != token && frame.has(PV_FLAG_CROSS_AIR) && frame.flying &&
                  !frame.has(PV_FLAG_ROAM_AIR) && engine.support == 0 && scene.reads == reads+2 &&
                  (1...16).contains(frame.next_ms), "离地复核或空中标记错误")
    }

    func crossing() throws {
        try point()
        try launch()
        let start = time
        let contact = Int(try suite.require(engine.ledgeState, "缺少下降预测").contact_ms)
        try check((469...510).contains(contact), "稳定窗未给出合法交点")
        try beat(PV_EVT_CROSS_AIR, "air")
        try run(550) { !frame.flying }
        try check((469...527).contains(time-start) && engine.support == 2 && phase == PV_LEDGE_PHASE_IDLE &&
                  abs(frame.y + foot - 174) < 0.001, "飞行时间或脚线错误")
        // A 60 Hz tick may straddle the analytic contact. Its overshoot
        // belongs to LAND, so anchor the 349/350 checks to that contact.
        let arrival = start + contact
        try check((0...16).contains(time - arrival), "未按预测毫秒接脚")
        try beat(PV_EVT_CROSS_LAND, "land")
        try run(349 - (time-arrival))
        try check(event == PV_EVT_CROSS_LAND && engine.support == 2, "专属收势不足 350 ms")
        try tick(1)
        try check(engine.life?.quiet_left_ms == 300_000 && engine.support == 2 && event != PV_EVT_CROSS_LAND,
                  "跨窗稳定后没有重算手放保护")
        proofs.insert("jump")
    }

    func catchLower() throws {
        try point()
        try launch()
        let x = frame.x, reads = scene.reads
        scene.rows = []
        try tick(79)
        try check(scene.reads == reads && event == PV_EVT_CROSS_AIR, "79 ms 过早重采")
        try tick(1)
        try check(scene.reads == reads+1 && engine.ledgeState?.contact_ms == 0 && frame.has(PV_FLAG_CROSS_AIR),
                  "80 ms 撤窗未清预测或未保弧")
        try tick(16)
        try check(scene.reads == reads+1, "空预测按帧取窗")
        let low = PvWindow(id: 3, left: 220, top: 328, right: 780, bottom: 620)
        scene.rows = [low]
        try run(750) { !frame.flying }
        try check(event == PV_EVT_LAND_CATCH_LEDGE && engine.support == 3 && abs(frame.y + foot - low.top) < 0.001 &&
                  (left ? x-frame.x : frame.x-x) > bodyWidth && !frame.has(PV_FLAG_CROSS_AIR),
                  "失约后未沿原弧接下窗")
        proofs.insert("catch")
    }
}
