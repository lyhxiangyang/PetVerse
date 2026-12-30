import AppKit

extension SelfTest.LedgeFixture {
    func blowTrace() throws -> [NSBitmapImageRep] {
        try faceBubble()
        var images: [NSBitmapImageRep] = []
        for reduced in [false, true] {
            if reduced { app.trigger(.reduceMotion) }
            let panel = try openBlow()
            let view = panel.board
            let start = frame
            try check(start.idle && frame.next_ms == 12_000 && frame.reduced == (reduced ? 1 : 0) &&
                      engine.speech.help.contains("吹泡泡…") && engine.speech.help.contains("送风") &&
                      app.pet.accessibilityHelp() == engine.speech.help, "开局时钟、姿势或帮助错误")
            if !reduced { try boardImage("idle") }
            try tick(1)
            try blowKey(49, equivalent: true)
            try checkBlow(PV_BUBBLE_BLOWING, 1, 250)
            if reduced {
                for (delta, size, wake) in [(599,250,1), (1,600,600), (599,600,1), (1,1000,3800)] {
                    try tick(delta)
                    try checkBlow(PV_BUBBLE_BLOWING, 1, UInt32(size))
                    try check(frame.next_ms == wake, "静态大小仍在逐帧唤醒")
                }
            } else {
                try tick(180)
                try checkBlow(PV_BUBBLE_BLOWING, 1, 250)
                try tick(1419)
                try checkBlow(PV_BUBBLE_BLOWING, 1, 999)
                try tick(1)
                try checkBlow(PV_BUBBLE_BLOWING, 1, 1000)
                try check(frame.next_ms == 3400 && frame.tile == start.tile, "吹满仍重绘或动了")
                try boardImage("blowing")
            }
            try blowKey(49, up: true)
            try checkBlow(PV_BUBBLE_WAIT_WIND, 1, 1000)
            try check(frame.next_ms == 2400 && view.instruction.stringValue == "滚一下，或点送风", "待风文案或截止错误")
            if !reduced { try boardImage("wind") }
            try tick(2399)
            try checkBlow(PV_BUBBLE_WAIT_WIND, 1, 1000)
            try check(view.wind.accessibilityPerformPress(), "第 2399 ms 送风失败")
            let script = SelfTest.BlowOutcome.script(role)
            images += try outcome(script[0], reduced: reduced, start: start)
            try check(view.blow.accessibilityPerformPress(), "辅助吹泡泡失败")
            try checkBlow(PV_BUBBLE_WAIT_WIND, 2, 600)
            try tick(2399)
            try checkBlow(PV_BUBBLE_WAIT_WIND, 2, 600)
            clock.advance(1)
            try check(!view.wind.accessibilityPerformPress(), "第 2400 ms 仍送风")
            images += try outcome(script[1], reduced: reduced, start: start)
            for _ in 0..<12 { try checkBlow(PV_BUBBLE_READY, 2, 0) }
            try tick(11_999)
            try checkBlow(PV_BUBBLE_READY, 2, 0)
            try tick(1)
            try checkBlow(PV_BUBBLE_CLOSED)
            try check(!app.busy && !panel.acceptsInput && !panel.isVisible && !app.ticking &&
                      engine.identity?.packID == role.rawValue && (!reduced || app.nextWake == nil),
                      "闲置未释放或减弱新增唤醒")
        }
        app.trigger(.normalMotion)
        proofs.formUnion(["menu", "hold", "fixed", "wind", "pop", "timing", "reduced"])
        return images
    }
}

extension SelfTest {
    private func mirroredBlow(_ normal: [Data], _ images: [Data], side: Int) -> Bool {
        guard normal.count == 6, images.count == normal.count else { return false }
        for (a,b) in zip(normal, images) {
            guard a.count == side * side * 4 && b.count == a.count && a != b else { return false }
            let matches = a.withUnsafeBytes { (p: UnsafeRawBufferPointer) in
                b.withUnsafeBytes { (q: UnsafeRawBufferPointer) in
                    for y in 0..<side {
                        for x in 0..<side {
                            let l = (y * side + x) * 4, r = (y * side + side - 1 - x) * 4
                            if p.loadUnaligned(fromByteOffset: l, as: UInt32.self) !=
                                q.loadUnaligned(fromByteOffset: r, as: UInt32.self) { return false }
                        }
                    }
                    return true
                }
            }
            if !matches { return false }
        }
        return true
    }

