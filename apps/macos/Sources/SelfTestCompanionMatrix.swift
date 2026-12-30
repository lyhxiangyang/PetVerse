import AppKit

extension SelfTest {
    struct CompanionSample {
        let art: Artwork
        let frame: PvFrameEx
        let cue: CompanionCue
    }

    func testCompanion(in temp: URL) throws {
        let fm = FileManager.default
        for dir in ["companion", "companion-extra"] {
            try fm.createDirectory(at: output.appendingPathComponent(dir), withIntermediateDirectories: true)
        }
        var checks = Set<String>()
        try companionLiftChecks(temp)
        try companionCrossChecks(temp)
        try companionPacks(temp)
        checks.insert("capability")
        try companionInputChecks(temp)
        try companionStaleChecks(temp)
        checks.formUnion(["timing", "stale"])
        try companionInterruptChecks(temp)
        checks.formUnion(["interrupt", "reduced", "exclusive"])
        var records = [[String: Any]](), runs = [Set<String>]()
        var sizes = Set<Int>(), packs = [String]()
        for role in Builtin.allCases {
            let suite = role == .starmoon ? self : SelfTest(art: try Artwork.bundled(role), output: output)
            let pack = suite.art.pack
            try expect(pack.text(PV_TEXT_ID) == role.rawValue && CharacterPack.bundledEvents.count == 102 &&
                       CharacterPack.bundledEvents.allSatisfy { pack.capability($0) == PV_CAP_DIRECT },
                       "自玩角色或事件绑定有缺失")
            packs.append(role.directory)
            for size in [96, 104] {
                for left in [false, true] {
                    var proofs = Set<String>()
                    func play(_ seed: Int, cross: Bool = false, _ work: (CompanionRun) throws -> Void) throws {
                        try autoreleasepool {
                            let f = try CompanionRun(suite, temp, seed: seed, size: size, left: left, cross: cross)
                            defer { f.app.stop() }
                            try work(f)
                            sizes.insert(Int(f.frame.size))
                            records += f.pictures
                            try f.stop()
                        }
                    }
                    try play(4, cross: true) { f in
                        if left && size == 104 { try f.guide() }
                        try f.journey()
                    }
                    proofs.formUnion(["autonomous", "cross", "return"])
                    try play(4, cross: true) { try $0.patBeforeFlight(ready: left, busyFirst: size == 104) }
                    proofs.insert("pat")
                    try play(4, cross: true) { try $0.catchInFlight() }
                    proofs.insert("catch")
                    for joined in [true, false] {
                        try play(4) { try $0.bubbleOutcome(joined: joined, record: true) }
                        proofs.insert(joined ? "lift" : "pop")
                        try play(15) { try $0.rhythmOutcome(joined: joined, record: true, long: left) }
                        proofs.insert("demo")
                        if joined { proofs.formUnion(["listen", "replay"]) }
                    }
                    for seed in [4, 15] {
                        try play(seed) { f in
                            try f.offer()
                            try f.doubleTap(f.center)
                        }
                        try play(seed) { f in
                            if seed == 4 { try f.offer() } else { try f.listen() }
                            let p = f.center
                            try f.mouse(.leftMouseDown, p, after: 20)
                            try f.drag(from: p, coalesced: left)
                        }
                    }
                    proofs.formUnion(["double", "drag", "mirror", "privacy"])
                    runs.append(proofs)
                }
            }
            if suite !== self { companionSamples += suite.companionSamples }
            includeAssertions(from: suite)
        }
        let folder = output.appendingPathComponent("companion")
        let names = try fm.contentsOfDirectory(atPath: folder.path)
        var distinct = Set<Data>()
        for prefix in ["star", "qingya"] {
            for state in ["bubble", "invite", "listen", "two"] {
                for direction in ["right", "left"] {
                    let name = "\(prefix)-\(state)-\(direction).png"
                    let bytes = try Data(contentsOf: folder.appendingPathComponent(name))
                    let rep = try require(NSBitmapImageRep(data: bytes), "实绘无法读取 \(name)")
                    try expect(distinct.insert(bytes).inserted && rep.pixelsWide == 208 && rep.pixelsHigh == 208 &&
                               rep.hasAlpha && rep.samplesPerPixel == 4 && names.contains(name), "实绘重复或规格不符 \(name)")
                }
            }
        }
        let data = try JSONSerialization.data(withJSONObject: records, options: [.prettyPrinted, .sortedKeys])
        try data.write(to: output.appendingPathComponent("companion-extra/trace.json"), options: .atomic)
        try expect(names.count == 16 && companionSamples.count == 32 && records.count == 256 &&
                   runs.count == 8 && sizes.sorted() == [96, 104] && packs == ["starmoon", "qingya"], "自玩矩阵未完整执行")
        var report: [String: Any] = ["api": pv_companion_api_version(), "events": CharacterPack.bundledEvents.count,
                                     "packs": packs, "sizes": sizes.sorted()]
        for key in ["autonomous", "cross", "return", "pat", "catch", "lift", "pop", "demo", "listen",
                    "replay", "double", "drag", "mirror", "privacy"] {
            let verified = runs.allSatisfy { $0.contains(key) }
            try expect(verified, "自玩漏项 \(key)")
            report[key] = verified
        }
        for key in ["timing", "stale", "interrupt", "exclusive", "capability", "reduced"] {
            try expect(checks.contains(key), "缺少反例 \(key)")
            report[key] = checks.contains(key)
        }
        facts["companion"] = report
    }
}
