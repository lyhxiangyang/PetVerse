import AppKit

extension SelfTest {
    /// Compare the actual RGBA rows, independent of PNG metadata or padding.
    func chainPixels(_ image: NSBitmapImageRep) throws -> Data {
        let start = try require(image.bitmapData, "没有实绘像素")
        let width = image.pixelsWide * 4
        try expect(image.bitsPerPixel == 32 && image.bytesPerRow >= width && image.hasAlpha, "实绘像素格式错误")
        var pixels = Data(capacity: width * image.pixelsHigh)
        for y in 0..<image.pixelsHigh {
            pixels.append(start.advanced(by: image.bytesPerRow * y), count: width)
        }
        return pixels
    }

    /// Check the composited 2x RGBA samples independently of the layer.
    private func localizedMark(_ original: Data, _ marked: Data, side: Int, center: CGPoint) -> Bool {
        guard original.count == side * side * 4, marked.count == original.count else { return false }
        return original.withUnsafeBytes { (a: UnsafeRawBufferPointer) in
            marked.withUnsafeBytes { (b: UnsafeRawBufferPointer) in
                var solid = 0
                for index in 0..<(side * side) {
                    let offset = index * 4
                    let raw = a.loadUnaligned(fromByteOffset: offset, as: UInt32.self)
                    if raw == b.loadUnaligned(fromByteOffset: offset, as: UInt32.self) { continue }
                    let x = (CGFloat(index % side) + 0.5) / 2
                    let y = (CGFloat(side - index / side) - 0.5) / 2
                    if abs(x - center.x) > 10 || abs(y - center.y) > 10 { return false }
                    if a[offset+3] >= 8 && b[offset+3] >= 8 { solid += 1 }
                }
                return solid > 80
            }
        }
    }

    /// Compare the two actual AppKit layers. Compositing is only for evidence,
    /// never for the backing store of the mouse-receiving window.
    func chainImage(_ app: DesktopController, at point: CGPoint) throws -> NSBitmapImageRep {
        let hint = try require(app.chain.hint, "缺少提示画层")
        let base = try capturePose(app)
        let overlay = try capture(hint)
        let layer = try require(overlay.bitmapData, "没有实绘提示像素")
        let body = try require(base.bitmapData, "没有实绘宠物像素")
        let p = hint.centerPoint
        let other = app.pet.convert(app.panel.convertPoint(fromScreen: app.desktop.flip(point)), from: nil)
        try expect(hint.bounds == app.pet.bounds && hint.hitTest(p) == nil &&
                   hypot(p.x-other.x, p.y-other.y) < 0.001 && app.pet.hitTest(p) === app.pet &&
                   base.pixelsWide == overlay.pixelsWide && base.hasAlpha && overlay.hasAlpha,
                   "提示中心有偏移、扩大了命中或主体不可触")
        let n = base.pixelsWide
        var painted = 0, solid = 0
        for row in 0..<n {
            for x in 0..<n {
                let alpha = layer[row * overlay.bytesPerRow + 4*x + 3]
                if alpha == 0 { continue }
                let dot = CGPoint(x: (CGFloat(x) + 0.5)/2, y: (CGFloat(n-row) - 0.5)/2)
                try expect(abs(dot.x-p.x) <= 10 && abs(dot.y-p.y) <= 10 && hint.hitTest(dot) == nil,
                           "提示越过 20 点外框或抢了输入")
                painted += 1
                if body[row * base.bytesPerRow + 4*x + 3] >= 8 { solid += 1 }
            }
        }
        try expect(painted > 140 && solid > 90, "提示太淡或未贴在实体上")
        let result = try bitmap(base.size)
        let context = try require(NSGraphicsContext(bitmapImageRep: result), "无法建立实绘合成上下文")
        let rect = CGRect(origin: .zero, size: base.size)
        context.cgContext.draw(try require(base.cgImage, "无法读取主体"), in: rect)
        let original = try chainPixels(result)
        context.cgContext.draw(try require(overlay.cgImage, "无法读取提示"), in: rect)
        let marked = try chainPixels(result)
        var outside = marked
        outside[3] ^= 255
        try expect(localizedMark(original, marked, side: n, center: p) &&
                   !localizedMark(original, original, side: n, center: p) &&
                   !localizedMark(original, outside, side: n, center: p),
                   "合成提示缺失或越界，或没有检出空提示与角上多点的反例")
        let after = try capturePose(app)
        let data = try require(after.bitmapData, "没有提示后的主体像素")
        try expect(after.bytesPerRow == base.bytesPerRow && memcmp(body, data, n * base.bytesPerRow) == 0,
                   "点透层改写了主体")
        return result
    }

