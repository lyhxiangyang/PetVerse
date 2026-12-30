import AppKit
import QuartzCore

extension SelfTest {
    func bitmap(_ size: CGSize, scale: Int = 2) throws -> NSBitmapImageRep {
        let rep = try require(NSBitmapImageRep(
            bitmapDataPlanes: nil, pixelsWide: Int(size.width) * scale, pixelsHigh: Int(size.height) * scale,
            bitsPerSample: 8, samplesPerPixel: 4, hasAlpha: true, isPlanar: false, colorSpaceName: .deviceRGB,
            bytesPerRow: 0, bitsPerPixel: 0), "无法建立离屏位图")
        rep.size = size
        return rep
    }

    /// Redraw an owned AppKit view into a fresh bitmap, never reading display pixels.
    func capture(_ view: NSView, dark: Bool = false, scale: Int = 2) throws -> NSBitmapImageRep {
        let window = try require(view.window, "自有视图没有窗口")
        let saved = window.appearance
        let requested: NSAppearance.Name = dark ? .darkAqua : .aqua
        let changed = saved?.name != requested
        if changed { window.appearance = NSAppearance(named: requested) }
        defer { if changed { window.appearance = saved } }
        let rep = try bitmap(view.bounds.size, scale: scale)
        view.layoutSubtreeIfNeeded()
        view.effectiveAppearance.performAsCurrentDrawingAppearance {
            view.cacheDisplay(in: view.bounds, to: rep)
        }
        return rep
    }

    func write(_ rep: NSBitmapImageRep, _ name: String) throws {
        let data = try require(rep.representation(using: .png, properties: [:]), "PNG 编码失败")
        try data.write(to: output.appendingPathComponent(name + ".png"), options: .atomic)
    }

    func export(_ view: NSView, _ name: String, dark: Bool = false, scale: Int = 2) throws {
        try write(capture(view, dark: dark, scale: scale), name)
    }

    /// No tile selection here. The running core chooses a pose, the controller
    /// renders it, and the test retains the first actual drawing of each tile.
    func capturePose(_ app: DesktopController, scale: Int = 2) throws -> NSBitmapImageRep {
        let frame = app.engine.frame
        try observe(frame)
        let pixels = Int((frame.size * app.panel.backingScaleFactor).rounded())
        try expect(app.pet.tile == frame.tile && app.pet.sprite === art.sprite(physical: frame.physical, pixels: pixels) &&
                   app.pet.facingLeft == (frame.facing_left != 0), "实际绘制与引擎帧不一致")
        return try capture(app.pet, scale: scale)
    }

    func sampleLiveTile(_ app: DesktopController, rendered: Bool = false) throws {
        let frame = app.engine.frame
        try observe(frame)
        let tile = Int(frame.tile)
        guard !Self.transitionTiles.contains(tile), liveTiles[tile] == nil else { return }
        try expect(frame.action == 2 || (15...19).contains(frame.action), "新动作意外中断")
        if !rendered { app.render() }
        let image = try capturePose(app)
        liveTiles[tile] = try require(image.cgImage, "实际动作绘制失败")
        if [6, 98, 106, 114, 122, 130].contains(tile) {
            try write(image, art.pack.text(PV_TEXT_CLIP_ID, frame.clip))
        }
    }

    func samplePerformance(_ app: DesktopController) throws {
        let frame = app.engine.frame
        try observe(frame)
        let tile = Int(frame.tile)
        guard !Self.transitionTiles.contains(tile), performanceTiles[tile] == nil else { return }
        try expect((20...26).contains(frame.action) && frame.size == 96, "表演中断或尺寸不对")
        let image = try capturePose(app)
        performanceTiles[tile] = try require(image.cgImage, "无法导出表演姿势")
        if [140, 153, 165, 177, 189, 201].contains(tile) {
            try write(image, art.pack.text(PV_TEXT_CLIP_ID, frame.clip))
        }
    }

