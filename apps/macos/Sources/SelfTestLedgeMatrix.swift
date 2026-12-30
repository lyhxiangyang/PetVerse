import AppKit

extension SelfTest {
    func testLedge(in temp: URL) throws {
        let folder = output.appendingPathComponent("ledge")
        try FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true)
        var runs = [Set<String>]()
        var packs = [String]()
        var sizes = Set<Int>()
        let features = ["fish", "nap", "nest", "hide", "reveal", "balance", "point", "jump",
                        "catch", "menu", "stale", "protected", "quiet", "privacy"]
        for role in Builtin.allCases {
            let suite = role == .starmoon ? self : SelfTest(art: try Artwork.bundled(role), output: output)
            let pack = suite.art.pack
            try expect(pack.text(PV_TEXT_ID) == role.rawValue && CharacterPack.bundledEvents.count == 102 &&
                       CharacterPack.bundledEvents.allSatisfy { pack.capability($0) == PV_CAP_DIRECT },
                       "窗沿角色或绑定缺失")
            packs.append(role.directory)
            for size in [96, 104] {
                for left in [false, true] {
                    for hz60 in [false, true] {
                        var proofs = Set<String>(), seen = Set<UInt32>()
                        var record = size == 104 && !left && !hz60
                        func play(_ seed: Int = 19, _ work: (LedgeFixture) throws -> Void) throws {
                            let file = temp.appendingPathComponent("ledge-\(UUID()).sqlite3")
                            let f = try LedgeFixture(suite, role: role, size: size, left: left, hz60: hz60,
                                                     file: file, seed: seed)
                            defer { f.app.stop() }
                            f.record = record
                            try work(f)
                            try f.check(f.scene.input.idleReads == 0 && !f.app.proactive.active &&
                                        !f.app.panel.isVisible && !f.app.ticking && NSApp.keyWindow == nil,
                                        "读取空闲、触发生效或取得焦点")
                            sizes.insert(Int(f.frame.size))
                            proofs.insert("privacy")
                            seen.formUnion(f.seen)
                            proofs.formUnion(f.proofs)
                        }
                        try play(4) { try $0.show(PV_EVT_LEDGE_FISH, "fish") }
                        try play(20) { try $0.show(PV_EVT_LEDGE_NAP, "nap") }
                        try play { try $0.show(PV_EVT_CORNER_NEST, "nest") }
                        try play { try $0.sides(balance: false) }
                        try play { try $0.sides(balance: true) }
                        try play { try $0.crossing() }
                        record = false
                        try play { try $0.catchLower() }
                        try play { try $0.stale() }
                        try play { try $0.quiet() }
                        if !hz60 && !left {
                            try play { try $0.unattended() }
                            for air in [false, true] {
                                try play { try $0.takeover(air: air) }
                                try play { try $0.hardBoundary(air: air) }
                            }
                            try play { try $0.lateAir(150) }
                            try play { try $0.lateAir(150, miss: true) }
                            try play { try $0.lateAir(151) }
                            try play { try $0.transient() }
                            try play { try $0.hoverThenMenu() }
                            try play { try $0.missedFlight() }
                            try play { try $0.falseSqueeze() }
                            for gap in [299, 300, 400, 401] {
                                try play { try $0.stability(gap) }
                            }
                            try play { try $0.rejectedGeometry() }
                            for veto in ["late", "move", "loss", "unknown", "expired", "rewind", "blur"] {
                                try play { try $0.veto(veto) }
                            }
                        }
                        try expect(seen == Set(CharacterPack.ledgeEvents) && proofs == Set(features), "窗沿矩阵未跑全")
                        runs.append(proofs)
                    }
                }
            }
            includeAssertions(from: suite)
        }
        let names = try FileManager.default.contentsOfDirectory(atPath: folder.path)
        var images = Set<Data>()
        for prefix in ["star", "qingya"] {
            for name in ["hide", "reveal", "balance", "fish", "nap", "nest", "point", "ready", "air", "land"] {
                let data = try Data(contentsOf: folder.appendingPathComponent("\(prefix)-\(name).png"))
                try expect(images.insert(data).inserted && NSBitmapImageRep(data: data)?.pixelsWide == 208,
                           "新动作实绘重复或尺寸不符")
            }
        }
        try expect(names.count == 20 && runs.count == 16 && sizes.sorted() == [96, 104] &&
                   packs == ["starmoon", "qingya"] && pv_ledge_api_version() == 1, "窗沿组合或图数缺失")
        var result: [String: Any] = ["api": pv_ledge_api_version(), "events": CharacterPack.bundledEvents.count,
                                     "sizes": sizes.sorted(), "packs": packs]
        for feature in features { result[feature] = runs.allSatisfy { $0.contains(feature) } }
        facts["ledge"] = result
    }
}
