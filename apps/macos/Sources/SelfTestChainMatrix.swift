import AppKit

extension SelfTest {
    func testChain(in temp: URL) throws {
        let fm = FileManager.default
        let folder = output.appendingPathComponent("chain")
        try fm.createDirectory(at: folder, withIntermediateDirectories: true)
        try fm.createDirectory(at: output.appendingPathComponent("chain-details"), withIntermediateDirectories: true)
        try testChainPacks(in: temp)
        var runs = [Set<String>]()
        var packs = [String]()
        var sizes = Set<Int>()
        let events = Set(CharacterPack.bundledEvents)
        let features: Set<String> = ["pair", "repeat", "expiry", "timing", "interrupt", "hover", "rewards",
                                     "reduced", "mirror", "hit", "reunion", "answers", "privacy"]
        for role in Builtin.allCases {
            let suite = role == .starmoon ? self : SelfTest(art: try Artwork.bundled(role), output: output)
            let pack = suite.art.pack
            try expect(events.count == 100 && events.allSatisfy { pack.capability($0) == PV_CAP_DIRECT } &&
                       pack.info.schema == 7 && pack.text(PV_TEXT_ID) == role.rawValue, "接龙角色或事件缺失")
            packs.append(role.directory)
            try suite.chainIdle(role, in: temp)
            try suite.chainReopen(role, in: temp)
            for size in [96, 104] {
                for left in [false, true] {
                    try autoreleasepool {
                        var proofs = Set<String>()
                        for hz60 in [false, true] {
                            var strip: [NSBitmapImageRep] = []
                            for route in Route.routes(role) {
                                for reduced in [false, true] {
                                    let f = try ChainRun(suite, role: role, size: size, left: left, hz60: hz60)
                                    defer { f.app.stop() }
                                    let pair = try f.round(route, reduced: reduced)
                                    if !hz60 && !reduced { strip += pair }
                                    proofs.insert(route.name)
                                    if reduced { proofs.insert("reduced") }
                                    sizes.insert(Int(f.frame.size))
                                    proofs.formUnion(["hover", "mirror", "hit", "privacy"])
                                }
                            }
                            if !hz60 {
                                let key = "\(role.directory)-\(size)-\(left ? "left" : "right")"
                                try suite.chainContrast(strip, key)
                            }
                        }
                        let rule = Route.routes(role)[left ? 1 : 0]
                        try suite.chainTiming(role, size: size, left: left, rule: rule)
                        proofs.insert("timing")
                        try suite.chainRewards(role, size: size, left: left, rule: rule)
                        proofs.insert("rewards")
                        let expiry = try ChainRun(suite, role: role, size: size, left: left)
                        defer { expiry.app.stop() }
                        try expiry.deadlines(rule)
                        proofs.insert("expiry")
                        let interruption = try ChainRun(suite, role: role, size: size, left: left)
                        defer { interruption.app.stop() }
                        try interruption.interrupt(rule)
                        let support = try ChainRun(suite, role: role, size: size, left: left)
                        defer { support.app.stop() }
                        try support.support(rule)
                        proofs.insert("interrupt")
                        var poses = try suite.chainReunions(role, size: size, left: left, in: temp)
                        proofs.insert("reunion")
                        poses += try suite.chainAnswers(role, size: size, left: left, in: temp)
                        proofs.insert("answers")
                        try suite.chainContrast(poses, "\(role.directory)-\(size)-\(left ? "left" : "right")-shows")
                        runs.append(proofs)
                    }
                }
            }
            includeAssertions(from: suite)
        }
        let names = try fm.contentsOfDirectory(atPath: folder.path)
        var images = Set<Data>()
        for prefix in ["star", "qingya"] {
            for name in ["pair-hint", "pair-end", "repeat-hint", "repeat-end"] {
                let image = try Data(contentsOf: folder.appendingPathComponent("\(prefix)-\(name).png"))
                let rep = try require(NSBitmapImageRep(data: image), "接龙图片损坏")
                try expect(rep.pixelsWide == 208 && rep.pixelsHigh == 208 && rep.hasAlpha && images.insert(image).inserted,
                           "接龙图片重复、无透明度或尺寸错误")
            }
        }
        try expect(names.count == 8 && runs.count == 8 && sizes.sorted() == [96,104] &&
                   packs == ["starmoon","qingya"] && pv_chain_api_version() == 1, "接龙组合缺失")
        var result: [String: Any] = ["api": pv_chain_api_version(), "events": events.count,
                                     "sizes": sizes.sorted(), "packs": packs]
        for key in features {
            let passed = runs.allSatisfy { $0.contains(key) }
            try expect(passed, "接龙未验证 \(key)")
            result[key] = passed
        }
        facts["chain"] = result
    }
}