    private func exportGrid(_ images: [Int: CGImage], _ range: Range<Int>, columns: Int, name: String) throws {
        let rows = range.count / columns
        let sheet = try bitmap(CGSize(width: columns * 108, height: rows * 108))
        let context = try require(NSGraphicsContext(bitmapImageRep: sheet), "无法绘制实际动作预览")
        for (index, tile) in range.enumerated() {
            let image = try require(images[tile], "未实际播放图块 \(tile)")
            let origin = CGPoint(x: index % columns * 108 + 6, y: (rows - 1 - index / columns) * 108 + 6)
            context.cgContext.draw(image, in: CGRect(origin: origin, size: CGSize(width: 96, height: 96)))
        }
        try write(sheet, name)
    }

    func exportLiveTiles() throws {
        try exportGrid(liveTiles, 4..<8, columns: 4, name: "swat")
        try exportGrid(liveTiles, 95..<135, columns: 8, name: "live-actions")
        try exportGrid(performanceTiles, 135..<207, columns: 12, name: "performances")
        facts["live_tiles"] = liveTiles.keys.sorted()
        facts["performance_tiles"] = performanceTiles.keys.sorted()
    }

    func exportScene(_ bubble: InteractionView, pet: PetView) throws {
        let speech = try require(capture(bubble).cgImage, "互动视图绘制失败")
        let animal = try require(capture(pet).cgImage, "宠物视图绘制失败")
        let canvas = try bitmap(CGSize(width: bubble.bounds.width + 46, height: 130 + bubble.bounds.height))
        let context = try require(NSGraphicsContext(bitmapImageRep: canvas), "无法绘制互动预览")
        let cg = context.cgContext
        cg.draw(animal, in: CGRect(x: 23 + bubble.tailX - 48, y: 14, width: 96, height: 96))
        cg.draw(speech, in: CGRect(origin: CGPoint(x: 23, y: 110), size: bubble.bounds.size))
        try write(canvas, "interaction-with-pet")
    }

    /// A schematic of the simulated ledges with the actual rendered pose.
    func exportWindow(_ pet: PetView, frame: PvFrameEx, windows: [PvWindow], reference: CGRect, name: String) throws {
        let animal = try require(capture(pet).cgImage, "窗口场景桌宠绘制失败")
        let canvas = try bitmap(CGSize(width: 600, height: 360))
        let context = try require(NSGraphicsContext(bitmapImageRep: canvas), "窗口场景预览失败")
        let cg = context.cgContext
        func local(_ rect: CGRect) -> CGRect {
            CGRect(x: rect.minX - reference.minX + 54, y: 210 - (rect.maxY - reference.minY),
                   width: rect.width, height: rect.height)
        }
        cg.setFillColor(NSColor(hex: 0xF1ECFA).cgColor)
        cg.fill(CGRect(origin: .zero, size: canvas.size))
        for (index, window) in windows.reversed().enumerated() {
            let rect = local(CGRect(x: window.left, y: window.top, width: window.right - window.left,
                                    height: window.bottom - window.top))
            let outline = CGPath(roundedRect: rect, cornerWidth: 12, cornerHeight: 12, transform: nil)
            cg.addPath(outline)
            cg.setFillColor(NSColor(hex: index == 0 ? 0xFFFDF7 : 0xEEEFFA).cgColor)
            cg.setStrokeColor(NSColor(hex: 0x9283B4).cgColor)
            cg.drawPath(using: .fillStroke)
            for (i, color) in [0xDE797E, 0xF4BA59, 0x6EBE99].enumerated() {
                cg.setFillColor(NSColor(hex: color).cgColor)
                cg.fillEllipse(in: CGRect(x: rect.minX + 15 + CGFloat(i * 18), y: rect.maxY - 22,
                                          width: 10, height: 10))
            }
        }
        cg.draw(animal, in: local(frame.rect))
        try write(canvas, name)
    }

