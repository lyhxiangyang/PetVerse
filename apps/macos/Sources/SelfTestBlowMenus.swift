import AppKit

extension SelfTest {
    /// Four independent author packs. Keep the authenticated atlas and logical
    /// indices, rename every clip and vary only optional capability groups.
    func blowMenus(in temp: URL) throws {
        typealias Object = [String: Any]
        let source = try require(Bundle.main.resourceURL, "内置素材缺失").appendingPathComponent("starmoon")
        let dir = temp.appendingPathComponent("玩法菜单")
        try FileManager.default.copyItem(at: source, to: dir)
        let file = dir.appendingPathComponent("manifest.json")
        let doc = try require(try JSONSerialization.jsonObject(with: Data(contentsOf: file)) as? Object, "清单缺失")
        let all = try require(doc["actions"] as? [Object], "动作表缺失")
        for cross in [false,true] {
            for bubble in [false,true] {
                try autoreleasepool {
                    var manifest = doc.filter { ["cell","columns","rows","baseline","cellMap","sha256"].contains($0.key) }
                    manifest["packId"] = "955ac031-3182-4b6a-b7d1-6455accc161a"
                    manifest["schema"] = bubble ? 7 : 6
                    manifest["version"] = "1.0.0"
                    manifest["displayName"] = "纸灯"
                    manifest["defaultName"] = "灯灯"
                    var events = ["pose.base": "base"]
                    var actions: [Object] = [["id": "base", "frames": [95], "fps": 1, "loop": true]]
                    let keys = (cross ? ["cross.ready","cross.air","cross.land"] : []) +
                        (bubble ? ["bubble.lift","bubble.pop"] : [])
                    for key in keys {
                        var clip = try require(all.first { $0["id"] as? String == key }, "找不到动作 \(key)")
                        let alias = "show\(actions.count)"
                        clip["id"] = alias
                        actions.append(clip)
                        events[key] = alias
                    }
                    manifest["actions"] = actions
                    manifest["events"] = events
                    try JSONSerialization.data(withJSONObject: manifest, options: .sortedKeys).write(to: file)
                    let art = try Artwork(directory: dir)
                    let clock = Clock()
                    let engine = try Engine(art: art, storage: .preview, uptime: { clock.uptime },
                                            calendarClock: clock.calendar)
                    try expect(engine.save(name: "", renaming: false), "菜单测试无法内存领养")
                    let fixture = TalkFixture()
                    let app = DesktopController(engine: engine, testDesktop: base, testSignals: fixture.signals,
                                                testPresenter: fixture.present)
                    app.start(recover: true)
                    defer { app.stop() }
                    let labels = (cross ? ["向左跳", "向右跳"] : []) + (bubble ? ["吹泡泡…"] : [])
                    try expect(art.pack.canCross == cross && app.bubble.available == bubble &&
                               engine.speech.help.contains("吹泡泡…") == bubble, "玩法能力或说明与绑定不符")
                    for bar in [false, true] {
                        var opened = false
                        try app.withMenu(inMenuBar: bar) { root in
                            opened = true
                            app.menuVisit?.disable()
                            let games = root.item(withTitle: "一起玩")?.submenu
                            try expect((games == nil) == labels.isEmpty &&
                                       (games?.items.map(\.title) ?? []) == labels &&
                                       (games?.items.filter(\.isEnabled).map(\.title) ?? []) == (bubble ? ["吹泡泡…"] : []),
                                       "预览菜单分组或禁跳错误 \(labels)")
                            if let games, bubble {
                                games.performActionForItem(at: games.indexOfItem(withTitle: "吹泡泡…"))
                                try expect(app.bubble.panel == nil, "菜单尚未退场就开局")
                            }
                        }
                        try expect(opened && (app.bubble.panel != nil) == bubble, "菜单跟踪结束未按独立能力开启")
                        if bubble {
                            let board = try require(app.bubble.panel?.board, "缺少预览面板")
                            try expect(board.blow.accessibilityPerformPress() && board.wind.accessibilityPerformPress() &&
                                       engine.frame.event == PV_EVT_BUBBLE_LIFT, "换名动作不能送风")
                            app.bubble.close()
                        }
                    }
                    print("两种菜单实测 跨窗=\(cross) 泡泡=\(bubble) 子项=\(labels)")
                }
            }
        }
    }
}
