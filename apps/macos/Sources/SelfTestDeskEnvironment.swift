import AppKit

extension SelfTest {
    // Isolate reactions. A burst in the same session belongs to the
    // switch cooldown and cannot serve as evidence for independent events.
    func checkDeskEdges(in temp: URL, role: Builtin) throws {
        var rows = [[UInt32]]()
        for expected in [PV_DESK_MOVE, PV_DESK_SHRINK, PV_DESK_GONE, PV_DESK_SWITCH] {
            let r = try DeskRun(self, file: temp.appendingPathComponent(UUID().uuidString + ".sqlite3"))
            defer { r.app.stop() }
            var row = PvWindow(id: 1, left: 200, top: 20, right: 800, bottom: 630)
            r.source.rows = [row]
            r.app.checkCoverage()
            try r.run(100)
            switch expected {
            case PV_DESK_MOVE: row.left += 60; row.right += 60
            case PV_DESK_SHRINK: row.right -= 120
            case PV_DESK_SWITCH: row.id = 2
            default: break
            }
            r.source.rows = expected == PV_DESK_GONE ? [] : [row]
            r.app.checkCoverage()
            func reaction(_ scene: UInt32) throws {
                let s = r.state
                try r.check(s.scene == scene && s.phase == PV_DESK_REACT &&
                            s.flags == PV_DESK_ENABLED | PV_DESK_SAFE | PV_DESK_CONTEXT && s.token == 0,
                            "独立窗口变化未产生预期反应 \(scene)")
                rows.append([s.scene, s.phase, s.flags])
            }
            try reaction(expected)
            if expected == PV_DESK_MOVE {
                try r.run(199)
                r.app.checkCoverage()
                try r.check(r.state.scene == PV_DESK_MOVE, "未静止满 200ms 就停下")
                try r.run(1)
                r.app.checkCoverage()
                try reaction(PV_DESK_STOP)
            }
        }
        deskProof.extra["window-edges-\(role.directory)"] = rows
    }

    func checkDeskTouches(in temp: URL, role: Builtin) throws {
        for twice in [false, true] {
            let r = try DeskRun(self, file: deskIndividual(in: temp, seed: 4))
            defer { r.app.stop() }
            try r.check(r.app.desk.change(PV_DESK_SET, arg: PV_DESK_ENV, origin: r.engine.epoch), "无法启用轻抚")
            r.app.checkCoverage()
            try r.run(1200)
            try r.tap()
            try r.mouse(.mouseMoved, at: CGPoint(x: 2, y: 2))
            if twice {
                try r.run(600)
                try r.tap()
                try r.mouse(.mouseMoved, at: CGPoint(x: 2, y: 2))
            }
            let expected = twice ? PV_DESK_REPEAT : PV_DESK_STROKE
            try r.run(8000) { r.state.scene == expected }
            try r.check(r.state.scene == expected && r.state.phase == PV_DESK_REACT &&
                        !r.app.gesture.isDown && r.app.gesture.pendingTouch == nil &&
                        r.app.interaction == nil && r.state.token == 0,
                        "轻抚分流错误 \(expected)，实际 \(r.scenes)")
            deskProof.extra["touch-\(role.directory)-\(twice ? 2 : 1)"] = r.scenes
        }
        let r = try DeskRun(self, file: deskIndividual(in: temp, seed: 4), width: 150)
        defer { r.app.stop() }
        try r.check(r.app.desk.change(PV_DESK_SET, arg: PV_DESK_ENV, origin: r.engine.epoch), "无法启用桌角")
        r.app.checkCoverage()
        try r.run(50_000) { r.state.scene == PV_DESK_CORNER }
        try r.check(r.state.scene == PV_DESK_CORNER && r.state.phase == PV_DESK_REACT && r.state.token == 0 &&
                    r.app.desk.observation?.clear(r.frame.rect) == true,
                    "窄屏桌角未安全探索 \(r.scenes)")
        r.source.reliable = false
        r.app.checkCoverage()
        try r.check(!r.state.has(PV_DESK_CONTEXT | PV_DESK_SAFE) && r.state.scene != PV_DESK_CORNER,
                    "失效后仍在桌角探索")
        deskProof.extra["corner-\(role.directory)"] = r.scenes
    }