    func testManifest(in temp: URL) throws {
        let fm = FileManager.default
        let root = try require(Bundle.main.resourceURL, "缺少图集资源目录").appendingPathComponent("starmoon")
        for file in ["atlas.png", "portrait.png"] {
            try fm.copyItem(at: root.appendingPathComponent(file), to: temp.appendingPathComponent(file))
        }
        let data = try Data(contentsOf: root.appendingPathComponent("manifest.json"))
        let manifest = try require(try JSONSerialization.jsonObject(with: data) as? [String: Any], "缺少 manifest")
        // This is an independent oracle for the default bundled fixture only.
        // Production reads only pixel references after the Rust compiler accepts the exact bytes.
        fixtureCells = try require(manifest["cellMap"] as? [UInt32], "缺少物理格映射")
        let transitions = try require(manifest["transitions"] as? [String: Any], "缺少过渡定义")
        let path = try require(transitions["path"] as? [Int], "缺少过渡路径")
        let actions = try require(manifest["actions"] as? [[String: Any]], "缺少星月动作")
        var referenced = Set<Int>()
        for action in actions {
            let frames = try require(action["frames"] as? [Int], "缺少动作格")
            fixtureFirstFrames.append(try require(frames.first, "缺少首帧"))
            referenced.formUnion(frames)
            if let reduced = action["reduced"] as? Int { referenced.insert(reduced) }
        }
        let physical = Set(fixtureCells)
        // Both ready clips reuse 211...214. Keep the independent eight
        // transition frames even where their art also belongs to a clip.
        let actionTiles = Set(0..<207).union(211..<262)
        try expect(referenced == actionTiles && Set(path) == Set(Self.transitionTiles) &&
                   physical == Set(UInt32(0)..<256) && fixtureCells.count == 262 && actions.count == 86 &&
                   art.pack.info.logical_count == fixtureCells.count && art.pack.info.physical_count == 16 * 16 &&
                   Set((0..<art.pack.info.physical_count).filter { pv_pack_uses_tile(art.pack.handle, $0) != 0 }) == physical &&
                   art.pack.info.clip_count == actions.count, "星月清单与实载图集不符")
        facts["atlas_frames"] = referenced.count
        facts["transition_tiles"] = path.count
        facts["physical_tiles"] = physical.count
        var errors: [(String, Any)] = [
            ("schema", 2), ("schema", 3), ("schema", 4), ("schema", 5), ("replies", [:]), ("proactive", [:]), ("help", "引导"),
            ("welcome", "问候"), ("welcomeBubble", "cloud"), ("packId", "bad"), ("version", "x"), ("rows", 0), ("cellMap", Array(fixtureCells.dropLast())),
            ("cellMap", [256]), ("cellMap", [-1]), ("cellMap", NSNull()),
            ("transitions", NSNull()), ("transitions", ["path": [262]]),
            ("manual", [["event": "custom.absent", "label": "未知"]]),
            ("events", [:]), ("actions", []), ("baseline", 0), ("atlas", "other.png")
        ]
        for (key, bad) in [("id", "" as Any), ("frames", [262]), ("frames", []), ("fps", 0),
                           ("reduced", 262), ("legacyAction", 20), ("zones", "unknown")] {
            var changed = actions
            changed[0][key] = bad
            errors.append(("actions", changed))
        }
        for (key, value) in errors {
            var broken = manifest
            broken[key] = value
            let json = try JSONSerialization.data(withJSONObject: broken)
            try json.write(to: temp.appendingPathComponent("manifest.json"))
            do {
                _ = try Artwork(directory: temp)
                throw PetError.test("未拒绝错误图集字段 \(key)")
            } catch PetError.pack {}
        }
        facts["invalid_manifests_rejected"] = errors.count
    }

    func fixtureSprite(_ tile: Int, pixels: Int) -> Sprite? {
        art.sprite(physical: fixtureCells[tile], pixels: pixels)
    }

