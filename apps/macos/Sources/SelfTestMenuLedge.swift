import AppKit

extension SelfTest {
    func managementLedge(_ role: Builtin, in temp: URL, proof: ManagementProof) throws {
        func fixture() throws -> LedgeFixture {
            try LedgeFixture(self, role: role, size: 96, left: false, hz60: false,
                             file: temp.appendingPathComponent(UUID().uuidString + ".sqlite3"), seed: 19)
        }
        let baseline = try fixture(), f = try fixture()
        defer { baseline.app.stop(); f.app.stop() }
        try baseline.point()
        try f.point()
        let start = f.scene.observations.count, reference = baseline.scene.observations.count
        try f.countSamples(proof, help: false, empty: false) {
            try nativeMenu(f.app, bar: false) { menu in
                try checkManagement(menu, f.app, bar: false)
                try f.check(f.phase == PV_LEDGE_PHASE_IDLE && f.app.menuVisit?.offer == nil, "管理预约了跳窗")
            }
        }
        try f.countSamples(proof, help: true, empty: false) {
            try nativeMenu(f.app, bar: true) { $0.performActionForItem(at: $0.indexOfItem(withTitle: "手势帮助")) }
            let panel = try require(f.app.profile?.panel, "窗沿未打开帮助")
            try pageKey(121, in: panel)
            try helpKey(53, panel)
            try f.check(f.app.profile == nil && f.app.menuVisit == nil && f.engine.support == 1, "阅读帮助后改变支撑")
        }
        let afterReading = f.scene.observations.count
        try baseline.tick(250)
        try f.tick(250)
        let control = Array(baseline.scene.observations.dropFirst(reference))
        let safety = Array(f.scene.observations.dropFirst(afterReading))
        try f.check(!safety.isEmpty && safety == control && safety.allSatisfy { $0 == PV_LEDGE_SAMPLE } &&
                    f.engine.support == baseline.engine.support && f.frame.rect == baseline.frame.rect &&
                    f.phase == baseline.phase, "菜单之后支撑复核与无操作对照不一致")
        let jump = try fixture()
        defer { jump.app.stop() }
        try jump.point()
        let opening = jump.scene.observations.count
        try jump.launch()
        let observed = Array(jump.scene.observations.dropFirst(opening))
        try f.check(observed.filter { $0 != PV_LEDGE_SAMPLE } == [PV_LEDGE_OPEN,PV_LEDGE_RIGHT,PV_LEDGE_VERIFY],
                    "独立会话缺少 OPEN、PICK 或起跳 VERIFY")
        proof.snapshots[f.prefix + "-ledge"] = ["reading": Array(f.scene.observations[start..<afterReading]),
            "control": control, "resume": safety, "operations": observed]
        print("ledge \(f.prefix) control=\(control) safety=\(safety) keyboard=\(observed)")
        let lost = try fixture()
        defer { lost.app.stop() }
        try lost.point()
        let cutoff = lost.scene.observations.count
        try lost.app.withKeyboard(inMenuBar: true) { menu in
            try lost.select(menu)
            lost.clock.advance(12_000)
        }
        try lost.check(lost.phase == PV_LEDGE_PHASE_IDLE && !lost.frame.flying &&
                       Array(lost.scene.observations.dropFirst(cutoff)) == [PV_LEDGE_OPEN],
                       "选择后到期仍执行 PICK 或没有撤票")
        proof.passed.insert("jump")
    }
}
