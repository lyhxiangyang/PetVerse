import AppKit

extension SelfTest.LedgeFixture {
    func blowLostUp() throws {
        let panel = try openBlow()
        let view = panel.board
        clock.advance(1)
        try blowMouse(.leftMouseDown, view.blow)
        let first = panel.turn
        clock.advance(30)
        try blowMouse(.leftMouseDown, view.blow, number: 24)
        try blowMouse(.leftMouseUp, view.blow, number: 24)
        try check(first == panel.turn && view.blow.isHighlighted, "重叠指针抢占")
        try tick(4970)
        try checkBlow(PV_BUBBLE_IDLE, 1)
        clock.advance(1)
        try blowKey(49)
        try blowKey(49, up: true)
        try check(!view.blow.accessibilityPerformPress(), "指针超时仍按住时借键盘解锁")
        try blowMouse(.leftMouseUp, view.blow)
        try check(view.blow.accessibilityPerformPress(), "真实松手后没有解锁")
        try checkBlow(PV_BUBBLE_WAIT_WIND, 2)
        let old = clock.uptime
        clock.advance(32)
        try blowMouse(.leftMouseDown, view.wind)
        panel.lostCapture(at: old)
        panel.lostCapture(at: clock.uptime + 0.01)
        try check(view.wind.isHighlighted, "无效或过期取消跨轮")
        panel.lostCapture()
        try blowMouse(.leftMouseUp, view.wind)
        try checkBlow(PV_BUBBLE_IDLE, 2)
        try check(!view.wind.isHighlighted && frame.next_ms == 12_000, "送风捕获丢失没有复位")
        clock.advance(1)
        try blowMouse(.leftMouseDown, view.blow)
        try tick(5000)
        clock.advance(1)
        try blowMouse(.leftMouseDown, view.blow)
        try checkBlow(PV_BUBBLE_IDLE, 3)
        clock.advance(1)
        try blowMouse(.leftMouseDown, view.blow, number: 24)
        try blowMouse(.leftMouseUp, view.blow)
        try checkBlow(PV_BUBBLE_BLOWING, 4)
        clock.advance(10)
        try blowMouse(.mouseMoved, view.blow, number: 24)
        try checkBlow(PV_BUBBLE_IDLE, 4)
        try check(panel.firstResponder === view.blow && !view.blow.isHighlighted,
                  "旧系统收到非拖动移动仍保留捕获")
        panel.performClose(nil)
    }

    func blowReturnBeforeUp() throws {
        let panel = try openBlow()
        let view = panel.board
        for (i, action) in ["wheel", "tab", "pointer", "pointer-up", "space", "return"].enumerated() {
            let code: UInt16 = i % 2 == 0 ? 36 : 76
            let flags: NSEvent.ModifierFlags = code == 36 ? [] : .numericPad
            let round = UInt32(i + 1)
            clock.advance(1)
            let down = clock.uptime
            try blowKey(code, flags: flags, equivalent: true)
            try checkBlow(PV_BUBBLE_WAIT_WIND, round, 600)
            try blowKey(code, flags: flags)
            clock.advance(32)
            try blowKey(code, up: true, stamp: down - 0.001)
            try blowKey(code, flags: flags, repeatKey: true)
            try blowKey(code, flags: flags)
            try checkBlow(PV_BUBBLE_WAIT_WIND, round, 600)
            switch action {
            case "wheel":
                try check(panel.wheel(at: CGPoint(x: 121, y: 87), precise: false, phase: [],
                                      momentum: [], vertical: 1, stamp: clock.uptime),
                          "回车未松开时滚轮被锁住")
            case "tab":
                try blowKey(48)
                try check(panel.firstResponder === view.close, "回车未松开时不能切换焦点")
                clock.advance(1)
                try blowKey(48, flags: .shift)
                try check(panel.firstResponder === view.wind && view.wind.accessibilityPerformPress(),
                          "回车未松开时不能切回送风")
            case "pointer", "pointer-up":
                try blowMouse(.leftMouseDown, view.wind)
                if action == "pointer-up" { try blowKey(code, up: true) }
                try check(view.wind.isHighlighted, "迟到回车松开解除送风捕获")
                try blowMouse(.leftMouseUp, view.wind)
            case "space":
                try blowKey(49)
                try blowKey(49, up: true)
            default:
                try blowKey(code, up: true)
                clock.advance(1)
                try blowKey(code, flags: flags)
            }
            try checkBlow(PV_BUBBLE_LIFTING, round, 600)
            let outcome = panel.turn
            try blowKey(code, up: true)
            try check(panel.turn == outcome && panel.firstResponder !== view.close,
                      "回车松开触发第二次或焦点转给关闭")
            try tick(SelfTest.BlowOutcome.script(role)[0].duration)
            try checkBlow(PV_BUBBLE_READY, round)
        }
        panel.performClose(nil)
    }
}