    func testSprites() throws {
        try expect(art.sprite(physical: 256, pixels: 96) == nil && art.sprite(physical: .max, pixels: 96) == nil &&
                   art.sprite(physical: 225, pixels: 513) == nil, "越界物理格或异常缩放未被拒绝")
        for tile in [46, 146, 158, 170, 182, 194] {
            let first = tile == 46 ? 0 : 95
            let sprite = try require(fixtureSprite(first, pixels: 192), "缺少复用格")
            try expect(fixtureSprite(tile, pixels: 192) === sprite, "收势 \(tile) 没有复用原图和命中数据")
        }
        try actionSheet("actions")
        var checked = Set<Int>()
        for size in [96, 104] {
            for scale in [1, 2] {
                for tile in fixtureCells.indices {
                    let sprite = try require(fixtureSprite(tile, pixels: size * scale), "缺少图块 \(tile)")
                    let n = sprite.side
                    let corners = [0, n - 1]
                    for x in corners {
                        for y in corners {
                            try expect(sprite.alpha(column: x, row: y) == 0, "图块 \(tile) 边角不透明")
                        }
                    }
                    // Low landing poses can have a hole at the exact center.
                    // Verify area and a distributed, usable torso instead.
                    var visible = 0, body = 0
                    let middle = n / 4 ..< (3 * n) / 4
                    for row in 0..<n {
                        for x in 0..<n where sprite.alpha(column: x, row: row) > 127 {
                            visible += 1
                            if middle.contains(x) && middle.contains(row) { body += 1 }
                        }
                    }
                    if (71..<79).contains(tile) {
                        // A peeking pet can be almost entirely left of the tile's center.
                        try expect(visible > n * n / 32, "探头帧 \(tile) 缺少可抓取的部分")
                    } else {
                        try expect(visible > n * n / 8 && body > n * n / 20,
                                   "图块 \(tile) 缺少足够的可见区域或躯干")
                    }
                    checked.insert(tile)
                }
            }
        }
        try expect(checked == Set(fixtureCells.indices), "星月清单没有逐格核对")
        facts["sizes_pt"] = [96, 104]
        facts["render_scales"] = [1, 2]
    }

    func testQingyaSheet() throws {
        let root = try require(Bundle.main.resourceURL, "缺少晴芽图集资源目录")
        let data = try Data(contentsOf: root.appendingPathComponent("qingya/manifest.json"))
        let manifest = try require(JSONSerialization.jsonObject(with: data) as? [String: Any], "缺少晴芽清单")
        let actions = try require(manifest["actions"] as? [[String: Any]], "缺少晴芽动作")
        let transitions = try require(manifest["transitions"] as? [String: Any], "缺少晴芽过渡")
        let path = try require(transitions["path"] as? [Int], "缺少晴芽过渡路径")
        var tiles = Set<Int>()
        for action in actions {
            let frames = try require(action["frames"] as? [Int], "缺少晴芽动作格")
            fixtureFirstFrames.append(try require(frames.first, "晴芽动作缺少首格"))
            tiles.formUnion(frames)
            if let reduced = action["reduced"] as? Int { tiles.insert(reduced) }
        }
        let info = art.pack.info
        let used = (0..<info.physical_count).filter { pv_pack_uses_tile(art.pack.handle, $0) != 0 }
        try expect(actions.count == 97 && info.clip_count == 97 && info.columns == 14 && info.rows == 16 &&
                   info.logical_count == 224 && info.physical_count == 224 &&
                   manifest["cellMap"] == nil && used == Array(0..<220) &&
                   tiles == Set(0..<220).subtracting([96]) && tiles.union(path) == Set(0..<220),
                   "晴芽动作、过渡或空格数量错误")
        fixtureCells = used
        try actionSheet("actions-qingya")
    }

    private func actionSheet(_ name: String) throws {
        // Each strip keeps the original 96/104 pt pair at 2x. Wrapping
        // keeps both official action sheets within the PNG side limit.
        let columns = Int(art.pack.info.columns)
        let strips = (fixtureFirstFrames.count + columns - 1) / columns
        let sheet = try bitmap(CGSize(width: columns * 118, height: strips * 240))
        try expect(sheet.pixelsWide <= 4096 && sheet.pixelsHigh <= 4096 &&
                   sheet.pixelsWide * sheet.pixelsHigh <= 16_777_216, "动作预览超出 PNG 尺寸预算")
        let graphics = try require(NSGraphicsContext(bitmapImageRep: sheet), "无法绘制动作预览")
        let cg = graphics.cgContext
        for (row, size) in [96, 104].enumerated() {
            func originY(_ strip: Int) -> Int { (strips - 1 - strip) * 240 + (1 - row) * 120 }
            cg.setFillColor(NSColor(hex: row == 0 ? 0xFFFCF6 : 0x282037).cgColor)
            for strip in 0..<strips {
                cg.fill(CGRect(x: 0, y: originY(strip), width: columns * 118, height: 120))
            }
            for (index, first) in fixtureFirstFrames.enumerated() {
                let sprite = try require(fixtureSprite(first, pixels: size * 2), "动作预览帧缺失")
                let x = index % columns * 118 + (118 - size) / 2
                cg.draw(sprite.image, in: CGRect(x: x, y: originY(index / columns) + 8, width: size, height: size))
            }
        }
        try write(sheet, name)
    }

