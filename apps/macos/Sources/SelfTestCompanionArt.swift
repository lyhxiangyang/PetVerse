import AppKit

extension SelfTest.CompanionRun {
    /// Re-materialize the same live pose at each backing resolution. Do
    /// not resample the installed bitmap, infer a tile or change direction.
    func picture(_ label: String, primary: Bool = false) throws {
        let current = frame, cue = app.pet.cue
        try check(app.pet.displayed.input_stamp == current.input_stamp && app.pet.tile == current.tile &&
                  app.pet.facingLeft == left && !current.has(PV_FLAG_TRANSITION) &&
                  app.pet.paintedCue == cue && (cue != nil) == primary && !app.pet.pressed,
                  "不能导出与到场帧不同的图 \(label)")
        if let cue { suite.companionSamples.append(.init(art: app.art, frame: current, cue: cue)) }
        for scale in [1, 2] {
            try autoreleasepool {
                let side = size * scale
                let sprite = try suite.require(app.art.sprite(physical: current.physical, pixels: side), "缺少对应倍率的原格")
                let body = PetView()
                let panel = PetPanel(view: body)
                defer { panel.close() }
                panel.setContentSize(CGSize(width: size, height: size))
                body.display(sprite: sprite, frame: current)
                try check(body.bounds.size == current.rect.size && body.subviews.isEmpty && !panel.canBecomeKey &&
                          !panel.isVisible && !panel.ignoresMouseEvents && body.hitTest(CGPoint(x: 1, y: 1)) == nil,
                          "被动层新增了命中目标或窗体")
                @MainActor func draw() throws -> NSBitmapImageRep {
                    let rep = try suite.bitmap(body.bounds.size, scale: scale)
                    let c = try suite.require(NSGraphicsContext(bitmapImageRep: rep), "图像上下文失败")
                    NSGraphicsContext.saveGraphicsState()
                    defer { NSGraphicsContext.restoreGraphicsState() }
                    NSGraphicsContext.current = c
                    let factor = CGFloat(scale) / c.cgContext.ctm.a
                    c.cgContext.scaleBy(x: factor, y: factor)
                    body.draw(body.bounds)
                    return rep
                }

                let plain = try draw()
                body.cue = cue
                let image = try draw()
                let p = try suite.require(plain.bitmapData, "原画无字节")
                let q = try suite.require(image.bitmapData, "自绘无字节")
                try check(body.paintedCue == cue && image.pixelsWide == side && image.pixelsHigh == side &&
                          image.hasAlpha && image.samplesPerPixel == 4 && !image.isPlanar, "实绘格式异常")
                let x = Double(side)*(left ? 0.45 : 0.55), y = Double(side)*0.72
                var ink = 0, visible = 0, maxRadius: Double = 0
                for row in 0..<side {
                    for col in 0..<side {
                        let i = row*image.bytesPerRow + 4*col
                        let alpha = sprite.alpha(column: left ? side-1-col : col, row: row)
                        guard p[i+3] == alpha && q[i+3] == alpha else {
                            throw PetError.test("主体透明度或倍率发生变化 \(col),\(row) \(alpha) \(p[i+3]) \(q[i+3])")
                        }
                        if alpha >= 8 { visible += 1 }
                        if p[i] != q[i] || p[i+1] != q[i+1] || p[i+2] != q[i+2] {
                            let radius = hypot(Double(col)+0.5-x, Double(row)+0.5-y) / Double(scale)
                            let local = CGPoint(x: (CGFloat(col)+0.5)/CGFloat(scale),
                                                y: (CGFloat(side-row)-0.5)/CGFloat(scale))
                            guard radius <= 10, alpha >= 8, body.hitTest(local) === body else {
                                throw PetError.test("提示超出承托或阻挡手势 \(label) \(radius)")
                            }
                            ink += 1
                            maxRadius = max(maxRadius, radius)
                        }
                    }
                }
                try check(visible > side*side/32 && visible < side*side*9/10 &&
                          (primary ? ink > 20*scale*scale : ink == 0), "实绘缺主体或提示 \(label) \(ink)")
                let key = "\(name)-\(label)-\(direction)"
                let path = primary && size == 104 && scale == 2 ? "companion/\(key)" :
                    "companion-extra/\(key)-\(size)pt-\(scale)x"
                try suite.write(image, path)
                var record: [String: Any] = [
                    "file": path + ".png", "size": size, "scale": scale, "pixels": side, "pack": name,
                    "seed": seed, "width": width, "facing_left": current.facing_left, "event": current.event,
                    "physical": current.physical, "tile": current.tile, "phase": phase, "count": state.count,
                    "ledge": ledge.phase, "arrival_ms": arrival, "stage_ms": stageStart, "at_ms": ms,
                    "left_ms": state.left_ms, "ink_pixels": ink, "max_radius": maxRadius, "inputs": trace
                ]
                if primary {
                    // Compose the owned, unmodified RGBA draw on two swatches.
                    let lightDark = try suite.bitmap(CGSize(width: size*2, height: size), scale: scale)
                    let c = try suite.require(NSGraphicsContext(bitmapImageRep: lightDark), "底色上下文缺失")
                    let cg = c.cgContext, cgImage = try suite.require(image.cgImage, "实绘底片缺失")
                    let factor = CGFloat(scale) / cg.ctm.a
                    cg.scaleBy(x: factor, y: factor)
                    for (n, color) in [0xFFF9EF, 0x20202C].enumerated() {
                        let box = CGRect(x: n*size, y: 0, width: size, height: size)
                        cg.setFillColor(NSColor(hex: color).cgColor)
                        cg.fill(box)
                        cg.draw(cgImage, in: box)
                    }
                    let pair = "companion-extra/\(key)-\(size)pt-\(scale)x-backgrounds"
                    try suite.write(lightDark, pair)
                    record["backgrounds"] = pair + ".png"
                }
                pictures.append(record)
            }
        }
    }
}

