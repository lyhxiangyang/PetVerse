import AppKit

extension SelfTest {
    func testBubbles(in temp: URL) throws {
        for dir in ["lines", "compact", "compact-right", "dark", "forms"] {
            try FileManager.default.createDirectory(at: output.appendingPathComponent("bubbles/" + dir),
                                                    withIntermediateDirectories: true)
        }
        try testGuideNavigation()
        let keys = ["greet", "affection", "joke"]
        var welcome: UInt32 = 0, replies: [[UInt32]] = []
        var fonts: [String: String] = [:]
        var stable = true, fits = true
        var silhouettes = Set<Data>()
        for edge in [nil, CGFloat(0), CGFloat(224)] {
            let compact = edge != nil
            let clock = Clock()
            let file = try seededFile(in: temp, seed: 4)
            let app = try lifeHost(clock, storage: .file(file))
            defer { app.stop() }
            let name = compact ? "喜欢躺在月亮上数星星的云朵小队长和它的棉花糖尾巴" : art.pack.text(PV_TEXT_DEFAULT_NAME)
            try expect(app.engine.save(name: name, renaming: true), "气泡测试改名失败")
            clock.unixMS += 7 * 86_400_000
            if let edge {
                let area = CGRect(x: 0, y: 0, width: 320, height: 520)
                app.updateDisplays(Desktop(top: 520, displays: [.init(id: 1, frame: area, usable: area)]))
                app.engine.drag(to: CGPoint(x: edge, y: 0))
                app.engine.release(velocity: .zero)
                app.render()
            }
            app.showInteraction()
            let view = try require(app.interaction?.view, "气泡预览没有打开")
            let frames = view.choices.map(\.frame)
            try expect(view.above != compact && frames.count == 3, "气泡方向或按钮数错误")
            let labels = view.subviews.compactMap { $0 as? NSTextField }
            let nickname = try require(labels.first { $0.stringValue == name }, "没有昵称")
            let font = try require(nickname.font, "昵称没有字体")
            let measured = ceil((name as NSString).size(withAttributes: [.font: font]).width)
            try expect(nickname.toolTip == name && nickname.lineBreakMode == .byTruncatingTail &&
                       (compact ? name.count == 24 && measured > nickname.frame.width :
                        nickname.frame.width >= measured+4 && nickname.frame.width >= nickname.intrinsicContentSize.width),
                       "短昵称没有足宽显示，或最长昵称失去省略")
            if let panel = app.interaction?.panel {
                try expect(abs(panel.frame.minX + view.tailX - app.panel.frame.midX) <= 1, "尾尖没有对准星月")
            }
            var seen = Set<BubbleStyle>()
            func record(_ key: String) throws {
                let style = view.line.style
                stable = stable && frames == view.choices.map(\.frame)
                let status = view.statusLabel
                fits = fits && view.speech.contentFits && status.intrinsicContentSize.width <= status.frame.width &&
                    status.intrinsicContentSize.height <= status.frame.height &&
                    view.speech.lineText.replacingOccurrences(of: "\n", with: "") == view.message
                for part in view.speech.lineText.split(separator: "\n") {
                    let first = try require(part.first, "空白行")
                    try expect(part.count > 1 && !"，。！？；：、…".contains(first), "断行后出现孤字或行首标点")
                }
                try expect(view.choices.allSatisfy { !$0.hovered } && app.interaction?.panel.isVisible == false,
                           "实绘时不应有悬停或可见面板")
                if !compact {
                    try export(view, "bubbles/lines/" + key)
                }
                if seen.insert(style).inserted {
                    try validateArt(view)
                    if let edge {
                        try export(view, "bubbles/" + (edge == 0 ? "compact/" : "compact-right/") + style.rawValue, scale: 1)
                    } else {
                        fonts[style.rawValue] = view.speech.fontName
                        try export(view, "bubbles/" + style.rawValue)
                        let dark = try capture(view, dark: true)
                        try darkBackdrop(dark, name: "bubbles/dark/" + style.rawValue)
                        var mask = Data()
                        for y in stride(from: 0, to: dark.pixelsHigh, by: 10) {
                            for x in stride(from: 0, to: dark.pixelsWide, by: 10) {
                                mask.append((dark.colorAt(x:x, y:y)?.alphaComponent ?? 0) >= 0.5 ? 1 : 0)
                            }
                        }
                        try expect(mask.contains(0) && silhouettes.insert(mask).inserted, "矩形底框或重复气泡剪影")
                    }
                }
            }
            if !compact {
                welcome = view.line.style.code
                // The first real click below must still select the first entry.
                let before = app.engine.frame
                var byte: CChar = 0
                var style = UInt32.max
                let count = pv_reply_ex(app.engine.handle, app.engine.epoch, ReplyKind.greet.rawValue, &byte, 1, &style)
                try expect(pv_speech_text(nil, PV_SPEECH_WELCOME, 0, &byte, 1, &style) == 0 && count == 0 && style == UInt32.max &&
                           app.engine.step(0) && !app.engine.frame.poseChanged(since: before),
                           "无效包或容量不足的回复改变了样式或动作")
            }
            try record("welcome")
            for (category, button) in view.choices.enumerated() {
                var ids: [UInt32] = []
                for i in 1...4 {
                    if i == 1 { button.performClick(nil) } else { try sendButtonAction(button) }
                    try expect(view.choices.filter(\.chosen) == [button], "选中状态没有保留")
                    ids.append(view.line.style.code)
                    try record("\(keys[category])-\(i)")
                }
                if !compact { replies.append(ids) }
            }
            try expect(seen == Set(BubbleStyle.allCases), "六种气泡未全部出现")
            if !compact { try checkLongSpeech(view) }
            app.closeInteraction()
        }
        try expect(welcome == PV_BUBBLE_CLOUD && replies == [[1,6,5,3], [2,6,4,2], [5,4,5,3]], "实显样式与框架不符")
        try expect(stable && fits, "回复时按键位移或正文截断")
        facts["bubbles"] = ["welcome": welcome, "replies": replies, "buttons_stable": stable, "long_text_fits": fits,
                            "theme_fonts": fonts] as [String: Any]
    }