    enum HitStage: String { case startup, probe }

    /// A guard window above the pet, hint and target bounds each hit query. All are
    /// below the desktop itself. No events are injected, no display is captured
    /// and no other application's window list is consulted.
    func testNativeHit(in temp: URL, stage: HitStage) throws {
        let low = Int(CGWindowLevelForKey(.minimumWindow))
        let desktop = Int(CGWindowLevelForKey(.desktopWindow))
        // Keep the probe near the center of the synthetic display. The
        // desktop plane can be scaled during a Space transition. Separate
        // concurrent fixtures by window level without pushing them to its edges.
        let area = base.displays[0].frame
        let slot = Int(ProcessInfo.processInfo.processIdentifier)
        // 保留最下面三层给旧版探针和自测事件面板。并发任务即使落在同一位置，
        // 也分开上下对照窗之间的查询区间，避免另一套夹具被误算成穿透目标。
        let groups = (desktop - low - 4) / 4
        try expect(groups > 0, "没有可用的隐藏测试层级")
        let bottom = low + 4 + 4 * (slot % groups)
        let rect = CGRect(x: area.midX - 48, y: area.midY - 48, width: 96, height: 96)
        let pet = PetView()
        let upper = PetPanel(view: pet)
        let lower = PetPanel(view: NSView(frame: pet.bounds))
        let guardWindow = PetPanel(view: NSView(frame: pet.bounds))
        let windows = [lower, upper, guardWindow]
        defer { for window in windows { window.orderOut(nil); window.close() } }
        for (index, window) in windows.enumerated() {
            window.level = NSWindow.Level(bottom + (window === guardWindow ? 3 : index))
            // Exclude the fixtures from Space transitions and desktop scaling.
            window.collectionBehavior = [.canJoinAllSpaces, .stationary, .fullScreenAuxiliary, .ignoresCycle]
            window.setFrame(window === upper ? rect : rect.insetBy(dx: -16, dy: -16), display: false)
            if window !== upper { window.backgroundColor = .black }
            try expect(window.level.rawValue < desktop && !window.canBecomeKey, "测试层级或焦点设置错误")
            if window !== upper {
                window.orderFrontRegardless()
                window.display()
            }
        }
        var samples: [[CGPoint]] = []
        for i in 0..<20 {
            let x = i % 4, y = i / 4
            samples.append([CGPoint(x: 4 + x, y: 87 + y), CGPoint(x: 46 + x, y: 46 + y)])
        }
        func target(_ point: CGPoint) -> Int {
            NSWindow.windowNumber(at: upper.convertPoint(toScreen: point),
                                  belowWindowWithWindowNumber: guardWindow.windowNumber)
        }
        // Establish that the lower surface has actually been committed before
        // inserting the sprite. No hit on the sprite itself is ever retried.
        CATransaction.flush()
        let deadline = ProcessInfo.processInfo.systemUptime + 2
        let points = samples.flatMap { $0 } + samples.map { CGPoint(x: $0[1].x, y: $0[1].y - 16) }
        while !points.allSatisfy({ target($0) == lower.windowNumber }) {
            guard ProcessInfo.processInfo.systemUptime < deadline else {
                let hits = points.filter { target($0) == lower.windowNumber }.count
                print("native control \(stage.rawValue) hits=\(hits)/\(points.count) timeout")
                throw PetError.test("WindowServer 未能建立自有测试层，自有下层命中 \(hits)/\(points.count)，" +
                                    "下层和上层就绪 \(lower.isVisible)/\(guardWindow.isVisible)，尚未开始透明命中检测")
            }
            RunLoop.current.run(until: Date(timeIntervalSinceNow: 0.02))
        }
        print("native control \(stage.rawValue) hits=\(points.count)/\(points.count)")
        try expect(points.count == 60 && !NSApp.isActive && NSApp.keyWindow == nil,
                   "原生对照点数不完整或取得了焦点")
        if stage == .startup { return }
        facts["windowserver_control_samples"] = points.count
        let scale = upper.backingScaleFactor
        var transparent = 0
        var opaque = 0
        let poses = ([0, 46, 95, 114, 146, 140, 177] + Self.transitionTiles).flatMap { [($0, false), ($0, true)] }
        func displayFixture(_ sprite: Sprite, _ tile: Int, _ left: Bool) {
            var frame = PvFrameEx()
            frame.base.tile = UInt32(tile)
            frame.base.facing_left = left ? 1 : 0
            frame.physical = fixtureCells[tile]
            pet.display(sprite: sprite, frame: frame)
        }
        for (tile, left) in poses {
            let sprite = try require(fixtureSprite(tile, pixels: Int(96 * scale)), "命中检测图块缺失")
            displayFixture(sprite, tile, left)
            upper.display()
            if !upper.isVisible { upper.orderFrontRegardless() }
            CATransaction.flush()
            RunLoop.current.run(until: Date(timeIntervalSinceNow: 0.16))
            for (i, pair) in samples.enumerated() {
                for (index, sample) in pair.enumerated() {
                    let body = index == 1
                    let lowPose = (207...210).contains(tile)
                    let point = body && lowPose ? CGPoint(x: sample.x, y: sample.y - 16) : sample
                    try expect((pet.hitTest(point) === pet) == body, "自有视图逐像素命中错误，帧 \(tile)，样本 \(i)")
                    let actual = target(point)
                    let owner = actual == upper.windowNumber ? "桌宠" : (actual == lower.windowNumber ?
                        "下层自有窗口" : (actual == 0 ? "未命中任何窗口" : "未命中自有窗口"))
                    try expect(actual == (body ? upper : lower).windowNumber,
                               "\(body ? "身体" : "透明区")意外命中结果为\(owner)，帧 \(tile)，样本 \(i)，镜像 \(left)")
                    if body { opaque += 1 } else { transparent += 1 }
                }
            }
        }
        facts["windowserver_clear_passes"] = transparent
        facts["windowserver_body_hits"] = opaque
        try nativeChainHits(pet: pet, upper: upper, lower: lower, guardWindow: guardWindow, center: rect,
                            target: target)
        try nativeCompanionHits(in: temp, pet: pet, upper: upper, lower: lower, guardWindow: guardWindow,
                                center: rect, target: target)
        // Compare the actual view hit test against the rendered alpha, including
        // all the cropped edge poses, interior gaps and their mirrored versions.
        // Every pose below uses the same appearance. Avoid invalidating
        // the whole window twice for each individual rasterization.
        upper.appearance = NSAppearance(named: .aqua)
        facts["compared_alpha_pixels"] = try compareAlpha(upper, pet: pet, cells: fixtureCells)
    }

