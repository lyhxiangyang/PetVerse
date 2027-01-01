import AppKit
import SQLite3

extension SelfTest {
    func checkAdoptionFailures(in dir: URL, root: URL) throws {
        let fm = FileManager.default
        try checkPlayStore(in: dir)
        let f = TalkFixture()
        let file = dir.appendingPathComponent("并行.sqlite3")
        let empty = try Engine(art: art, storage: .single(file), uptime: { 0 }, calendarClock: f.clock.calendar)
        try expect(!empty.frame.hasPet && empty.identity?.packID == Builtin.starmoon.rawValue, "空档打开后没有包")
        let initial = try Engine.localIdentity(file)
        try expect(initial == nil, "有效空档探查到虚假的伙伴")
        let first = coldStart(file, root: root, fixture: f)
        let second = coldStart(file, root: root, fixture: f)
        defer { first.stop(); second.stop() }
        let a = try require(first.form, "首个窗口未展示")
        let b = try require(second.form, "第二个窗口未展示")
        try sendButtonAction(a.cards[0])
        try sendButtonAction(b.cards[1])
        a.nameField.stringValue = "月白"
        b.nameField.stringValue = "雨青"
        let writer = TestWriter(file)
        try expect(writer.lock(), "未能锁住空档")
        try sendButtonAction(b.confirm)
        try expect(second.desktop == nil && b.problem.contains("忙") && b.nameField.stringValue == "雨青" &&
                   b.cards[1].chosen && b.confirm.isEnabled && writer.unlock(), "写忙覆盖了选择或未释放锁")
        try sendButtonAction(b.confirm)
        let owner = try require(second.desktop?.engine, "写忙解除后未成功重试")
        let expected = try require(owner.identity, "缺少已写入的原伙伴")
        try sendButtonAction(a.confirm)
        try expect(first.desktop == nil && first.form === a && !a.problem.isEmpty &&
                   a.nameField.stringValue == "月白" && a.cards[0].chosen, "异包竞争者覆盖存档")
        try sendButtonAction(a.cards[1])
        try sendButtonAction(a.confirm)
        try expect(first.desktop == nil && a.problem.contains("已更改") && owner.identity == expected,
                   "同包竞争者打开已有实例后继续领养")
        try expect(!empty.save(name: "过时", renaming: false), "旧空档句柄覆盖了新伙伴")
        let stored = try Engine.localIdentity(file)
        try expect(stored == expected && expected.packID == Builtin.qingya.rawValue && owner.name == "雨青",
                   "并发领养后的身份不唯一")
        var wrong: UnsafeMutableRawPointer?
        let code = file.path.withCString { pv_open_pack_ex($0, art.pack.handle, PV_OPEN_SINGLE, &wrong) }
        try expect(code == PV_PACK_MISMATCH && wrong == nil, "已领养档案允许用另一个包强开")

        let bad = dir.appendingPathComponent("坏档.sqlite3")
        let bytes = Data("不可覆盖".utf8)
        try bytes.write(to: bad)
        let broken = coldStart(bad, root: root, fixture: f)
        let after = try Data(contentsOf: bad)
        try expect(broken.problem != nil && broken.form == nil && broken.desktop == nil && after == bytes,
                   "坏档被当成了空档")
        broken.stop()
        let version = dir.appendingPathComponent("异版.sqlite3")
        try fm.copyItem(at: file, to: version)
        var db: OpaquePointer?
        try expect(sqlite3_open_v2(version.path, &db, SQLITE_OPEN_READWRITE, nil) == SQLITE_OK &&
                   sqlite3_exec(db, "PRAGMA user_version=99", nil, nil, nil) == SQLITE_OK &&
                   sqlite3_close(db) == SQLITE_OK, "未建立异版合成档")
        let newer = coldStart(version, root: root, fixture: f)
        try expect(newer.problem?.contains("版本") == true && newer.form == nil && newer.desktop == nil,
                   "遇到异版档案未终止")
        newer.stop()
        try checkBundleIsolation(in: dir, root: root, file: file)
    }

    func checkPlayStore(in dir: URL) throws {
        let single = dir.appendingPathComponent("新档.sqlite3")
        let local = dir.appendingPathComponent("本地多实例.sqlite3")
        let old = dir.appendingPathComponent("旧版合成.sqlite3")
        let missing = try Engine.localIdentity(single)
        try expect(LocalLaunch.profileName == "profiles-0.18.sqlite3" && missing == nil &&
                   !FileManager.default.fileExists(atPath: single.path), "新版本探查误建档或路径错误")
        for storage in [Engine.Storage.single(single), .file(local)] {
            let engine = try makeEngine(storage: storage, uptime: { 100 })
            try expect(engine.save(name: "团子", renaming: false), "隔离格式样本建立失败")
        }
        // Change each big-endian discriminator independently and together.
        let data = try Data(contentsOf: single)
        try expect(data.count > 72 && data[60..<64].elementsEqual([0, 0, 0, 5]) &&
                   data[68..<72].elementsEqual("PV18".utf8), "正式档头不是 PV18 / 5")
        var cases = [(single, PV_OPEN_LOCAL), (local, PV_OPEN_SINGLE)]
        for (suffix, version) in [(0x30, 4), (0x31, 4), (0x31, 3), (0x32, 3), (0x32, 5), (0x32, 4),
                                  (0x33, 3), (0x33, 5), (0x33, 4), (0x34, 3), (0x34, 5), (0x34, 4),
                                  (0x35, 3), (0x35, 5), (0x35, 4), (0x36, 3), (0x36, 5), (0x36, 4),
                                  (0x37, 3), (0x37, 4), (0x37, 5), (0x38, 4), (0x38, 6)] {
            var wrong = data
            wrong[71] = UInt8(suffix)
            wrong[63] = UInt8(version)
            let fixture = old.appendingPathExtension("\(suffix)-\(version)")
            try wrong.write(to: fixture)
            cases.append((fixture, PV_OPEN_SINGLE))
        }
        for (file, mode) in cases {
            let before = try Data(contentsOf: file)
            var context: UnsafeMutableRawPointer?
            let status = file.path.withCString { pv_open_pack_ex($0, art.pack.handle, mode, &context) }
            if let context { pv_close(context) }
            try expect(status == PV_STORE_VERSION && context == nil, "串开档案未隔离")
            if mode == PV_OPEN_SINGLE {
                do {
                    _ = try Engine.localIdentity(file)
                    throw PetError.test("错误档头通过只读探查")
                } catch PetError.profile(PV_STORE_VERSION) {}
            }
            let after = try Data(contentsOf: file)
            try expect(after == before, "串开改写了已有档案")
        }
    }