    func testBlow(in temp: URL) throws {
        let fm = FileManager.default
        for name in ["bubble", "bubble-panel", "bubble-details"] {
            try fm.createDirectory(at: output.appendingPathComponent(name), withIntermediateDirectories: true)
        }
        try autoreleasepool { try blowIdentity(in: temp) }
        try blowMenus(in: temp)
        var runs = [Set<String>](), packs = [String](), sizes = Set<Int>()
        let events = Set(CharacterPack.bundledEvents)
        for role in Builtin.allCases {
            let suite = role == .starmoon ? self : SelfTest(art: try Artwork.bundled(role), output: output)
            let pack = suite.art.pack
            try expect(events.count == 102 && events.allSatisfy { pack.capability($0) == PV_CAP_DIRECT } &&
                       pack.text(PV_TEXT_ID) == role.rawValue, "双包事件或身份不完整")
            packs.append(role.directory)
            for size in [96,104] {
                var right: [Data] = []
                for left in [false,true] {
                    try autoreleasepool {
                        let file = temp.appendingPathComponent("blow-\(role.directory)-\(size)-\(left).sqlite3")
                        let f = try LedgeFixture(suite, role: role, size: size, left: left, hz60: false, file: file, seed: 19)
                        defer { f.app.stop() }
                        f.record = size == 104 && !left
                        let images = try f.blowTrace()
                        let raw = try images.map(suite.chainPixels)
                        try f.check(raw.count == 6, "结局实际拍数不足")
                        if !left { right = raw }
                        else { try f.check(mirroredBlow(right, raw, side: size * 2), "两向实画没有逐像素镜像") }
                        let key = "\(role.directory)-\(size)-\(left ? "left" : "right")"
                        try suite.chainContrast(images, key, directory: "bubble-details")
                        try f.blowKeysAndPointer()
                        try f.blowLostUp()
                        try f.blowReturnBeforeUp()
                        try f.blowWheel()
                        try f.blowStale()
                        try f.blowInterrupts()
                        try f.blowHandoff()
                        try f.blowCompact()
                        let hint = try ChainRun(suite, role: role, size: size, left: left)
                        defer { hint.app.stop() }
                        try hint.blowDuringHint()
                        sizes.insert(Int(f.frame.size))
                        try f.check(!f.app.panel.isVisible && !f.app.ticking && !NSApp.isActive &&
                                    NSApp.keyWindow == nil && f.scene.input.idleReads == 0 && !f.app.proactive.active,
                                    "面板取得了真实焦点、显示窗口或读取空闲时长")
                        f.proofs.formUnion(["mirror","privacy"])
                        runs.append(f.proofs)
                        print("泡泡 \(key) seed=19 常规与减弱实绘 \(images.count) 张，\(f.proofs.sorted())")
                    }
                }
            }
            includeAssertions(from: suite)
        }
        let directory = output.appendingPathComponent("bubble")
        let files = try fm.contentsOfDirectory(atPath: directory.path)
        var distinct = Set<Data>()
        for prefix in ["star","qingya"] {
            for action in ["lift","pop"] {
                for beat in 1...2 {
                    let png = try Data(contentsOf: directory.appendingPathComponent("\(prefix)-\(action)-\(beat).png"))
                    let image = try require(NSBitmapImageRep(data: png), "泡泡实绘无法读取")
                    try expect(image.hasAlpha && image.pixelsWide == 208 && image.pixelsHigh == 208 &&
                               distinct.insert(png).inserted, "泡泡实绘重复、无透明度或尺寸错误")
                }
            }
        }
        try expect(pv_bubble_api_version() == 1 && runs.count == 8 && packs == ["starmoon","qingya"] &&
                   sizes.sorted() == [96,104] && files.count == 8, "泡泡回放矩阵未跑全")
        var report: [String: Any] = ["api": pv_bubble_api_version(), "events": events.count,
                                     "sizes": sizes.sorted(), "packs": packs]
        for feature in ["menu", "hold", "fixed", "wind", "pop", "timing", "mirror", "reduced", "privacy", "focus", "wheel", "stale", "interrupt", "exclusive"] {
            let passed = runs.allSatisfy { $0.contains(feature) }
            try expect(passed, "泡泡未核对 \(feature)")
            report[feature] = passed
        }
        facts["bubble"] = report
    }
}
