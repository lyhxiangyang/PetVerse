import AppKit

extension SelfTest {
    @MainActor final class ManagementProof {
        var snapshots = [String: Any]()
        var items = [String]()
        var packs = [String]()
        var menuSamples = 0
        var helpSamples = 0
        var passed = Set<String>()
    }

    func testManagement(in temp: URL) throws {
        let fm = FileManager.default, proof = ManagementProof()
        for name in ["management","management-extra"] {
            try fm.createDirectory(at: output.appendingPathComponent(name), withIntermediateDirectories: true)
        }
        try menuPreviews(in: temp, proof: proof)
        for role in Builtin.allCases {
            let suite = role == .starmoon ? self : SelfTest(art: try Artwork.bundled(role), output: output)
            let f = try LedgeFixture(suite, role: role, size: 96, left: false, hz60: false,
                                     file: temp.appendingPathComponent("management-\(role.directory).sqlite3"), seed: 19)
            defer { f.app.stop() }
            let folder = temp.appendingPathComponent("预览-" + role.directory)
            let source = try require(Bundle.main.resourceURL, "角色素材缺失").appendingPathComponent(role.directory)
            try fm.copyItem(at: source, to: folder)
            let preview = SelfTest(art: try Artwork(directory: folder), output: output)
            try preview.checkPreviewActions(f.prefix, in: folder, proof: proof)
            includeAssertions(from: preview)
            try f.managementMenus(proof)
            try f.guides(proof)
            try f.keyActions(proof)
            try f.invitations(proof)
            try f.refuseMenus(proof)
            try f.controlHandoff(proof)
            try suite.menuTimers(in: temp)
            try suite.managementLedge(role, in: temp, proof: proof)
            proof.packs.append(role.directory)
            includeAssertions(from: suite)
        }
        proof.passed.insert("preview")
        let data = try JSONSerialization.data(withJSONObject: proof.snapshots, options: [.prettyPrinted, .sortedKeys])
        try data.write(to: output.appendingPathComponent("management-extra/controls.json"), options: .atomic)
        try expect(proof.menuSamples == 0 && proof.helpSamples == 0 && proof.packs == ["starmoon","qingya"],
                   "管理或帮助发起了玩法取表，或缺少角色")
        var report: [String: Any] = ["items": proof.items, "packs": proof.packs,
            "timeout_ms": Int(DesktopController.MenuVisit.timeout * 1000),
            "menu_play_samples": proof.menuSamples, "help_play_samples": proof.helpSamples]
        let required: Set<String> = ["resume","tray","preview","hidden","no_play","keyboard","focus","cancel",
                                     "stale","capability","invite","manual_zero","jump","bubble","rhythm"]
        try expect(proof.passed == required, "管理验收组缺项 \(required.subtracting(proof.passed))")
        for name in required { report[name] = proof.passed.contains(name) }
        facts["management"] = report
    }
}

extension SelfTest.LedgeFixture {
    func countSamples(_ proof: SelfTest.ManagementProof, help: Bool, empty: Bool, _ work: () throws -> Void) throws {
        let before = scene.reads, index = scene.observations.count
        try work()
        let calls = scene.observations.dropFirst(index)
        let play = calls.filter { $0 != PV_LEDGE_SAMPLE }.count
        if help { proof.helpSamples += play } else { proof.menuSamples += play }
        try check(play == 0 && (!empty || (calls.isEmpty && before == scene.reads)) &&
                  phase != PV_LEDGE_PHASE_MENU && engine.echoState?.token == 0 && engine.bubbleState?.token == 0,
                  "管理或阅读产生玩法令牌、提前取表或跳过安全分流")
        print("management \(prefix) help=\(help) empty=\(empty) reads=\(scene.reads-before) operations=\(Array(calls))")
    }

