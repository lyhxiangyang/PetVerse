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
    private func capture(_ view: NSView, dark: Bool = false, scale: Int = 2) throws -> NSBitmapImageRep {
        let window = try require(view.window, "自有视图没有窗口")
        let saved = window.appearance
        defer { window.appearance = saved }
        window.appearance = NSAppearance(named: dark ? .darkAqua : .aqua)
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

    func export(_ view: NSView, _ name: String, dark: Bool = false) throws {
        try write(capture(view, dark: dark), name)
    }

    /// No tile selection here. The running core chooses a pose, the controller
    /// renders it, and the test retains the first actual drawing of each tile.
    func capturePose(_ app: DesktopController) throws -> NSBitmapImageRep {
        let frame = app.engine.frame
        try observe(frame)
        let pixels = Int((frame.size * app.panel.backingScaleFactor).rounded())
        try expect(app.pet.tile == frame.tile && app.pet.sprite === art.sprite(tile: Int(frame.tile), pixels: pixels) &&
                   app.pet.facingLeft == (frame.facing_left != 0), "实际绘制与引擎帧不一致")
        return try capture(app.pet)
    }

    func sampleLiveTile(_ app: DesktopController, rendered: Bool = false) throws {
        let frame = app.engine.frame
        try observe(frame)
        let tile = Int(frame.tile)
        guard !Artwork.transitionTiles.contains(tile), liveTiles[tile] == nil else { return }
        try expect(frame.action == 2 || (15...20).contains(frame.action), "新动作意外中断")
        if !rendered { app.render() }
        let image = try capturePose(app)
        liveTiles[tile] = try require(image.cgImage, "实际动作绘制失败")
        let clip = Artwork.clips[Int(frame.action) - 1]
        let pose = frame.action == 20 ? 8 : (frame.action == 2 ? 2 : 3)
        if tile == clip.tiles.lowerBound + pose { try write(image, clip.id) }
    }

    func samplePerformance(_ app: DesktopController) throws {
        let frame = app.engine.frame
        try observe(frame)
        let tile = Int(frame.tile)
        guard !Artwork.transitionTiles.contains(tile), performanceTiles[tile] == nil else { return }
        try expect((21...26).contains(frame.action) && frame.size == 96, "表演中断或尺寸不对")
        let image = try capturePose(app)
        performanceTiles[tile] = try require(image.cgImage, "无法导出表演姿势")
        let clip = Artwork.clips[Int(frame.action) - 1]
        if tile == clip.tiles.lowerBound + (frame.action == 21 ? 5 : 6) {
            try write(image, clip.id)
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
        try exportGrid(liveTiles, 95..<151, columns: 8, name: "live-actions")
        try exportGrid(performanceTiles, 151..<223, columns: 12, name: "performances")
        facts["live_tiles"] = liveTiles.keys.sorted()
        facts["performance_tiles"] = performanceTiles.keys.sorted()
    }

    func exportScene(_ bubble: InteractionView, pet: PetView) throws {
        let speech = try require(capture(bubble).cgImage, "互动视图绘制失败")
        let animal = try require(capture(pet).cgImage, "宠物视图绘制失败")
        let canvas = try bitmap(CGSize(width: 396, height: 324))
        let context = try require(NSGraphicsContext(bitmapImageRep: canvas), "无法绘制互动预览")
        let cg = context.cgContext
        cg.draw(animal, in: CGRect(x: 150, y: 14, width: 96, height: 96))
        cg.draw(speech, in: CGRect(origin: CGPoint(x: 23, y: 110), size: bubble.bounds.size))
        try write(canvas, "interaction-with-pet")
    }

    /// A schematic of the simulated ledges with the actual rendered pose.
    func exportWindow(_ pet: PetView, frame: PvFrame, windows: [PvWindow], reference: CGRect, name: String) throws {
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
        let original = try require(manifest["cellMap"] as? [Int], "缺少物理格映射")
        let transitions = try require(manifest["transitions"] as? [[String: Any]], "缺少过渡定义")
        var wrong = original
        wrong.swapAt(95, 96)
        var swapped = original
        swapped.swapAt(231, 238)
        var errors: [(String, Any)] = [
            ("schema", 1), ("version", "0.4.1"), ("rows", 28), ("cellMap", Array(original.dropLast())),
            ("cellMap", wrong), ("cellMap", swapped), ("cellMap", [232] + original.dropFirst()),
            ("cellMap", [-1] + original.dropFirst()), ("cellMap", NSNull()),
            ("transitions", NSNull()), ("transitions", Array(transitions.reversed()))
        ]
        for key in ["id", "start", "count", "fps"] {
            for i in transitions.indices {
                var changed = transitions
                changed[i][key] = key == "id" ? "未知" : 0
                errors.append(("transitions", changed))
            }
        }
        for (key, value) in errors {
            var broken = manifest
            broken[key] = value
            let json = try JSONSerialization.data(withJSONObject: broken)
            try json.write(to: temp.appendingPathComponent("manifest.json"))
            do {
                _ = try Artwork(directory: temp)
                throw PetError.test("未拒绝错误图集字段 \(key)")
            } catch PetError.invalidArt {}
        }
        facts["invalid_manifests_rejected"] = errors.count
    }

    func testSprites() throws {
        var frame = PvFrame()
        frame.next_ms = 42
        for action in 0...27 {
            frame.action = UInt32(action)
            for tile in 0...239 {
                frame.tile = UInt32(tile)
                let valid = (1...26).contains(action) &&
                    (Artwork.clips[action - 1].tiles.contains(tile) || (223...238).contains(tile))
                try expect(Artwork.tile(for: frame) == (valid ? tile : nil), "动作 \(action) 错误地接受或拒绝了格 \(tile)")
            }
        }
        frame.action = 15
        frame.tile = 223
        frame.reduced = 1
        try expect(Artwork.tile(for: frame) == nil, "减弱动效仍显示了过渡格")
        frame.reduced = 0
        frame.next_ms = 0
        try expect(Artwork.tile(for: frame) == nil, "停在了过渡格")
        try expect(art.sprite(tile: 239, pixels: 96) == nil && art.sprite(tile: -1, pixels: 96) == nil &&
                   pv_physical_tile(239) == .max, "越界逻辑格未被拒绝")
        try expect(art.sprite(tile: 222, pixels: 513) == nil, "异常缩放越过位图尺寸上限")
        let physical = Set((0..<Artwork.tileCount).map { pv_physical_tile(UInt32($0)) })
        try expect(physical == Set(0..<232) && pv_physical_tile(95) == 94 &&
                   (223...238).map { pv_physical_tile($0) } == Array(216...231), "图集映射缺格或错位")
        for tile in [46, 150, 162, 174, 186, 198, 210] {
            let first = tile == 46 ? 0 : 95
            let sprite = try require(art.sprite(tile: first, pixels: 192), "缺少复用格")
            try expect(art.sprite(tile: tile, pixels: 192) === sprite, "收势 \(tile) 没有复用原图和命中数据")
        }
        let sheet = try bitmap(CGSize(width: Artwork.clips.count * 118, height: 240))
        let graphics = try require(NSGraphicsContext(bitmapImageRep: sheet), "无法绘制动作预览")
        let cg = graphics.cgContext
        var checked = Set<Int>()
        for (row, size) in [96, 104].enumerated() {
            let originY = row == 0 ? 120 : 0
            cg.setFillColor(NSColor(hex: row == 0 ? 0xFFFCF6 : 0x282037).cgColor)
            cg.fill(CGRect(x: 0, y: originY, width: Artwork.clips.count * 118, height: 120))
            for scale in [1, 2] {
                for tile in 0..<Artwork.tileCount {
                    let sprite = try require(art.sprite(tile: tile, pixels: size * scale), "缺少图块 \(tile)")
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
            for (index, clip) in Artwork.clips.enumerated() {
                let sprite = try require(art.sprite(tile: clip.tiles.lowerBound, pixels: size * 2), "动作预览帧缺失")
                cg.draw(sprite.image, in: CGRect(x: index * 118 + (118 - size) / 2, y: originY + 8,
                                                 width: size, height: size))
            }
        }
        try write(sheet, "actions")
        let actions = checked.subtracting(Artwork.transitionTiles)
        let transitions = checked.intersection(Artwork.transitionTiles)
        try expect(actions == Set(0..<223) && transitions == Set(223...238), "图集动作格或过渡格缺失")
        facts["atlas_frames"] = actions.count
        facts["transition_tiles"] = transitions.count
        facts["physical_tiles"] = physical.count
        facts["sizes_pt"] = [96, 104]
        facts["render_scales"] = [1, 2]
    }

    /// A guard window above both test panels bounds the hit query. All three are
    /// below the desktop itself. No events are injected, no display is captured
    /// and no other application's window list is consulted.
    func testNativeHit() throws {
        let low = Int(CGWindowLevelForKey(.minimumWindow))
        let desktop = Int(CGWindowLevelForKey(.desktopWindow))
        let area = try require(NSScreen.screens.first?.visibleFrame, "需要 macOS 图形会话")
        // macOS can scale the desktop plane about its center during a Space
        // transition. Keep fixtures near that center, away from the scaled
        // edges, and separate concurrent runs into small non-overlapping slots.
        let slot = Int(ProcessInfo.processInfo.processIdentifier)
        // 保留最下面三层给旧版探针和自测事件面板。并发任务即使落在同一位置，
        // 也分开上下对照窗之间的查询区间，避免另一套夹具被误算成穿透目标。
        let groups = (desktop - low - 4) / 3
        try expect(groups > 0, "没有可用的隐藏测试层级")
        let bottom = low + 4 + 3 * ((slot / 9) % groups)
        let dx = area.width >= 410 ? (slot % 3 - 1) * 136 : 0
        let dy = area.height >= 410 ? ((slot / 3) % 3 - 1) * 136 : 0
        let rect = CGRect(x: area.midX.rounded() - 48 + CGFloat(dx),
                          y: area.midY.rounded() - 48 + CGFloat(dy),
                          width: 96, height: 96)
        let pet = PetView()
        let upper = PetPanel(view: pet)
        let lower = PetPanel(view: NSView(frame: pet.bounds))
        let guardWindow = PetPanel(view: NSView(frame: pet.bounds))
        let windows = [lower, upper, guardWindow]
        defer { for window in windows { window.orderOut(nil); window.close() } }
        for (index, window) in windows.enumerated() {
            window.level = NSWindow.Level(bottom + index)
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
                throw PetError.test("WindowServer 未能建立自有测试层，尚未开始透明命中检测")
            }
            RunLoop.current.run(until: Date(timeIntervalSinceNow: 0.02))
        }
        facts["windowserver_control_samples"] = points.count
        let scale = upper.backingScaleFactor
        var transparent = 0
        var opaque = 0
        let poses = ([0, 46, 95, 114, 150, 156, 193] + Artwork.transitionTiles).flatMap { [($0, false), ($0, true)] }
        for (tile, left) in poses {
            let sprite = try require(art.sprite(tile: tile, pixels: Int(96 * scale)), "命中检测图块缺失")
            pet.display(sprite: sprite, tile: UInt32(tile), left: left)
            upper.display()
            if !upper.isVisible { upper.orderFrontRegardless() }
            CATransaction.flush()
            RunLoop.current.run(until: Date(timeIntervalSinceNow: 0.16))
            for (i, pair) in samples.enumerated() {
                for (index, sample) in pair.enumerated() {
                    let body = index == 1
                    let lowPose = (223...226).contains(tile) || (231...234).contains(tile)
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
        // Compare the actual view hit test against the rendered alpha, including
        // all the cropped edge poses, interior gaps and their mirrored versions.
        var compared = 0
        for size in [96, 104] {
            upper.setContentSize(CGSize(width: size, height: size))
            for scale in [1, 2] {
                let side = size * scale
                for tile in 0..<Artwork.tileCount {
                    let sprite = try require(art.sprite(tile: tile, pixels: side), "图块缺失")
                    for left in [false, true] {
                        try autoreleasepool {
                            pet.display(sprite: sprite, tile: UInt32(tile), left: left)
                            let image = try capture(pet, scale: scale)
                            let bytes = try require(image.bitmapData, "逐像素绘制数据缺失")
                            var mismatch = 0
                            for row in 0..<side {
                                for x in 0..<side {
                                    let point = CGPoint(x: (CGFloat(x) + 0.5) / CGFloat(scale),
                                                        y: CGFloat(size) - (CGFloat(row) + 0.5) / CGFloat(scale))
                                    let drawn = bytes[row * image.bytesPerRow + x * 4 + 3] != 0
                                    if drawn != (pet.hitTest(point) === pet) { mismatch += 1 }
                                    if Artwork.transitionTiles.contains(tile) &&
                                        pet.touch(at: point) != (drawn ? .pat : nil) { mismatch += 1 }
                                    compared += 1
                                }
                            }
                            try expect(mismatch == 0, "\(size) 点 \(scale)x 图块 \(tile) 绘制和命中不一致，共 \(mismatch) 个像素")
                        }
                    }
                }
            }
        }
        facts["compared_alpha_pixels"] = compared
    }
}
