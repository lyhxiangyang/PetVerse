import AppKit

extension SelfTest.LedgeFixture {
    func blowKeysAndPointer() throws {
        let panel = try openBlow()
        let view = panel.board
        // Native event clocks are not the simulation delta. Older queued
        // presses, modified space and key repeats never begin a round.
        let before = clock.uptime
        clock.advance(1)
        try blowKey(53, equivalent: true, stamp: before)
        try blowKey(53, repeatKey: true)
        try blowKey(53, stamp: clock.uptime + 0.01)
        try blowKey(49, stamp: before)
        try blowKey(49, stamp: clock.uptime + 0.01)
        try blowKey(49, repeatKey: true)
        for modifier in [NSEvent.ModifierFlags.shift, .command, .control, .option, .function] {
            try blowKey(49, flags: modifier, equivalent: true)
        }
        try blowMouse(.leftMouseDown, view.blow, flags: .control)
        try checkBlow(PV_BUBBLE_IDLE, 0)
        try blowKey(49)
        let first = panel.turn
        try checkBlow(PV_BUBBLE_BLOWING, 1, 250)
        clock.advance(32)
        try blowKey(48, equivalent: true)
        try blowKey(48, flags: .shift)
        try blowKey(49, repeatKey: true)
        try blowKey(49, equivalent: true)
        try blowMouse(.leftMouseDown, view.blow)
        try blowMouse(.leftMouseUp, view.blow)
        try check(panel.firstResponder === view.blow && panel.turn == first &&
                  !view.blow.accessibilityPerformPress() && view.blow.isHighlighted,
                  "按住期间移焦、合成点击或重叠接管")
        clock.advance(1968)
        try blowKey(49, up: true)
        try blowKey(49, up: true)
        view.blow.performClick(nil)
        try checkBlow(PV_BUBBLE_WAIT_WIND, 1, 1000)
        try check(!view.blow.isHighlighted && view.wind.isEnabled, "空格没有完整释放")
        try check(panel.firstResponder === view.wind, "松开后未聚焦送风")
        clock.advance(1)
        try blowKey(48, equivalent: true)
        try check(panel.firstResponder === view.close, "Tab 未到关闭")
        clock.advance(1)
        try blowKey(48, flags: .shift, equivalent: true)
        try check(panel.firstResponder === view.wind, "Shift+Tab 未返回送风")
        clock.advance(1)
        try blowKey(49)
        try blowKey(49, repeatKey: true)
        try blowKey(49, up: true)
        try checkBlow(PV_BUBBLE_LIFTING, 1, 1000)
        let clip = SelfTest.BlowOutcome.script(role)[0]
        try tick(clip.duration)
        try check(panel.firstResponder === view.blow, "新一轮仍聚焦已禁用的送风键")
        clock.advance(1)
        try blowKey(36, equivalent: true)
        try blowKey(36, up: true)
        try checkBlow(PV_BUBBLE_WAIT_WIND, 2, 600)
        clock.advance(1)
        try blowMouse(.leftMouseDown, view.wind)
        try blowMouse(.leftMouseUp, view.wind)
        try checkBlow(PV_BUBBLE_LIFTING, 2, 600)
        try tick(clip.duration)
        clock.advance(1)
        try blowMouse(.leftMouseDown, view.blow)
        try blowMouse(.leftMouseDragged, view.blow, inside: false)
        try check(!view.blow.isHighlighted, "出界未撤按下反馈")
        try blowMouse(.leftMouseDragged, view.blow)
        try check(view.blow.isHighlighted, "拖回未恢复按下反馈")
        try blowMouse(.leftMouseUp, view.blow, number: 22)
        try checkBlow(PV_BUBBLE_BLOWING, 3, 250)
        try blowMouse(.leftMouseUp, view.blow)
        try checkBlow(PV_BUBBLE_WAIT_WIND, 3, 250)
        clock.advance(1)
        try blowKey(76, flags: .numericPad)
        try checkBlow(PV_BUBBLE_LIFTING, 3)
        try tick(clip.duration)
        clock.advance(1)
        try blowMouse(.leftMouseDown, view.blow)
        try blowMouse(.leftMouseUp, view.blow, inside: false)
        try checkBlow(PV_BUBBLE_IDLE, 4, 0)
        try check(frame.next_ms == 12_000, "外松未重计 12 秒")
        clock.advance(1)
        try blowMouse(.leftMouseDown, view.blow)
        let captured = panel.turn
        panel.lostCapture()
        try blowMouse(.leftMouseUp, view.blow)
        try checkBlow(PV_BUBBLE_IDLE, 5, 0)
        try check(panel.onCommand?(PV_BUBBLE_RESET, captured) == false && panel.acceptsInput,
                  "丢捕获后的旧重置取得了会话权限")
        clock.advance(1)
        try blowKey(49)
        try tick(4999)
        try checkBlow(PV_BUBBLE_BLOWING, 6, 1000)
        let prior = clock.uptime
        try blowKey(49)
        try tick(1)
        try checkBlow(PV_BUBBLE_IDLE, 6, 0)
        try check(view.state.flags & PV_BUBBLE_HOLD_EXPIRED != 0 && frame.next_ms == 12_000 &&
                  view.instruction.stringValue == "松开后再试一次", "超时误播或未提示")
        clock.advance(1)
        try blowKey(49, repeatKey: true)
        try blowKey(49, stamp: prior)
        try blowKey(48)
        try blowMouse(.leftMouseDown, view.blow)
        try blowMouse(.leftMouseUp, view.blow)
        try check(!view.blow.accessibilityPerformPress() && panel.firstResponder === view.blow,
                  "长按未松手时换键、指针或辅助输入接管")
        try checkBlow(PV_BUBBLE_IDLE, 6, 0)
        try blowKey(49)
        try blowKey(49, up: true, stamp: prior)
        try checkBlow(PV_BUBBLE_BLOWING, 7, 250)
        try tick(5000)
        try blowKey(49, up: true)
        try checkBlow(PV_BUBBLE_IDLE, 7, 0)
        try tick(11_999)
        try checkBlow(PV_BUBBLE_IDLE, 7)
        try tick(1)
        try checkBlow(PV_BUBBLE_CLOSED)
        proofs.insert("focus")
    }