    func managementMenus(_ proof: SelfTest.ManagementProof) throws {
        let id = engine.identity
        for bar in [false, true] {
            let start = frame
            let key = prefix + (bar ? "-bar" : "-body")
            try countSamples(proof, help: false, empty: true) {
                try suite.nativeMenu(app, bar: bar) { root in
                    let names = try suite.checkManagement(root, app, bar: bar)
                    if proof.items.isEmpty { proof.items = names }
                    try check(proof.items == names && app.menuVisit?.offer == nil, "入口不一致或管理菜单有方向")
                    proof.snapshots[key] = suite.menuRows(root)
                }
                try check(id == engine.identity && frame.input_stamp == start.input_stamp &&
                          !frame.poseChanged(since: start) && frame.mood == start.mood &&
                          app.profile == nil && app.interaction == nil && !app.busy, "管理开关造成输入")
                try suite.nativeMenu(app, bar: bar) { root in
                    root.performActionForItem(at: root.indexOfItem(withTitle: "暂停自主活动"))
                    try check(frame.paused == 0, "跟踪尚未结束就执行指令")
                }
                try check(frame.paused == 1, "菜单暂停失败")
                try suite.nativeMenu(app, bar: bar) { root in
                    try suite.checkManagement(root, app, bar: bar)
                    proof.snapshots[key + "-paused"] = suite.menuRows(root)
                    root.performActionForItem(at: root.indexOfItem(withTitle: "恢复自主活动"))
                }
                try check(frame.paused == 0, "菜单恢复失败")
            }
        }
        proof.passed.formUnion(["resume","tray"])
        app.environmentChanged(Notification(name: NSApplication.didHideNotification))
        try check(app.dormant, "应用隐藏未挂起")
        app.withMenu(inMenuBar: false) { _ in proof.snapshots["hidden-body"] = true }
        try check(proof.snapshots["hidden-body"] == nil, "隐藏宠物仍可命中")
        try suite.nativeMenu(app, bar: true) { root in
            try suite.checkManagement(root, app, bar: true, hidden: true)
            proof.snapshots[prefix + "-hidden"] = suite.menuRows(root)
            let i = root.indexOfItem(withTitle: "手势帮助")
            root.items[i].isEnabled = true
            root.performActionForItem(at: i)
        }
        try check(app.profile == nil && app.dormant, "禁用项被伪造启用")
        app.environmentChanged(Notification(name: NSApplication.didUnhideNotification))
        app.environmentChanged(Notification(name: NSWorkspace.willSleepNotification))
        var slept = true
        app.withMenu(inMenuBar: true) { _ in slept = false }
        try check(slept && app.dormant, "休眠新增了入口")
        app.environmentChanged(Notification(name: NSWorkspace.didWakeNotification))
        try check(!app.dormant && engine.identity == id, "恢复时伙伴丢失")
        proof.passed.insert("hidden")
    }

    func guides(_ proof: SelfTest.ManagementProof) throws {
        let desktop = app.desktop
        for width in [308,636] {
            let area = CGRect(x: 0, y: 0, width: width + 12, height: width == 308 ? 520 : 720)
            app.updateDisplays(Desktop(top: area.height, displays: [.init(id: 1, frame: area, usable: area)]), recover: true)
            try countSamples(proof, help: true, empty: true) {
                try suite.nativeMenu(app, bar: width == 308) { root in
                    root.performActionForItem(at: root.indexOfItem(withTitle: "手势帮助"))
                    try check(app.profile == nil && app.busy, "帮助抢占管理菜单")
                }
                let name = prefix + "-\(width)"
                proof.snapshots[name] = try suite.checkGuide(app, outputName: "management/" + name, width: width)
                let help = try suite.require(app.profile, "帮助消失")
                try suite.pageKey(119, in: help.panel)
                try suite.pageKey(115, in: help.panel)
                try suite.helpKey(53, help.panel, equivalent: width == 636)
                try check(!app.busy && app.profile == nil && app.menuVisit == nil &&
                          help.view.keyboard?.accessibilityPerformPress() == false, "Esc 未关闭或旧按钮可重入")
            }
        }
        app.updateDisplays(desktop, recover: true)
        proof.passed.insert("focus")
    }
}
