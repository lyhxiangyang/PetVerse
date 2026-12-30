import AppKit

extension SelfTest {
    /// Minimal PREVIEWs have no travel, ledge, named part, idle activity,
    /// chain or manual menu binding. Only opt-in fixtures get a fake scene.
    func companionPacks(_ temp: URL) throws {
        typealias Object = [String: Any]
        let source = try require(Bundle.main.resourceURL, "内置图集缺失").appendingPathComponent("starmoon")
        let root = temp.appendingPathComponent("synthetic-companion")
        try FileManager.default.copyItem(at: source, to: root)
        let file = root.appendingPathComponent("manifest.json")
        let original = try require(JSONSerialization.jsonObject(with: Data(contentsOf: file)) as? Object, "清单损坏")
        let clips: [Object] = [
            ["id": "tap", "frames": [4,5,6], "fps": 10],
            ["id": "lift", "frames": [255,59,58,218,94], "ms": [460,160,235,285,110], "reduced": 255],
            ["id": "pop", "frames": [198,197,189,94], "ms": [190,160,510,140], "reduced": 189],
            ["id": "one", "frames": [216,219], "ms": [85,75]],
            ["id": "two", "frames": [217,219], "ms": [85,75]],
            ["id": "three", "frames": [218,219], "ms": [85,75]]
        ]
        let unsupported = try require((0..<256).first { p in
            guard let cell = art.sprite(physical: UInt32(p), pixels: 96) else { return false }
            return cell.alpha(column: 52, row: 69) == 0 && (0..<96).contains { cell.alpha(column: 48, row: $0) >= 8 }
        }, "没有承托反例")
        func writePack(_ mask: UInt32, pat: Bool = true, missing: Bool = false, schema: Int = 7,
                       partial: Bool = false) throws -> Artwork {
            var events = ["pose.base": "sit"]
            if pat { events["touch.pat"] = "tap" }
            if mask & PV_COMPANION_BUBBLE != 0 {
                events["bubble.lift"] = "lift"
                if !partial { events["bubble.pop"] = "pop" }
            }
            if mask & PV_COMPANION_RHYTHM != 0 {
                events["echo.first"] = "one"
                events["echo.second"] = "two"
                if !partial { events["echo.third"] = "three" }
            }
            var actions: [Object] = [["id": "sit", "frames": [94,missing ? unsupported : 95], "fps": 4, "loop": true]]
            actions += clips.filter { events.values.contains(($0["id"] as? String) ?? "") }
            let manifest: Object = [
                "schema": schema, "packId": "1d222c57-594a-4d6b-8aaf-cbcdbe38056e", "version": "1.0.0",
                "displayName": "合成", "defaultName": "合成", "cell": 256, "columns": 16, "rows": 16,
                "baseline": 250, "facing": "left", "hit": "alpha", "sha256": original["sha256"] as Any,
                "actions": actions, "events": events
            ]
            try JSONSerialization.data(withJSONObject: manifest, options: .sortedKeys).write(to: file, options: .atomic)
            return try Artwork(directory: root)
        }
        for mask in [PV_COMPANION_BUBBLE, PV_COMPANION_RHYTHM] {
            do {
                _ = try writePack(mask, partial: true)
                throw PetError.test("接受缺结局或少拍的包")
            } catch PetError.pack {}
        }
        for (wanted, pat, missing, schema) in [(0, true, false, 6), (0, true, false, 7), (6, false, false, 7),
                                               (6, true, true, 7), (2, true, false, 7), (4, true, false, 6),
                                               (4, true, false, 7), (6, true, false, 7)] {
            try autoreleasepool {
                let pack = try writePack(UInt32(wanted), pat: pat, missing: missing, schema: schema)
                let suite = SelfTest(art: pack, output: output)
                let expected: UInt32 = !pat || missing ? 0 : UInt32(wanted)
                let raw = try PetVerse.temporaryEngine(preview: pack, uptime: { 50 }, clock: { (1_704_099_600_000, 0) })
                let external = DesktopController(engine: raw, testDesktop: base)
                external.start()
                try expect(raw.companion()?.enabled == 0 && raw.companion(PV_COMPANION_ENABLE, arg: 7) == nil &&
                           !raw.speech.help.contains("轻点一下，再在亮圈") && raw.speech.help.contains("临时预览"),
                           "普通外部预览启用现场信号")
                external.stop()
                let unbound = try PetVerse.temporaryEngine(preview: pack, uptime: { 50 }, clock: { (1_704_099_600_000, 0) })
                try expect(unbound.companion(PV_COMPANION_FIXTURE, arg: 7)?.enabled == (pat ? UInt32(wanted) : 0) &&
                           unbound.companion(PV_COMPANION_FIXTURE, arg: 7) == nil, "无 Ledge 过滤、同代重复启用错误")
                let f = try CompanionRun(suite, temp, seed: 0, preview: true, mask: expected)
                defer { f.app.stop() }
                let help = f.engine.speech.help
                try f.check(f.engine.preview && f.frame.zone_set == 0 && !pack.pack.canCross &&
                            !pack.pack.supports(PV_EVT_TRAVEL_WALK) && pack.pack.chainArt == nil &&
                            !CharacterPack.ledgeEvents.contains(where: pack.pack.supports) &&
                            help.contains("碰泡泡帮它托起。") == (expected & PV_COMPANION_BUBBLE != 0) &&
                            help.contains("看它敲完，轻点一下，再在亮圈里敲三下。") == (expected & PV_COMPANION_RHYTHM != 0),
                            "不应按 17xx、分区或面板能力推断自玩")
                try f.run(expected == 0 ? 150_000 : 3_600_000) { f.state.offering }
                try f.check(f.scene.reads.isEmpty && (expected == 0 ? !f.state.active : f.state.offering),
                            "地面包条件或窗口请求异常，reads=\(f.scene.reads.prefix(8)) history=\(f.history.prefix(8))")
                let offered = f.phase
                if expected != 0 {
                    let bubble = offered == PV_COMPANION_PHASE_BUBBLE_OFFER
                    try f.check(expected & (bubble ? PV_COMPANION_BUBBLE : PV_COMPANION_RHYTHM) != 0 &&
                                (bubble || f.history.contains(PV_EVT_ECHO_THIRD)), "发出未授权的玩法")
                    try f.join(hold: 30, debt: 10, final: false)
                    if !bubble {
                        for _ in 0..<3 { try f.beat(after: 200, hold: 30) }
                    }
                    try f.run(3000) { !f.state.active }
                    try f.check(!f.state.active && f.history.contains(bubble ? PV_EVT_BUBBLE_LIFT : PV_EVT_ECHO_FIRST) &&
                                f.engine.life?.reward_left_ms ?? 0 > 0 && f.app.pet.cue == nil,
                                "纯地面单能力包未能加入、奖励和收尾")
                }
                print("preview schema=\(schema) request=\(wanted) pat=\(pat) missing=\(missing) enabled=\(f.state.enabled) offer=\(offered) reads=\(f.scene.reads.count)")
                try f.stop()
                includeAssertions(from: suite)
            }
        }
    }
}