    private func checkBundleIsolation(in dir: URL, root: URL, file: URL) throws {
        let fm = FileManager.default
        let scratch = dir.appendingPathComponent("隔离副本")
        let unused = dir.appendingPathComponent("不会创建.sqlite3")
        try fm.createDirectory(at: scratch, withIntermediateDirectories: true)
        let moon = scratch.appendingPathComponent("starmoon")
        let rain = scratch.appendingPathComponent("qingya")
        let f = TalkFixture()
        let before = try Data(contentsOf: file)
        // Even an exact built-in copy supplied by the preview route cannot enter SINGLE.
        func preview(_ source: URL, bundled: Bool) throws {
            let reads = f.gateReads
            let copy = try Artwork(directory: source)
            let engine = try PetVerse.temporaryEngine(preview: copy, uptime: { f.clock.uptime }, clock: f.clock.calendar)
            var probes = 0
            let app = DesktopController(engine: engine, testDesktop: base, testSignals: f.signals, testScene: { _ in
                probes += 1
                return .init(windows: [], reliable: true)
            })
            app.start(recover: true)
            defer { app.stop() }
            let menu = NSMenu()
            app.populate(menu, inMenuBar: true)
            for _ in 0..<600 {
                f.advance(app, 100)
                try expect(probes == 0 && !engine.frame.has(PV_FLAG_SCENE_DUE) &&
                           !engine.frame.has(PV_FLAG_ROAM_AIR | PV_FLAG_LEDGE_DUE | PV_FLAG_CROSS_AIR), "预览发起了自主找窗")
            }
            try expect((pv_pack_is_bundled(copy.pack.handle) == 1) == bundled && engine.mode == PV_OPEN_PREVIEW &&
                       engine.speech.help.contains("临时预览不读取真实窗口") && !engine.speech.help.contains("自己飞上窗沿") &&
                       !engine.persistent && engine.proactive.hasExamples && !engine.proactive.available &&
                       !engine.configure(PV_PRO_ON, origin: engine.epoch) && engine.frame.hasPet &&
                       menu.item(withTitle: "查看身份卡…") == nil && !engine.allowsMultiple &&
                       engine.save(name: "预览", renaming: true) && f.gateReads == reads && f.idleReads == 0,
                       "外包进入正式存档、读取会话或获得主动授权")
        }
        try fm.copyItem(at: root.appendingPathComponent("qingya"), to: moon)
        try fm.copyItem(at: root.appendingPathComponent("starmoon"), to: rain)
        for candidate in [unused, file] {
            let swapped = coldStart(candidate, root: scratch, fixture: f)
            try expect(swapped.problem != nil && swapped.desktop == nil && swapped.form == nil,
                       "两个合法包对调后未拒绝启动")
            swapped.stop()
        }
        try preview(moon, bundled: true)
        try preview(rain, bundled: true)
        try fm.removeItem(at: moon)
        try fm.removeItem(at: rain)
        try fm.copyItem(at: root.appendingPathComponent("starmoon"), to: moon)
        try fm.copyItem(at: root.appendingPathComponent("qingya"), to: rain)
        let manifest = moon.appendingPathComponent("manifest.json")
        var changed = try Data(contentsOf: manifest)
        changed.append(32)
        try changed.write(to: manifest)
        try preview(moon, bundled: false)
        let forged = coldStart(unused, root: scratch, fixture: f)
        try expect(forged.problem != nil && forged.form == nil, "同 ID 改一字节的合法清单进入初遇")
        forged.stop()
        let after = try Data(contentsOf: file)
        try expect(before == after, "预览或错误路由改变正式档案")
        let existing = coldStart(file, root: scratch, fixture: f)
        try expect(existing.desktop?.engine.identity?.packID == Builtin.qingya.rawValue && existing.form == nil,
                   "已有档案启动时错误依赖另一个包")
        existing.stop()
        try fm.removeItem(at: moon)
        try fm.copyItem(at: root.appendingPathComponent("starmoon"), to: moon)
        let atlas = rain.appendingPathComponent("atlas.png")
        try fm.removeItem(at: atlas)
        let launch = coldStart(unused, root: scratch, fixture: f)
        let form = try require(launch.form, "展示头像时加载了图集")
        form.nameField.stringValue = "小雨"
        try sendButtonAction(form.cards[1])
        try sendButtonAction(form.confirm)
        try expect(!form.problem.isEmpty && form.nameField.stringValue == "小雨" && launch.desktop == nil &&
                   !fm.fileExists(atPath: unused.path), "缺图集仍建库或清空昵称")
        launch.stop()
    }
}