    func checkDeskEnvironment(in temp: URL, role: Builtin) throws {
        try checkDeskEdges(in: temp, role: role)
        try checkDeskTouches(in: temp, role: role)
        for size in [96, 104] {
            let r = try DeskRun(self, file: temp.appendingPathComponent(UUID().uuidString + ".sqlite3"), size: size)
            defer { r.app.stop() }
            try r.run(2000)
            try r.check(r.app.desk.change(PV_DESK_SET, arg: PV_DESK_ENV, origin: r.engine.epoch), "无法启用环境互动")
            var row = r.window
            var seen = Set<UInt32>()
            func supply(_ rows: [PvWindow], _ delay: Int) throws {
                r.source.rows = rows
                r.app.checkCoverage()
                let shot = try require(r.app.desk.observation, "当前屏幕没有普通观测")
                try r.check(shot.windows.map(\.id) == rows.map(\.id) && shot.windows.first?.left == rows.first?.left &&
                            !r.state.has(PV_DESK_EXACT) && r.state.token == 0, "几何、层次或授权不符")
                seen.insert(r.state.scene)
                try r.run(delay)
                seen.insert(r.state.scene)
            }
            try supply([row], 1500)
            for _ in 0..<4 {
                row.left += 28
                row.right += 28
                try supply([row], 250)
            }
            try supply([row], 1800)
            row.right -= 240
            row.bottom -= 170
            try supply([row], 1600)
            try supply([], 2000)
            let second = PvWindow(id: 2, left: 30, top: 80, right: 380, bottom: 350)
            for _ in 0..<3 {
                try supply([row, second], 120)
                try supply([second, row], 120)
            }
            r.source.reliable = false
            r.app.checkCoverage()
            try r.check(r.app.desk.observation == nil && !r.state.has(PV_DESK_SAFE | PV_DESK_CONTEXT) &&
                        r.state.token == 0, "快速切换后失效仍持有对话或场景")
            r.source.reliable = true
            r.source.rows = []
            let narrow = CGRect(x: -304, y: 0, width: 304, height: 600)
            let shifted = Desktop(top: 800, displays: [.init(id: 8, frame: narrow, usable: narrow, fixtureScale: 2)])
            r.app.updateDisplays(shifted)
            try r.check(r.app.desk.observation?.screen == 8 && r.app.desk.observation?.windows.isEmpty == true &&
                        r.app.pet.sprite?.side == 2 * size && !r.state.has(PV_DESK_EXACT), "换屏或变倍率复用旧几何")
            r.source.rows = [.init(id: 3, left: -304, top: 200, right: 0, bottom: 800)]
            r.app.checkCoverage()
            try r.check(r.app.desk.observation == nil && r.state.token == 0, "自动隐藏栏下全屏歧义未失效")
            r.source.rows = []
            r.app.checkCoverage()
            r.app.backingChanged()
            try r.check(r.app.desk.observation?.screen == 8, "倍率变化未重采")
            let history = seen.union(r.scenes).sorted()
            try r.check(history.contains(where: { (PV_DESK_MOVE...PV_DESK_SWITCH).contains($0) }),
                        "没有真实窗口反应 \(history)")
            deskProof.extra["windows-\(role.directory)-\(size)"] = history
            try r.tap()
            try r.run(800)
            try r.tap()
            try r.run(800)
            try r.check(r.app.interaction == nil && !r.app.gesture.isDown && r.app.gesture.pendingTouch == nil &&
                        r.engine.life?.reward_left_ms ?? 0 > 0, "连续单击变成双击或未提交抚摸")
        }
        deskProof.report["windows"] = true
        deskProof.report["switch"] = true
        let f = try DeskRun(self)
        defer { f.app.stop() }
        try f.run(1800)
        var edge = [UInt32]()
        for reason in [PV_DESK_MINIMIZED, PV_DESK_CLOSED] {
            f.source.rows = [f.window]
            f.app.checkCoverage()
            try f.run(1200)
            f.input.extra.flags = reason
            f.source.rows = []
            f.app.checkCoverage()
            f.input.extra.flags = 0
            edge.append(f.state.scene)
            try f.run(4000)
            try f.check(f.app.desk.observation?.windows.isEmpty == true && !f.state.has(PV_DESK_EXACT),
                        "合成消失误读为输入或复用旧窗")
        }
        deskProof.extra["synthetic-window-loss-\(role.directory)"] = edge
    }
}