    /// Traverse every pixel center, including hairs, interior holes and
    /// mirrored non-integer atlas boundaries. No mouse events are posted.
    func compareAlpha(_ upper: PetPanel, pet: PetView, cells: [UInt32]) throws -> Int {
        var compared = 0
        for size in [96, 104] {
            upper.setContentSize(CGSize(width: size, height: size))
            for scale in [1, 2] {
                let side = size * scale
                let centers = (0..<side).map { (CGFloat($0) + 0.5) / CGFloat(scale) }
                for (tile, physical) in cells.enumerated() {
                    let sprite = try require(art.sprite(physical: physical, pixels: side), "图块缺失")
                    for left in [false, true] {
                        try autoreleasepool {
                            var frame = PvFrameEx()
                            frame.base.tile = fixtureCells.isEmpty ? physical : UInt32(tile)
                            frame.base.facing_left = left ? 1 : 0
                            frame.physical = physical
                            pet.display(sprite: sprite, frame: frame)
                            let image = try capture(pet, scale: scale)
                            let bytes = try require(image.bitmapData, "逐像素绘制数据缺失")
                            let stride = image.bytesPerRow
                            var mismatch = 0
                            for row in 0..<side {
                                let alpha = bytes.advanced(by: row * stride + 3)
                                let y = CGFloat(size) - centers[row]
                                for x in 0..<side {
                                    let point = CGPoint(x: centers[x], y: y)
                                    let drawn = alpha[x * 4] != 0
                                    if drawn != (pet.hitTest(point) === pet) { mismatch += 1 }
                                    compared += 1
                                }
                            }
                            try expect(mismatch == 0, "\(size) 点 \(scale)x 实格 \(physical) 绘制和命中不一致，共 \(mismatch) 个像素")
                        }
                    }
                }
            }
        }
        return compared
    }
}
