import AppKit

extension SelfTest {
    func checkProactiveView(_ view: ProactiveView) throws {
        let line = view.line
        let text = try require(view.speech.documentView as? NSTextField, "气泡正文缺少可访问节点")
        try expect(view.speech.contentFits && view.speech.pointSize >= 15 &&
                   view.speech.lineText.replacingOccurrences(of: "\n", with: "") == line.text &&
                   text.accessibilityValue() == line.text &&
                   text.frame.height <= view.speech.contentSize.height && !view.speech.hasVerticalScroller,
                   "正文不完整或过小 \(line.id) \(view.speech.pointSize) \(view.speech.lineText) AX=\(text.accessibilityValue() ?? "nil") h=\(text.frame.height) vs \(view.speech.contentSize.height)")
        let rows = view.speech.lineText.split(separator: "\n")
        try expect(rows.count <= 2 && rows.allSatisfy { $0.count > 1 && !"，。！？、…".contains($0.first!) },
                   "孤字或不当断句 \(line.id) \(rows)")
        try expect(view.choices.map(\.title) == line.options && (view.nextButton != nil) == view.manual,
                   "气泡选项与包不一致")
        for (i, part) in view.subviews.enumerated() {
            try expect(view.bounds.contains(part.frame) &&
                       view.subviews.dropFirst(i + 1).allSatisfy { $0.frame.intersection(part.frame).isEmpty },
                       "气泡子控件重叠或越界 \(line.id) \(part.frame)")
        }
        let sx = view.bounds.width / 420, sy = view.bounds.height / 256
        let art = BubbleArt(style: line.style, above: view.placement.above,
                            tip: view.placement.tailX / sx, contrast: false)
        let shape = art.silhouette()
        for key in view.buttons {
            let b = key.frame
            try expect(key.accessibilityLabel() == key.title &&
                       view.hitTest(view.convert(CGPoint(x:b.midX, y:b.midY), to:view.superview)) === key,
                       "气泡按钮无标题或无法点按 \(line.id) \(key.title)")
            let box = CGRect(x:b.minX/sx, y:b.minY/sy - (view.placement.above ? 0 : 26),
                             width:b.width/sx, height:b.height/sy)
            for p in [CGPoint(x:box.minX+3,y:box.midY), CGPoint(x:box.maxX-3,y:box.midY),
                      CGPoint(x:box.midX,y:box.minY+3), CGPoint(x:box.midX,y:box.maxY-3)] {
                try expect(shape.contains(p), "按钮超出轮廓 \(line.id) \(key.title) \(p)")
            }
            if line.style == .burst {
                try expect(!box.intersects(BubbleArt.lightning(1).bounds), "闪电与按钮相撞")
            }
        }
    }

    func proactiveArt(_ engine: Engine, report: inout [String: Any]) throws {
        for dir in ["lines", "compact", "dark", "scales"] {
            try FileManager.default.createDirectory(at: output.appendingPathComponent("proactive/" + dir),
                                                    withIntermediateDirectories: true)
        }
        let screen = base.displays[0].usable
        let normal = CGRect(x: screen.midX-48, y: screen.minY, width:96, height:96)
        let narrow = CGRect(x:-292, y:-340, width:292, height:560)
        func draw(_ line: ProactiveLine, pet: CGRect, area: CGRect, path: String?, dark: Bool = false,
                  scale: Int = 2) throws -> ProactiveView {
            let view = try require(ProactiveView(line: line, manual: false, pet: pet, in: area, contrast: dark),
                                   "无有效气泡布局 \(line.id) \(line.text) \(area)")
            let window = ProactivePanel(manual: false, view: view)
            defer { window.close() }
            window.setFrame(view.placement.rect, display: false)
            try expect(!window.isVisible && !window.canBecomeKey && !window.canBecomeMain &&
                       area.contains(window.frame) && !window.frame.intersects(pet) &&
                       abs(window.frame.minX + view.placement.tailX - pet.midX) <= 1, "面板位置或焦点异常")
            try checkProactiveView(view)
            if let path {
                if dark { try darkBackdrop(capture(view, dark: true, scale: scale), name: "proactive/" + path) }
                else { try export(view, "proactive/" + path, scale: scale) }
                try expect(view.drawn, "气泡未实绘")
            }
            return view
        }
        var geometry = [String: [String: Any]]()
        func record(_ line: ProactiveLine, key: String) throws {
            let view = try draw(line, pet:normal, area:screen, path:"lines/" + key)
            func rect(_ box: CGRect) -> [CGFloat] { [box.minX, box.minY, box.width, box.height] }
            var layout: [String: Any] = ["width": view.bounds.width, "height": view.bounds.height,
                                         "close": rect(view.closeButton.frame)]
            if view.choices.count == 2 {
                layout["accept"] = rect(view.choices[0].frame)
                layout["later"] = rect(view.choices[1].frame)
            }
            geometry[key] = layout
            for x in [narrow.minX, narrow.maxX-104] {
                let pet = CGRect(x:x, y:narrow.maxY-104, width:104, height:104)
                let slim = try draw(line, pet:pet, area:narrow, path:nil)
                try expect(!slim.placement.above, "应切换为上方尾尖")
            }
        }
        var lines = 0, invitations = 0
        for id in 1...PV_PRO_MAX_LINES {
            guard let line = engine.example(id:id) else { continue }
            let name = String(format:"B%02d", id)
            try expect(line.id == id, "编号与返回台词不对应")
            try record(line, key:name)
            lines += 1
            if let reply = line.answer {
                try record(reply, key:name + "-yes")
                invitations += 1
            }
        }
        let json = try JSONSerialization.data(withJSONObject: ["origin": "top-left", "scale": 2,
            "rect": ["x", "y", "width", "height"], "lines": geometry], options: [.prettyPrinted, .sortedKeys])
        try json.write(to: output.appendingPathComponent("proactive/geometry.json"), options: .atomic)
        var variants = Set<BubbleStyle>()
        for style in BubbleStyle.allCases {
            let i = Int(style.code) - 1
            let sample = try require(engine.example(style), "缺少按样式试看")
            try expect(sample.id == [3,10,1,24,6,33][i] && sample.style == style &&
                       sample.options.isEmpty && sample.reply == nil, "按样式示例不是约定独白")
            let line = try require(engine.example(id: [3,7,13,19,26,33][i]), "缺少按编号代表图")
            try expect(line.style == style, "代表图的原始样式不符")
            let key = style.rawValue
            let main = try draw(line, pet:normal, area:screen, path:key)
            variants.insert(main.line.style)
            _ = try draw(line, pet:normal, area:screen, path:"dark/" + key, dark:true)
            for x in [narrow.minX, narrow.maxX-104] {
                let pet = CGRect(x:x, y:narrow.maxY-104, width:104, height:104)
                let left = x == narrow.minX
                _ = try draw(line, pet:pet, area:narrow, path:(left ? "compact/" : "scales/") + key,
                             scale:left ? 1 : 2)
            }
        }
        try expect(variants.count == 6 && lines == 36 && invitations == 16 && geometry.count == lines+invitations,
                   "星月实际气泡、台词或答语数量不符")
        report["variants"] = variants.count
        report["lines"] = lines
        report["invitations"] = invitations
    }
}
