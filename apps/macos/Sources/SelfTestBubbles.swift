import AppKit

extension SelfTest {
    func testBubbles(in temp: URL) throws {
        for dir in ["lines", "compact", "dark"] {
            try FileManager.default.createDirectory(at: output.appendingPathComponent("bubbles/" + dir),
                                                    withIntermediateDirectories: true)
        }
        let keys = ["greet", "affection", "joke"]
        var welcome: UInt32 = 0, replies: [[UInt32]] = []
        var fonts: [String: String] = [:]
        var stable = true, fits = true
        for compact in [false, true] {
            let clock = Clock()
            let file = try legacyFile(in: temp, seed: 4)
            let app = try lifeHost(clock, storage: .file(file))
            defer { app.stop() }
            let name = compact ? "喜欢躺在月亮上数星星的云朵小队长和它的棉花糖尾巴" : art.pack.text(PV_TEXT_DEFAULT_NAME)
            try expect(app.engine.save(name: name, renaming: true), "气泡测试改名失败")
            clock.unixMS += 7 * 86_400_000
            if compact {
                let area = CGRect(x: 0, y: 0, width: 320, height: 520)
                app.updateDisplays(Desktop(top: 520, displays: [.init(id: 1, frame: area, usable: area)]))
                app.engine.drag(to: CGPoint(x: 0, y: 0))
                app.engine.release(velocity: .zero)
                app.render()
            }
            app.showInteraction()
            let view = try require(app.interaction?.view, "气泡预览没有打开")
            let frames = view.choices.map(\.frame)
            try expect(view.above != compact && frames.count == 3, "气泡方向或按钮数错误")
            var seen = Set<BubbleStyle>()
            func record(_ key: String) throws {
                let style = view.line.style
                stable = stable && frames == view.choices.map(\.frame)
                fits = fits && view.speech.contentFits && view.statusLabel.intrinsicContentSize.width <= view.statusLabel.frame.width
                if !compact {
                    try export(view, "bubbles/lines/" + key)
                }
                if seen.insert(style).inserted {
                    if compact {
                        try export(view, "bubbles/compact/" + style.rawValue, scale: 1)
                    } else {
                        fonts[style.rawValue] = view.speech.fontName
                        try export(view, "bubbles/" + style.rawValue)
                        try export(view, "bubbles/dark/" + style.rawValue, dark: true)
                    }
                }
            }
            if !compact { welcome = view.line.style.code }
            try record("welcome")
            for (category, button) in view.choices.enumerated() {
                var ids: [UInt32] = []
                for i in 1...4 {
                    button.performClick(nil)
                    ids.append(view.line.style.code)
                    try record("\(keys[category])-\(i)")
                }
                if !compact { replies.append(ids) }
            }
            try expect(seen == Set(BubbleStyle.allCases), "六种气泡未全部出现")
            app.closeInteraction()
        }
        try expect(welcome == PV_BUBBLE_CLOUD && replies == [[1,6,5,3], [2,6,4,2], [5,4,5,3]], "实显样式与星月清单不符")
        try expect(stable && fits, "回复时按键位移或正文截断")
        facts["bubbles"] = ["welcome": welcome, "replies": replies, "buttons_stable": stable, "long_text_fits": fits,
                            "theme_fonts": fonts] as [String: Any]
    }
}
