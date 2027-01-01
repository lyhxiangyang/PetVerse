import AppKit

extension SelfTest {
    final class DeskProof {
        var report: [String: Any] = [:]
        var exact = 0
        var frames = 0
        var sizes = Set<Int>()
        var daily = [UInt32]()
        var layout = [String: [String: Any]]()
        var extra = [String: Any]()
    }

    func testDesk(in temp: URL, stage: String = "all") throws {
        let fm = FileManager.default
        for name in ["desktop", "desktop-extra"] {
            try fm.createDirectory(at: output.appendingPathComponent(name), withIntermediateDirectories: true)
        }
        var packs = [String]()
        let events = CharacterPack.bundledEvents
        for role in Builtin.allCases {
            let suite = role == .starmoon ? self : SelfTest(art: try Artwork.bundled(role), output: output)
            suite.deskProof = deskProof
            try expect(suite.art.pack.text(PV_TEXT_ID) == role.rawValue && events.count == 102 &&
                       events.allSatisfy { suite.art.pack.capability($0) == PV_CAP_DIRECT }, "内置事件缺失")
            try autoreleasepool {
                try suite.checkWithdrawal(in: temp, role: role)
                try suite.checkDeskSignals(in: temp)
                try suite.checkSampleAge(in: temp)
                try suite.checkRestoredHit(in: temp, role: role)
                if stage == "guard" { return }
                try suite.checkWriting(role: role)
                try suite.checkWritingLoss(role: role)
                try suite.checkDeskCadence(in: temp, role: role)
                if stage == "s1" { return }
                try suite.checkDaily(in: temp, role: role)
                try suite.checkIndividuals(in: temp, role: role)
                if stage == "s2" { return }
                try suite.checkDeskEnvironment(in: temp, role: role)
                if stage == "s3" { return }
                try suite.checkDeskDialogue(in: temp, role: role)
                if stage == "s4" { return }
                try suite.checkDeskTrip(in: temp, role: role)
                if stage == "s5" { return }
                try suite.checkAutomatic(in: temp, role: role)
                try suite.checkDeskMemory(in: temp, role: role)
                try suite.checkDeskBond(in: temp, role: role)
                try suite.checkDeskSaveFailure(in: temp)
                try suite.checkDeskKeys(in: temp, role: role)
                try suite.checkDeskPrivacyBoundary(in: temp, role: role)
                try suite.checkDeskQuit(in: temp)
                try suite.checkDeskMixed(in: temp, role: role)
            }
            packs.append(role.directory)
            includeAssertions(from: suite)
        }
        try expect(deskProof.frames > 0 && deskProof.exact == 0 && packs.count == 2, "无可靠普通回放或误报精确定位")
        if !deskProof.layout.isEmpty {
            try expect(deskProof.layout.count == 4, "未导出双包问答")
            let json = try JSONSerialization.data(withJSONObject: ["scale": 2, "lines": deskProof.layout],
                                                  options: [.prettyPrinted, .sortedKeys])
            try json.write(to: output.appendingPathComponent("desktop/layout.json"), options: .atomic)
        }
        if stage == "all" || stage == "s4" {
            let suite = SelfTest(art: art, output: output)
            try suite.checkDeskPack(in: temp)
            includeAssertions(from: suite)
            deskProof.extra["minimal_phases"] = suite.deskProof.extra["minimal_phases"]
        }
        if stage == "all" {
            let measured: [String: Any] = [
                "api": pv_desktop_api_version(), "runtime": "macos", "events": events.count,
                "packs": packs, "sizes": deskProof.sizes.sorted(), "input": "synthetic",
                "precision": "unavailable", "exact_frames": deskProof.exact, "daily": deskProof.daily
            ]
            try deskProof.report.merge(measured) { _, _ in throw PetError.test("重复 desktop 证据") }
            facts["desktop"] = deskProof.report
        } else {
            facts["partial"] = stage
        }
        deskProof.extra["single_frames"] = deskProof.frames
        let data = try JSONSerialization.data(withJSONObject: deskProof.extra, options: [.prettyPrinted, .sortedKeys])
        try data.write(to: output.appendingPathComponent("desktop-extra/synthetic.json"), options: .atomic)
    }

