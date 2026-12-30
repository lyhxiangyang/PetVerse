import AppKit

extension SelfTest {
    func menuPreviews(in temp: URL, proof: ManagementProof) throws {
        let fm = FileManager.default
        let root = try require(Bundle.main.resourceURL, "缺少角色素材")
        let folder = temp.appendingPathComponent("菜单临时包")
        try fm.copyItem(at: root.appendingPathComponent("starmoon"), to: folder)
        let file = folder.appendingPathComponent("manifest.json")
        typealias Object = [String: Any]
        let original = try require(JSONSerialization.jsonObject(with: Data(contentsOf: file)) as? Object, "缺少原清单")
        for manual in [false, true] {
            var manifest = original.filter { ["cell","columns","rows","baseline","cellMap","sha256"].contains($0.key) }
            manifest["schema"] = manual ? 6 : 7
            manifest["packId"] = "7ee7dbaf-f0b9-49de-b0f5-151dfd8da9de"
            manifest["version"] = "1.0.0"
            manifest["displayName"] = "小雪"
            manifest["defaultName"] = "雪团"
            manifest["events"] = ["pose.base": "base"]
            var actions: [Object] = [["id": "base", "frames": [95], "fps": 1, "loop": true]]
            if manual {
                actions.append(["id": "w", "frames": [113, 114], "fps": 4, "reduced": 113])
                manifest["manual"] = [["name": "挥手", "clip": "w"]]
            }
            manifest["actions"] = actions
            try JSONSerialization.data(withJSONObject: manifest, options: .sortedKeys).write(to: file)
            let art = try Artwork(directory: folder)
            let suite = SelfTest(art: art, output: output)
            try suite.checkPreviewActions(manual ? "manual-zero" : "base-only", in: folder, proof: proof)
            includeAssertions(from: suite)
        }
        proof.passed.formUnion(["capability", "manual_zero"])
        let fileURL = temp.appendingPathComponent("启动器").appendingPathComponent(LocalLaunch.profileName)
        try fm.createDirectory(at: fileURL.deletingLastPathComponent(), withIntermediateDirectories: true)
        for failed in [false, true] {
            if failed { try Data("synthetic-corrupt".utf8).write(to: fileURL) }
            let launch = coldStart(fileURL, root: root, fixture: TalkFixture())
            defer { launch.stop() }
            let menu = launch.launcherMenu()
            try expect(launch.desktop == nil && (launch.problem != nil) == failed && (launch.form != nil) == !failed &&
                       menu.items.map(\.title) == ["显示 PetVerse","退出 PetVerse"] &&
                       menu.items.allSatisfy { $0.submenu == nil && $0.target === launch && $0.action != nil },
                       "初遇或异常态出现假身份或管理入口")
            proof.snapshots[failed ? "failed" : "unadopted"] = menuRows(menu)
        }
    }

    func checkPreviewActions(_ name: String, in folder: URL, proof: ManagementProof) throws {
        let fm = FileManager.default
        func files() throws -> [String: Data] {
            var files = [String: Data]()
            for url in try fm.contentsOfDirectory(at: folder, includingPropertiesForKeys: nil) {
                files[url.lastPathComponent] = try Data(contentsOf: url)
            }
            return files
        }
        let before = try files()
        let source = TalkFixture(), clock = source.clock
        let engine = try PetVerse.temporaryEngine(preview: art, uptime: { clock.uptime }, clock: clock.calendar)
        var samples = 0
        let app = DesktopController(engine: engine, testDesktop: base, testSignals: source.signals,
            testPresenter: source.present, testScene: { _ in samples += 1; return .init(windows: [], reliable: true) })
        defer { app.stop() }
        app.start(recover: true)
        let custom = name == "manual-zero" || name == "base-only"
        let hasManual = name != "base-only"
        try expect(engine.preview && !engine.persistent && engine.frame.idle &&
                   engine.speech.help.contains("可在键盘操作中查看包内表演") == hasManual &&
                   engine.speech.compact.contains("可在键盘操作中查看包内表演") == hasManual &&
                   engine.speech.help.contains("等它举起手，再单击回应。") == !custom &&
                   engine.speech.help.contains("看看示例") == engine.proactive.hasExamples &&
                   !engine.speech.help.contains("窗沿也能接住") && !engine.speech.help.contains("向左跳"),
                   "预览说明与实际能力不符 \(name)")
        for bar in [false, true] {
            try nativeMenu(app, bar: bar) { root in
                try checkManagement(root, app, bar: bar)
                proof.snapshots["\(name)-preview-\(bar)"] = menuRows(root)
                root.performActionForItem(at: root.indexOfItem(withTitle: bar ? "改名…" : "手势帮助"))
            }
            if bar {
                let rename = try require(app.profile?.view, "预览改名缺失")
                let note = "仅本次预览生效，不写入本地档案"
                try expect(rename.mode == .rename && rename.subviews.compactMap { $0 as? NSTextField }.contains {
                    $0.stringValue == note && !$0.isHidden && $0.intrinsicContentSize.width <= $0.frame.width
                }, "预览昵称没有清晰标记有效期")
                try export(rename,"management-extra/\(name)-rename")
                rename.nameField.stringValue = "临时名"
                try sendButtonAction(rename.confirm)
                try expect(engine.name == "临时名" && app.profile == nil, "临时改名未生效")
            } else {
                proof.snapshots[name + "-preview-guide"] = try checkGuide(app,
                    outputName: "management-extra/\(name)-guide", width: 636)
                let help = try require(app.profile, "预览帮助已关闭")
                try helpKey(53, help.panel)
            }
        }
        try app.withKeyboard(inMenuBar: true) { root in
            proof.snapshots[name + "-operations"] = menuRows(root)
            let manual = root.item(withTitle: "包内表演")?.submenu
            try expect((manual != nil) == hasManual && root.item(withTitle: "向左跳") == nil &&
                       root.item(withTitle: "向右跳") == nil && (root.item(withTitle: "击掌") != nil) == !custom &&
                       (manual?.items.map(\.title) ?? []) == Array(engine.menuLabels.dropFirst(custom ? 0 : 1)),
                       "预览误发邀请、丢失作者原始序号或可跳窗")
            if custom {
                try expect(root.items.map(\.title) == (hasManual ? ["本地互动","包内表演"] : ["本地互动"]),
                           "无能力包出现多余指令")
            }
            if let manual {
                try expect(manual.items.first?.isEnabled == true, "首个作者项不可用")
                manual.performActionForItem(at: 0)
            }
        }
        if hasManual {
            try expect(app.lastPerformance == (custom ? 0 : 1) &&
                       (!custom || (engine.menuLabels == ["挥手"] && art.pack.text(PV_TEXT_CLIP_ID, engine.frame.clip) == "w" &&
                       engine.frame.tile == 113)), "作者首项没有按原索引派发")
            try export(app.pet, "management-extra/\(name)-first-manual")
        }
        let after = try files()
        try expect(after == before && samples == 0 && source.idleReads == 0 && source.gateReads == 0,
                   "临时包有落盘或现场读取")
        let fresh = try PetVerse.temporaryEngine(preview: art, uptime: { clock.uptime }, clock: clock.calendar)
        try expect(fresh.name == art.pack.text(PV_TEXT_DEFAULT_NAME), "重开预览继承了临时昵称")
        print("preview \(name) menu=\(engine.menuLabels) first=\(String(describing: app.lastPerformance)) samples=\(samples) unchanged=\(after == before)")
    }
}