    private func validateArt(_ view: InteractionView) throws {
        let scale = view.bounds.width / InteractionView.panelSize.width
        let art = BubbleArt(style: view.line.style, above: view.above, tip: view.tailX / scale, contrast: false)
        let shape = art.silhouette()
        func local(_ point: CGPoint) -> CGPoint {
            CGPoint(x: point.x / scale, y: point.y - (view.above ? 0 : 26))
        }
        for button in view.choices + [view.dismissButton] {
            let box = button.frame
            for point in [CGPoint(x:box.minX+3,y:box.midY), CGPoint(x:box.maxX-3,y:box.midY),
                          CGPoint(x:box.midX,y:box.minY+3), CGPoint(x:box.midX,y:box.maxY-3)] {
                try expect(shape.contains(local(point)), "按键超出气泡轮廓")
            }
        }
        if view.line.style == .burst {
            let close = view.dismissButton.frame
            let rect = CGRect(origin: local(close.origin), size: CGSize(width:close.width/scale, height:close.height))
            let bolt = BubbleArt.lightning(1)
            try expect(!rect.insetBy(dx:-2, dy:-2).intersects(bolt.bounds), "右闪电穿过关闭按钮")
        }
        if !view.above && (view.line.style == .burst || view.line.style == .ears) {
            let seam = CGPoint(x: art.tip < 210 ? 78 : 342, y: 6)
            try expect(!shape.contains(seam), "倒置尾巴挤占猫耳或闪电的留白")
        }
    }

    func darkBackdrop(_ image: NSBitmapImageRep, name: String) throws {
        let output = try bitmap(image.size)
        let context = try require(NSGraphicsContext(bitmapImageRep: output), "无法绘制暗背景").cgContext
        let rect = CGRect(origin: .zero, size: image.size)
        context.setFillColor(NSColor(hex:0x161432).cgColor)
        context.fill(rect)
        context.draw(try require(image.cgImage, "缺少气泡图像"), in: rect)
        try write(output, name)
    }

    private func checkLongSpeech(_ view: InteractionView) throws {
        let copy = String(repeating: "一颗小星星在问好。", count: 17)
        let long = Dialogue(text: copy, style: .note)
        view.speech.present(long, area: CGRect(x: 50, y: 87, width: 320, height: 70), contrast: true)
        let article = try require(view.speech.documentView as? NSTextField, "缺少长文本")
        try expect(!view.speech.contentFits && view.speech.hasVerticalScroller &&
                   article.stringValue == copy && article.bounds.height > view.speech.contentSize.height &&
                   article.visibleRect.contains(CGPoint(x: 1, y: article.isFlipped ? 1 : article.bounds.height-1)),
                   "超长台词没有从首行开始或不能滚动")
        let panel = try require(view.window, "长对话没有窗口")
        try pageKey(119, in: panel)
        try expect(article.visibleRect.contains(CGPoint(x: 1, y: article.isFlipped ? article.bounds.height-1 : 1)),
                   "超长台词无法看到末行")
    }
}