extension SelfTest.CompanionRun {
    func guide() throws {
        let direct = "碰泡泡帮它托起。看它敲完，轻点一下，再在亮圈里敲三下。"
        let cross = "指向邻窗后，它有时会自己跳过去。起跳前摸摸它，它就会留下。半空中也能拖住它。"
        let first = direct + cross
        try check(engine.speech.help.hasPrefix(first) && app.pet.accessibilityHelp() == engine.speech.help &&
                  engine.speech.help.contains("吹泡泡…") && engine.speech.help.contains("向右跳"),
                  "直接玩法、读屏顺序或原菜单说明不完整")
        for width in [308, 636] {
            let card = ProfileCard(mode: .help, name: "", art: app.art, speech: engine.speech,
                                   compact: width == 308, availableWidth: CGFloat(width))
            let panel = ActionPanel(view: card, title: "手势帮助", movable: false)
            defer { panel.close() }
            let scroll = try suite.require(card.guide, "缺少手势帮助")
            let page = try suite.require(scroll.documentView, "缺少手势正文")
            let body = try suite.require(page.subviews.compactMap { $0 as? NSTextField }.first, "缺少手势文本")
            let text = body.stringValue
            try check(text.replacingOccurrences(of: "\n", with: "").hasPrefix(first) &&
                      scroll.documentVisibleRect.minY == 0 && card.bounds.width == CGFloat(width), "首段顺序错误")
            let end = try suite.require(text.range(of: "半空中也能拖住它。")?.upperBound, "缺少接住说明")
            let top = NSTextField(wrappingLabelWithString: "")
            top.attributedStringValue = body.attributedStringValue.attributedSubstring(from: NSRange(text.startIndex..<end, in: text))
            top.preferredMaxLayoutWidth = body.preferredMaxLayoutWidth
            try check(top.intrinsicContentSize.height + 3 <= scroll.documentVisibleRect.height &&
                      body.intrinsicContentSize.height <= body.frame.height && !panel.isVisible, "直接玩法在首屏被截断")
            try suite.export(card, "companion-extra/\(name)-guide-\(width)", scale: 1)
            print("help \(name) width=\(width) direct=\(top.intrinsicContentSize.height) viewport=\(scroll.documentVisibleRect.height) accessibility=first")
        }
    }
}
