import AppKit

extension SelfTest {
    func deskToggle(_ title: String, on app: DesktopController) throws {
        try app.withMenu(inMenuBar: true) { root in
            _ = try checkManagement(root, app, bar: true)
            let menu = try require(root.item(withTitle: "设置")?.submenu?.item(withTitle: "桌面陪伴")?.submenu,
                                   "缺少桌面陪伴设置")
            let item = try require(menu.item(withTitle: title), "缺少设置 \(title)")
            try expect(item.isEnabled, "无法操作 \(title)")
            menu.performActionForItem(at: menu.index(of: item))
        }
    }

    func checkDaily(in temp: URL, role: Builtin) throws {
        for size in [96, 104] {
            let r = try DeskRun(self, file: temp.appendingPathComponent(UUID().uuidString + ".sqlite3"),
                                size: size, scale: size == 96 ? 1 : 2)
            defer { r.app.stop() }
            try r.run(1800)
            try deskToggle("日常小事", on: r.app)
            try r.check(r.state.options == PV_DESK_DEFAULT & ~PV_DESK_DAILY, "关闭日常改变其他授权")
            try deskToggle("日常小事", on: r.app)
            try r.check(r.state.options == PV_DESK_DEFAULT, "日常设置未恢复")
            try r.check(r.app.desk.change(PV_DESK_SET, arg: PV_DESK_DAILY, origin: r.engine.epoch),
                        "无法独立启用日常")
            r.app.checkCoverage()
            func start() throws {
                try r.run(240_000) { r.state.phase == PV_DESK_ACTIVITY }
                try r.check((PV_DESK_TIDY...PV_DESK_MISHAP).contains(r.state.scene) &&
                            r.state.phase == PV_DESK_ACTIVITY && r.state.token == 0 && r.app.pet.activity != nil,
                            "日常未开始或无可访问状态 \(r.scenes)")
            }
            try start()
            let scene = r.state.scene
            try r.picture("daily-\(role.directory)-\(size)")
            try r.run(30_000) { r.state.phase != PV_DESK_ACTIVITY }
            try r.check(r.state.phase != PV_DESK_ACTIVITY && r.state.token == 0, "日常没有自行结束")
            if size == 96 { deskProof.daily.append(scene) }
            deskProof.sizes.insert(Int(r.frame.size))
            try start()
            try r.tap()
            try r.run(600)
            try r.check(r.state.phase != PV_DESK_ACTIVITY && !r.app.gesture.isDown &&
                        r.app.interaction == nil && r.app.gesture.pendingTouch == nil, "单击未中断日常")
            try start()
            let p = try r.body()
            try r.mouse(.leftMouseDown, at: p)
            let q = CGPoint(x: p.x + (p.x > 600 ? -65 : 65), y: p.y - 40)
            try r.mouse(.leftMouseDragged, at: q, after: 75)
            try r.check(r.frame.has(PV_FLAG_HELD) && r.state.phase != PV_DESK_ACTIVITY, "提起未中断日常")
            try r.mouse(.leftMouseUp, at: q, after: 90)
            try r.check(!r.app.gesture.isDown, "释放未结束拖动")
        }
        deskProof.report["touch"] = true
        deskProof.report["drag"] = true
    }

    func checkDeskPack(in temp: URL) throws {
        let source = try require(Bundle.main.resourceURL, "缺少内置图集").appendingPathComponent("starmoon")
        let root = temp.appendingPathComponent("desk-minimal")
        try FileManager.default.copyItem(at: source, to: root)
        let file = root.appendingPathComponent("manifest.json")
        let base = try require(JSONSerialization.jsonObject(with: Data(contentsOf: file)) as? [String: Any], "清单损坏")
        var results = [[UInt32]]()
        for label in ["小圆", "小方"] {
            let manifest: [String: Any] = [
                "schema": 7, "packId": "bc824482-96b5-448c-8baa-6be8da311115", "version": "1.0.0",
                "displayName": label, "defaultName": label, "cell": 256, "columns": 16, "rows": 16,
                "baseline": 250, "facing": "left", "hit": "alpha", "sha256": base["sha256"] as Any,
                "actions": [["id": "sit", "frames": [94,95], "fps": 4, "loop": true]], "events": ["pose.base": "sit"]
            ]
            try JSONSerialization.data(withJSONObject: manifest, options: .sortedKeys).write(to: file, options: .atomic)
            let suite = SelfTest(art: try Artwork(directory: root), output: output)
            let r = try DeskRun(suite)
            defer { r.app.stop() }
            try r.run(70_000)
            try r.check(r.state.token == 0 && r.engine.companionAbilities == 0 &&
                        [94,95].contains(r.frame.physical), "缺动作包越权触发或没有收尾")
            results.append(r.phases)
            includeAssertions(from: suite)
        }
        try expect(results[0] == results[1], "只换显示名改变了缺动作回退")
        deskProof.extra["minimal_phases"] = results
    }
}
