import AppKit

extension SelfTest.LedgeFixture {
    func stale() throws {
        try point()
        var old: NSMenu?
        try app.withMenu(inMenuBar: !left) { root in
            old = root
            _ = try item(root)
            let before = engine.life?.quiet_left_ms
            try tick(11_999)
            try check(phase == PV_LEDGE_PHASE_MENU, "菜单提前过期")
            try tick(1)
            try check(phase == PV_LEDGE_PHASE_IDLE && app.nextWake == nil &&
                      engine.life?.quiet_left_ms == before, "12 秒长菜单仍可选择或推进保护")
        }
        try app.withMenu(inMenuBar: left) { root in
            let prior = try suite.require(old, "前一菜单不存在")
            let token = engine.ledgeState?.token
            let stale = try suite.require(prior.item(withTitle: "一起玩")?.submenu, "旧项缺失")
            stale.items[left ? 0 : 1].isEnabled = true
            stale.performActionForItem(at: left ? 0 : 1)
            app.menuDidClose(prior)
            try check(app.busy && phase == PV_LEDGE_PHASE_MENU && engine.ledgeState?.token == token &&
                      app.menuVisit?.choice == nil, "旧选择或关闭消费了本轮")
            try select(root)
            scene.rows[1].right += 1
        }
        try check(phase == PV_LEDGE_PHASE_IDLE && !frame.flying && engine.support == 1, "目标改变仍准备")
        scene.rows = banks
        try run(850)
        try app.withMenu(inMenuBar: !left) { root in
            try select(root)
            app.interruptInput()
        }
        try check(phase == PV_LEDGE_PHASE_IDLE && !frame.flying, "失焦后迟到选择仍生效")
        proofs.insert("stale")
    }

    func quiet() throws {
        app.trigger(.reduceMotion)
        try place(banks, center: left ? 752 : 248, top: 174)
        let reads = scene.reads
        try run(12_000) { CharacterPack.ledgeEvents.contains(event) }
        let anchor = try suite.require(engine.stationarySince, "静态承托缺少时钟")
        let elapsed = Engine.elapsed(from: anchor, to: clock.uptime)
        try check(elapsed < 250 && engine.life?.quiet_left_ms == 288_000 + elapsed && time - landing == 12_000 && frame.reduced != 0 && frame.next_ms == 0 &&
                  (45...49).contains(scene.reads - reads),
                  "减弱状态 next=\(frame.next_ms) quiet=\(engine.life?.quiet_left_ms ?? 0) reads=\(scene.reads - reads) elapsed=\(elapsed)")
        try app.withMenu(inMenuBar: left) { root in
            try check(engine.life?.quiet_left_ms == 288_000 && engine.settleIdle() == 0, "跨菜单漏计或重复计时")
            let branch = try suite.require(root.item(withTitle: "一起玩")?.submenu, "减弱时隐藏方向")
            try check(branch.items.count == 3 && branch.items.last?.isEnabled == true &&
                      branch.items.prefix(2).allSatisfy { !$0.isEnabled }, "减弱时仍允许手动跳")
        }
        app.environmentChanged(Notification(name: NSWorkspace.willSleepNotification))
        let prior = scene.reads
        try tick(60_000)
        try check(app.dormant && app.nextWake == nil && scene.reads == prior, "休眠后仍在轮询")
        app.environmentChanged(Notification(name: NSWorkspace.didWakeNotification))
        try check(!app.dormant && phase == PV_LEDGE_PHASE_IDLE && !frame.flying, "恢复后补跳")
        proofs.insert("quiet")
    }
}

extension SelfTest.LedgeFixture {
    func unattended() throws {
        scene.rows = [wide]
        try run(60_000) { frame.has(PV_FLAG_ROAM_AIR) }
        try check(frame.has(PV_FLAG_ROAM_AIR) && scene.reads == 3, "无人上窗未经历三次勘察")
        try run(4_000) { engine.support == 1 }
        let at = time
        try check(engine.support == 1 && event == PV_EVT_LAND_CATCH_LEDGE, "无人上窗没有接脚")
        try run(18_000) { [PV_EVT_LEDGE_FISH, PV_EVT_LEDGE_NAP].contains(event) }
        try check((7_350...18_000).contains(time-at) && engine.support == 1 &&
                  [PV_EVT_LEDGE_FISH, PV_EVT_LEDGE_NAP].contains(event), "无人上窗没有后续节目")
        let drawing = event
        _ = try suite.capturePose(app)
        try finish(drawing)
        try check(time - at < 35_000 && engine.life?.quiet_left_ms == 0, "无人节目与手放或返程冲突")
        try run(180_000) { engine.support == 0 }
        try check(frame.flying && time-at >= 35_000, "无人节目后没有正常离开")
        try run(5_000) { !frame.flying }
        try check(!frame.flying && engine.support == 0 && frame.y == 720 - size, "无人返程重勾原窗")
    }