    func chainContrast(_ reps: [NSBitmapImageRep], _ key: String, directory: String = "chain-details") throws {
        guard let first = reps.first else { throw PetError.test("缺少动作对照图") }
        let side = first.size.width
        let sheet = try bitmap(CGSize(width: side * CGFloat(reps.count), height: side * 2))
        let context = try require(NSGraphicsContext(bitmapImageRep: sheet), "无法绘制接龙对照图").cgContext
        for (index, color) in [0x2A2538, 0xFFF9E9].enumerated() {
            context.setFillColor(NSColor(hex: color).cgColor)
            let y = CGFloat(index) * side
            context.fill(CGRect(x: 0, y: y, width: sheet.size.width, height: side))
            for (column, rep) in reps.enumerated() {
                context.draw(try require(rep.cgImage, "缺少对照图实绘"), in:
                    CGRect(x: CGFloat(column)*side, y: y, width: side, height: side))
            }
        }
        try write(sheet, directory + "/" + key)
    }
}

extension SelfTest.ChainRun {
    func round(_ rule: SelfTest.Route, reduced: Bool) throws -> [NSBitmapImageRep] {
        if reduced { app.trigger(.reduceMotion); app.trigger(.pause) }
        try ready()
        let start = try show(rule)
        let hint = try suite.chainImage(app, at: point(rule.at))
        let path = "chain/\(role == .starmoon ? "star" : "qingya")-\(rule.name)"
        if record && !reduced { try suite.write(hint, path + "-hint") }
        let clear = CGPoint(x: 2, y: 2)
        let deadline = app.chain.deadline
        try mouse(.leftMouseDown, clear)
        try mouse(.leftMouseUp, clear)
        try check(!app.gesture.isDown && app.gesture.deadline == nil && state?.token == start.token,
                  "透明点产生票或撤下提示")
        if reduced {
            try check(frame.reduced == 1 && frame.paused == 1 && frame.next_ms == 6000 &&
                      app.nextWake == 6 && !app.ticking, "静态提示产生逐帧唤醒")
        }
        try mouse(.mouseMoved, rule.at)
        try advance(250)
        app.render(keepClock: true)
        try check(app.handVisible && app.hoverPoint == nil && state?.token == start.token &&
                  !frame.has(PV_FLAG_HOVER_GREETING | PV_FLAG_HOVER_PENDING | PV_FLAG_INVITING) &&
                  app.chain.deadline == deadline && state?.left_ms == 5750, "悬停抢先回应或重设了接龙期限")
        let target = role == .starmoon && hz60 ? CGPoint(x: 162.5, y: 221.5) : rule.at
        let ticket = try press(target)
        try check(state?.phase == 0 && app.chain.pressing == ticket && !app.chain.visible,
                  "抬起后仍亮标或没有等系统双击")
        try confirm(ticket)
        try check(frame.event == rule.event && frame.facing_left == (left ? 1 : 0) &&
                  frame.zone_set == 0 && !frame.has(PV_FLAG_TRANSITION), "收尾事件、方向或触区错误")
        let duration = rule.times.reduce(0, +)
        var key: NSBitmapImageRep?
        if reduced {
            // The ordinary reduced Show path can still cap its sleep at
            // 250 ms. A chain must not add the individual beat deadlines.
            try check(frame.tile == rule.still && [250, duration].contains(Int(frame.next_ms)), "减弱代表格或唤醒错误")
            key = try suite.capturePose(app)
            let end = time + duration
            while time < end - 1 {
                let remaining = end - time
                try check(frame.tile == rule.still && [min(250, remaining), remaining].contains(Int(frame.next_ms)),
                          "静态收尾新增了逐帧唤醒")
                try advance(min(Int(frame.next_ms), remaining - 1))
            }
            try check(frame.tile == rule.still && frame.next_ms == 1, "减弱收尾被剪短或出现动画")
            try advance(1)
        } else {
            var first: Data?
            for (i, tile) in rule.beats.enumerated() {
                try check(frame.event == rule.event && frame.tile == tile && Int(frame.next_ms) == rule.times[i] &&
                          frame.zone_set == 0 && !app.chain.visible, "收尾第 \(i+1) 拍错误")
                let rep = try suite.capturePose(app)
                let bytes = try suite.chainPixels(rep)
                if i == 0 { first = bytes }
                if i == 1 { try check(first != bytes, "前两拍实绘相同") }
                if tile == rule.still { key = rep }
                try advance(rule.times[i])
            }
        }
        try check(frame.idle && !app.chain.visible && state?.phase == 0 && (!reduced || app.nextWake == nil),
                  "结尾启动第三段或没有恢复停表")
        let end = try suite.require(key, "未画出收尾关键格")
        if record && reduced { try suite.write(end, path + "-end") }
        try privacy()
        return [hint, end]
    }
}