    private func checkWithdrawal(in temp: URL, role: Builtin) throws {
        let source = TalkFixture()
        let clock = source.clock
        let path = temp.appendingPathComponent(UUID().uuidString + ".sqlite3")
        let engine = try Engine(art: art, storage: .single(path), uptime: { clock.uptime }, calendarClock: clock.calendar)
        try expect(engine.sync(0) && engine.save(name: "", renaming: false), "离屏陪伴领养失败")
        let narrow = CGRect(x: -308, y: 24, width: 308, height: 540)
        let screens = [
            Desktop.Display(id: 2, frame: narrow.insetBy(dx: 0, dy: -20), usable: narrow, fixtureScale: 2),
            Desktop.Display(id: 1, frame: base.displays[0].frame, usable: base.displays[0].usable, fixtureScale: 1)
        ]
        let desktop = Desktop(top: base.top, displays: screens)
        let test = DesktopController(engine: engine, testDesktop: desktop, testSignals: source.signals)
        test.start()
        defer { test.stop() }

        func sample(_ rows: [PvWindow] = [], _ ok: Bool = true, age: Double = 0,
                    session: UInt32 = PV_PRO_UNAVAILABLE) -> DeskObservation? {
            DeskObservation((100, .init(windows: rows, reliable: ok)), at: 100 + age,
                            desktop: desktop, display: screens[0], session: session)
        }
        let rect = desktop.flip(narrow)
        let row = PvWindow(id: 7, left: -500, top: rect.minY, right: -130, bottom: rect.maxY)
        let edge = CGRect(x: -130, y: rect.minY, width: 104, height: 104)
        let active = try require(sample([row], age: 0.1), "100 ms 完整样本被拒")
        try expect(active.work == rect && active.screen == 2 && active.windows.first?.left == -500 &&
                   active.clear(edge) && !active.clear(edge.offsetBy(dx: -1, dy: 0)) &&
                   !active.clear(edge.offsetBy(dx: 27, dy: 0)), "跨屏坐标或遮挡边界错误")
        try expect(sample([], false) == nil && sample([row,row]) == nil && sample(age: 0.101) == nil &&
                   sample(age: -0.001) == nil && sample(age: .nan) == nil && sample(session: PV_PRO_UNKNOWN) == nil &&
                   sample(session: PV_PRO_BLOCKED) == nil, "过期、重复、锁屏或未知信号被接纳")
        let full = desktop.flip(screens[0].frame)
        try expect(sample([.init(id: 8, left: full.minX, top: full.minY, right: full.maxX, bottom: full.maxY)]) == nil,
                   "未拒绝全屏")
        for display in screens {
            test.updateDisplays(.init(top: base.top, displays: [display]))
            for size in [96, 104] {
                test.trigger(size == 96 ? .size96 : .size104)
                let scale = Int(display.fixtureScale!)
                let prefix = "desktop-extra/desk-\(role.directory)-\(size)-\(scale)x"
                let view = test.pet, panel = test.panel
                try expect(!panel.canBecomeKey && !panel.canBecomeMain && !panel.isVisible &&
                           panel.styleMask.contains(.nonactivatingPanel) && view.bounds.width == CGFloat(size) &&
                           view.sprite?.side == size * scale && !panel.ignoresMouseEvents,
                           "\(prefix) 原生尺寸或焦点错误")
                var hit: CGPoint?
                for y in 0..<size {
                    let point = CGPoint(x: size / 2, y: y)
                    if view.hitTest(point) === view { hit = point; break }
                }
                let body = try require(hit, "\(prefix) 主体不能点击")
                try expect(view.hitTest(.zero) == nil, "透明处未点透")
                try export(view, prefix, scale: scale)
                test.withdrawPet(true)
                test.render()
                let blank = try capture(view, scale: scale)
                try expect(view.hitTest(body) == nil && !view.accessibilityPerformPress() &&
                           !view.isAccessibilityElement() && !panel.isVisible &&
                           blank.colorAt(x: Int(body.x) * scale, y: Int(body.y) * scale)?.alphaComponent == 0,
                           "\(prefix) 退场残留点击或绘制")
                test.withdrawPet(false)
                test.render()
                try expect(view.hitTest(body) === view && view.isAccessibilityElement() &&
                           !panel.isVisible && !NSApp.isActive && NSApp.keyWindow == nil &&
                           source.idleReads == 0, "\(prefix) 恢复抢焦点、未恢复命中或越权取样")
            }
        }
    }
}