    func lateAir(_ dt: Int, miss: Bool = false) throws {
        try point()
        try launch()
        try run(340)
        let p = frame.rect, before = scene.reads
        scene.reliable = !miss
        try tick(dt)
        let crossed = dt == 151 || miss
        try check(scene.reads == before + (dt > 150 ? 0 : 1) && frame.y > p.minY &&
                  (left ? p.minX > frame.x : p.minX < frame.x), "迟帧取窗或横向速度错误")
        if crossed {
            try check(frame.has(PV_FLAG_CROSS_AIR) && engine.support == 0 &&
                      engine.ledgeState?.contact_ms == 0, "长帧或失样仍按旧表接脚")
            scene.reliable = true
            try run(1_500) { !frame.flying }
            try check(engine.support == 0 && frame.y == 720-size && event != PV_EVT_CROSS_LAND,
                      "恢复后倒吸已过的窗沿")
        } else {
            try check(engine.support == 2 && event == PV_EVT_CROSS_LAND, "合法 150 ms 接触步丢失收势")
        }
    }

    func takeover(air: Bool) throws {
        try point()
        if air {
            try launch()
            try mouse(.mouseMoved, body())
            try check(frame.has(PV_FLAG_CROSS_AIR) && app.handVisible, "纯悬停打落跨窗")
        } else {
            try prepare()
            try run(419)
            try check(phase == PV_LEDGE_PHASE_READY, "未到起跳前已撤案")
            try mouse(.leftMouseDown, CGPoint(x: frame.x+0.5, y: frame.y+0.5))
            try check(!app.gesture.isDown && phase == PV_LEDGE_PHASE_READY, "透明角拦截按下或取消准备")
        }
        let p = try body()
        try mouse(.leftMouseDown, p)
        try check(app.gesture.isDown && (air ? frame.flying : phase == PV_LEDGE_PHASE_IDLE), "真实按下未抢先撤准备")
        try mouse(.leftMouseDragged, CGPoint(x: p.x+30, y: p.y+20), delay: 30)
        try check(frame.has(PV_FLAG_HELD) && app.gesture.dragging && phase == PV_LEDGE_PHASE_IDLE &&
                  (!air || event == PV_EVT_DRAG_CATCH), "抓起未接管跨窗")
        app.cancelGesture()
        try check(!app.gesture.isDown && !frame.has(PV_FLAG_CROSS_AIR), "丢捕获后重启跨窗")
    }

    func hardBoundary(air: Bool) throws {
        try point()
        if air { try launch(); try tick(100); app.backingChanged() }
        else { try prepare(); app.updateDisplays(app.desktop) }
        try check(phase == PV_LEDGE_PHASE_IDLE && frame.flying == air && !frame.has(PV_FLAG_CROSS_AIR),
                  "倍率或同尺寸切屏未作废原票")
        try run(500)
        try check(event != PV_EVT_CROSS_LAND && !frame.has(PV_FLAG_CROSS_AIR), "强边界后旧票复活")
    }

    func rejectedGeometry() throws {
        try point()
        var broken = banks[1]
        broken.left = broken.right
        var zero = banks[1]
        zero.id = 0
        let many = banks + (3...255).map { PvWindow(id: UInt64($0), left: 2, top: 680, right: 20, bottom: 710) }
        for invalid in [banks + [banks[0]], [banks[0], broken], [banks[0], zero], many + [PvWindow(id: 256, left: 1, top: 650, right: 50, bottom: 680)]] {
            scene.rows = invalid
            try app.withMenu(inMenuBar: left) { root in
                let choices = try suite.require(root.item(withTitle: "一起玩")?.submenu, "无跳窗分支")
                try check(choices.items.count == 3 && choices.items.prefix(2).allSatisfy { !$0.isEnabled } &&
                          phase == PV_LEDGE_PHASE_IDLE && engine.support == 1, "坏几何开放跳跃或释放承托")
            }
        }
        scene.rows = many
        try run(800)
        scene.cost = 100
        try app.withMenu(inMenuBar: left) { root in _ = try item(root) }
        scene.cost = 101
        try app.withMenu(inMenuBar: left) { root in
            let choices = try suite.require(root.item(withTitle: "一起玩")?.submenu, "无跳窗分支")
            try check(choices.items.count == 3 && choices.items.prefix(2).allSatisfy { !$0.isEnabled } && phase == PV_LEDGE_PHASE_IDLE &&
                      engine.support == 1, "超时样本仍可起跳或释放承托")
        }
    }