    func blowWheel() throws {
        let panel = try openBlow()
        let view = panel.board
        let point = CGPoint(x: 122, y: 81)
        func scroll(_ phase: NSEvent.Phase, _ dy: CGFloat, momentum: NSEvent.Phase = [],
                    precise: Bool = true, stamp: Double? = nil, at p: CGPoint? = nil) -> Bool {
            panel.wheel(at: p ?? point, precise: precise, phase: phase, momentum: momentum,
                        vertical: dy, stamp: stamp ?? clock.uptime)
        }
        clock.advance(1)
        try blowKey(49)
        let old = clock.uptime
        try check(!scroll(.began, 20), "吹气时接收手势")
        clock.advance(1)
        try blowKey(49, up: true)
        clock.advance(32)
        try check(!scroll(.changed, 30) && !scroll([], 1, momentum: .changed, precise: false),
                  "借用了松手前的手势")
        try tick(2368)
        try checkBlow(PV_BUBBLE_POPPING, 1)
        try tick(SelfTest.BlowOutcome.script(role)[1].duration)
        try check(view.blow.accessibilityPerformPress(), "无事件辅助输入失败")
        let entered = clock.uptime
        clock.advance(32)
        for t in [0, old, entered, clock.uptime + 0.0001, .nan, .infinity] {
            try check(!scroll([], 1, precise: false, stamp: t), "时间不可信、同刻、早于待风或来自未来仍生效")
        }
        try check(!scroll([], 120, precise: false, at: CGPoint(x: 3, y: 2)) &&
                  !scroll([], 120, precise: false, at: CGPoint(x: 80, y: -1)) &&
                  !scroll([], 120, momentum: .began, precise: false), "窗外、圆角或惯性触发送风")
        try check(scroll([], -1, precise: false) && !scroll([], -1, precise: false), "离散单步未唯一送风")
        try checkBlow(PV_BUBBLE_LIFTING, 2, 600)
        try tick(SelfTest.BlowOutcome.script(role)[0].duration)
        try check(view.blow.accessibilityPerformPress(), "重新开局失败")
        clock.advance(1)
        try check(!scroll([], 0, precise: false), "零位移被接收")
        clock.advance(1)
        try check(!scroll(.began, 15, precise: false), "离散带 phase 被接收")
        clock.advance(1)
        try check(!scroll([], 15), "精确无 phase 被接收")
        for phase in [NSEvent.Phase.ended, .cancelled] {
            clock.advance(1)
            try check(!scroll(.began, 5), "微小手势触发")
            clock.advance(1)
            try check(!scroll(phase, 6), "结束或取消触发")
            clock.advance(1)
            try check(!scroll(.changed, 8), "继承了旧手势")
        }
        for (phase, delta) in [(NSEvent.Phase.began, 5), (.changed, -8), (.changed, -2)] {
            clock.advance(1)
            try check(!scroll(phase, CGFloat(delta)), "未累计净位移")
        }
        clock.advance(1)
        try check(scroll(.changed, -1), "精确位移 -6pt 未接收")
        try checkBlow(PV_BUBBLE_LIFTING, 3)
        try tick(SelfTest.BlowOutcome.script(role)[0].duration)
        try check(view.blow.accessibilityPerformPress(), "重新开局失败")
        clock.advance(1)
        try check(!scroll(.changed, 10, momentum: .changed), "动量尾流串轮")
        clock.advance(2399)
        try check(!scroll(.began, 8, stamp: clock.uptime - 1.5), "以事件时间回填已过期的送风")
        try checkBlow(PV_BUBBLE_POPPING, 4)
        panel.resignKey()
        try checkBlow(PV_BUBBLE_CLOSED)
        try check(!scroll(.began, 20) && !panel.acceptsInput, "失焦窗口仍拦截滚动")
        proofs.insert("wheel")
    }
}
