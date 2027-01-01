import AppKit

extension SelfTest {
    func checkDeskEnvironment(in temp: URL, role: Builtin) throws {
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
