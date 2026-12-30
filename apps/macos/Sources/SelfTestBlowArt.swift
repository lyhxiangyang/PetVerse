import AppKit

extension SelfTest {
    /// A separate oracle, in authored logical and physical order.
    struct BlowOutcome {
        let event, action: UInt32
        let tiles, cells: [UInt32]
        let beats: [Int]
        let still, reducedCell: UInt32
        var duration: Int { beats.reduce(0, +) }
        var lift: Bool { event == PV_EVT_BUBBLE_LIFT }
        var name: String { lift ? "lift" : "pop" }

        static func script(_ role: Builtin) -> [Self] {
            role == .starmoon ? [
                Self(event: 1901, action: 85, tiles: [261,60,59,224,95], cells: [255,59,58,218,94],
                     beats: [460,160,235,285,110], still: 261, reducedCell: 255),
                Self(event: 1902, action: 86, tiles: [204,203,195,95], cells: [198,197,189,94],
                     beats: [190,160,510,140], still: 195, reducedCell: 189)
            ] : [
                Self(event: 1901, action: 96, tiles: [214,215,216,6], cells: [214,215,216,6],
                     beats: [200,285,520,125], still: 216, reducedCell: 216),
                Self(event: 1902, action: 97, tiles: [217,218,219,6], cells: [217,218,219,6],
                     beats: [210,380,385,125], still: 218, reducedCell: 218)
            ]
        }
    }
}

extension SelfTest.LedgeFixture {
    func boardImage(_ name: String, compact: Bool = false) throws {
        let panel = try suite.require(app.bubble.panel, "缺少泡泡视图")
        let view = panel.board
        try check(view.bounds.width == (compact ? 248 : 306) && view.bounds.height == 208 &&
                  view.buttons.allSatisfy { $0.frame.width >= 60 && $0.frame.height >= 36 } &&
                  view.close.isEnabled && view.wind.isEnabled == (view.state.phase == PV_BUBBLE_WAIT_WIND),
                  "控件挤压、缺失或禁用错误")
        for label in [view.heading, view.instruction] {
            try check(label.intrinsicContentSize.width <= label.frame.width &&
                      label.intrinsicContentSize.height <= label.frame.height, "提示截断 \(label.stringValue)")
        }
        for (i, item) in view.subviews.enumerated() {
            try check(view.bounds.contains(item.frame) &&
                      view.subviews.dropFirst(i+1).allSatisfy { !item.frame.intersects($0.frame) },
                      "控件越界或重叠")
        }
        for button in view.buttons {
            let font = try suite.require(button.font, "按键字体缺失")
            let size = (button.title as NSString).size(withAttributes: [.font: font])
            try check(size.width + 14 <= button.frame.width && size.height + 8 <= button.frame.height,
                      "按键标签截断")
        }
        guard record else { return }
        for scale in [1,2] {
            for dark in [false, true] {
                view.contrast = scale == 1
                let image = try suite.capture(view, dark: dark, scale: scale)
                let pixels = try suite.chainPixels(image)
                try check(image.pixelsHigh == scale * 208 && image.pixelsWide == scale * Int(view.bounds.width) &&
                          pixels[3] == 0 && pixels[(image.pixelsWidthMidRow)*4+3] > 240,
                          "面板离屏实绘为空或越界")
                let key = "\(prefix)-\(name)-\(dark ? "dark" : "light")-\(scale)x"
                try suite.write(image, "bubble-panel/" + key)
            }
        }
        view.contrast = false
    }

    func outcome(_ action: SelfTest.BlowOutcome, reduced: Bool, start: PvFrameEx) throws -> [NSBitmapImageRep] {
        var images: [NSBitmapImageRep] = []
        let phase = action.lift ? PV_BUBBLE_LIFTING : PV_BUBBLE_POPPING
        let panel = try suite.require(app.bubble.panel, "结局未保留窗口")
        let round = panel.turn.round
        let began = time
        let offsets = reduced ? [action.duration] : action.beats
        let old = try suite.require(engine.life, "结局前缺少生活快照")
        try checkBlow(phase, round)
        try check(!panel.board.blow.accessibilityPerformPress() && !panel.board.wind.accessibilityPerformPress() &&
                  !panel.board.blow.isEnabled && !panel.board.wind.isEnabled, "结局期间接收下一轮")
        if !reduced { try boardImage(action.name) }
        for (beat, duration) in offsets.enumerated() {
            let logical = reduced ? action.still : action.tiles[beat]
            let cell = reduced ? action.reducedCell : action.cells[beat]
            func verify(_ delay: Int) throws {
                try checkBlow(phase, round)
                try check(event == action.event && frame.action == action.action && frame.clip + 1 == action.action &&
                          frame.tile == logical && frame.physical == cell && frame.rect == start.rect &&
                          frame.zone_set == 0 && !frame.has(PV_FLAG_TRANSITION) && frame.next_ms == delay &&
                          app.pet.facingLeft == left && frame.reduced == (reduced ? 1 : 0) &&
                          abs(frame.y + foot - (start.y + foot)) < 1e-6, "结局 \(action.name) 拍 \(beat) 延迟 \(delay) 不符")
            }
            try verify(duration)
            let image = try suite.capturePose(app)
            let raw = try suite.chainPixels(image)
            let n = Int(size * 2)
            let solid = stride(from: 3, to: raw.count, by: 4).filter { raw[$0] > 127 }.count
            try check(raw.count == n*n*4 && image.pixelsWide == n && image.pixelsHigh == n &&
                      solid > n*n/32 && solid < n*n*9/10 && raw[3] == 0 &&
                      app.pet.hitTest(CGPoint(x: 0.5, y: size - 0.5)) == nil, "未绘制透明整格")
            if beat < 2 {
                images.append(image)
                if record && !reduced { try suite.write(image, "bubble/\(prefix)-\(action.name)-\(beat+1)") }
            }
            try tick(duration - 1)
            try verify(1)
            if reduced {
                let end = try suite.chainPixels(suite.capturePose(app))
                try check(raw == end, "减弱动效代表格发生变化")
            }
            try tick(1)
        }
        try checkBlow(PV_BUBBLE_READY, round, 0)
        let after = try suite.require(engine.life, "结局后缺少生活快照")
        try check(time - began == action.duration && old.calm_habit == after.calm_habit &&
                  old.play_habit == after.play_habit && after.reward_left_ms == 0 && frame.mood == start.mood &&
                  frame.next_ms == 12_000 && event == PV_EVT_POSE_BASE, "结局时长、奖励、习惯或唤醒错误")
        if !reduced {
            let a = try suite.chainPixels(images[0]), b = try suite.chainPixels(images[1])
            try check(a != b, "实际前两拍重复")
        }
        return images
    }
}

private extension NSBitmapImageRep {
    var pixelsWidthMidRow: Int { pixelsWide * (pixelsHigh / 2) + pixelsWide / 2 }
}