    func veto(_ reason: String) throws {
        try point()
        try prepare()
        let quiet = engine.life?.quiet_left_ms
        try tick(250)
        switch reason {
        case "late": try tick(321)
        case "move": scene.rows[1].top += 1; try tick(170)
        case "loss": scene.reliable = false; try tick(170)
        case "unknown": scene.input.gate = PV_PRO_UNKNOWN; try tick(170)
        case "expired": scene.cost = 100; try tick(221)
        case "rewind": try tick(-5)
        case "blur": app.interruptInput(); try tick(170)
        default: throw PetError.test("无撤案场景")
        }
        try check(phase == PV_LEDGE_PHASE_IDLE && !frame.flying && engine.support == 1 &&
                  (engine.life?.quiet_left_ms ?? 0) <= (quiet ?? 0), "准备失败仍跳或改变手放保护 \(reason)")
    }

    func transient() throws {
        try point()
        try app.withMenu(inMenuBar: left) { root in
            _ = try item(root)
            scene.rows[1].top += 1
            app.checkCoverage()
            try check(phase == PV_LEDGE_PHASE_IDLE, "已观察换位未撤菜单")
            scene.rows = banks
            app.menuDidClose(root)
        }
        try check(phase == PV_LEDGE_PHASE_IDLE && !frame.flying, "移回后旧菜单复活")
    }
}

extension SelfTest.LedgeFixture {
    func hoverThenMenu() throws {
        try point()
        try mouse(.mouseMoved, body())
        try check(app.handVisible, "未识别悬停")
        try app.withMenu(inMenuBar: false) { root in
            try check(!app.handVisible, "菜单跟踪保留了小手")
            try select(root)
        }
        try check(phase == PV_LEDGE_PHASE_READY, "悬停或收手丢失此前方向")
        app.pet.cancelOperation(nil)
        try check(phase == PV_LEDGE_PHASE_IDLE && app.pet.tile == frame.tile, "取消操作后残留准备姿势")
    }

    func stability(_ gap: Int) throws {
        try place(banks, center: left ? 752 : 248, top: 174)
        try tick(250)
        try tick(gap)
        try app.withMenu(inMenuBar: true) { root in
            let choices = try suite.require(root.item(withTitle: "一起玩")?.submenu, "无跳窗分支")
            let expected = (300...400).contains(gap)
            try check(choices.items[1].isEnabled == expected && !choices.items[0].isEnabled,
                      "连续样本稳定门槛错误 \(gap)")
        }
    }

    func missedFlight() throws {
        scene.rows = [wide]
        let p = try body()
        let q = CGPoint(x: 460, y: 138)
        try mouse(.leftMouseDown, p)
        try mouse(.leftMouseDragged, q, delay: 150)
        try mouse(.leftMouseUp, q, delay: 80)
        try check(frame.flying && !frame.sampledFlight, "未进入普通下落")
        scene.reliable = false
        try run(6_000) { !frame.flying || engine.support != 0 }
        try check(engine.support == 0 && frame.y == 720-size, "无支撑失样后仍按旧表吸附")
    }

    func falseSqueeze() throws {
        let blocker = PvWindow(id: 4, left: 0, top: 300, right: 500 - 0.65 * bodyWidth, bottom: 600)
        try place([wide, blocker], center: 500, top: 360)
        try run(850)
        scene.rows.swapAt(0, 1)
        try run(950) { CharacterPack.ledgeEvents.contains(event) }
        try check(time-landing == 1800 && !CharacterPack.ledgeEvents.contains(event), "仅换层触发收紧")
        scene.rows = [wide]
        try run(800)
        scene.rows[0].left += 25
        scene.rows[0].right += 25
        try run(900) { CharacterPack.ledgeEvents.contains(event) }
        try check(time-landing == 3500 && engine.support == 1 && frame.rect.midX == 525 &&
                  !CharacterPack.ledgeEvents.contains(event), "跟窗平移触发收紧")
    }
}
