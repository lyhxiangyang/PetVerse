import AppKit

extension SelfTest.PlayFixture {
    private func swing(_ duration: Int, vertical: CGFloat = 0, straight: Bool = false) throws {
        app.trigger(.recover)
        // A long pre-drag press must not count towards either wait or swing.
        try grab(400, 220, delay: 2300)
        try move(straight ? 420 : 460, 220 + vertical, after: 150)
        try move(straight ? 440 : 400, 220, after: 150)
        try move(460, 220, after: duration - 300)
    }

    private func launch(swinging: Bool) throws -> CGRect {
        try swing(450, straight: !swinging)
        try check((frame.event == PV_EVT_DRAG_SWING) == swinging, "抛出前对照状态不符")
        try move(484, 196, after: 48, up: true)
        try check(!app.gesture.isDown && frame.flying && frame.event != PV_EVT_DRAG_SWING &&
                  frame.x == 484 && frame.y == 196, "遗漏合并末点或悬挂残留")
        try tick(167)
        try check(frame.x > 484 && frame.y < 196, "松手速度丢失")
        return frame.rect
    }

    func testHeld() throws {
        app.trigger(.recover)
        try grab(280, 145)
        try move(280, 145, after: 80, up: true)
        try tick(30)
        try check(frame.flying && frame.event != PV_EVT_DRAG_CATCH, "自然下落冒充手接")
        try grab(400, 220)
        try pose(PV_EVT_DRAG_CATCH, star ? 32 : 13, "catch")
        try tick(1199)
        try check(frame.event != PV_EVT_DRAG_WAIT && frame.has(PV_FLAG_HELD), "按下等待被算入久提")
        try tick(1)
        try pose(PV_EVT_DRAG_WAIT, star ? 186 : 14, "wait")
        try tick(180)
        try prove("catch", frame.event != PV_EVT_DRAG_WAIT && frame.has(PV_FLAG_HELD))
        app.cancelGesture()

        let halfBody = frame.size * 5 / 12
        for (duration, dy) in [(449, 0.0), (1801, 0.0), (450, halfBody)] {
            try swing(duration, vertical: dy)
            try check(frame.event != PV_EVT_DRAG_SWING, "非法摆动 \(duration) / \(dy)")
            try tick(10)
            try check(frame.event != PV_EVT_DRAG_SWING, "静止补播摆动")
            app.cancelGesture()
        }
        for duration in [450, 1200, 1800] {
            try swing(duration)
            try pose(PV_EVT_DRAG_SWING, star ? 220 : 128, "swing-\(duration)")
            try tick(145)
            try check(frame.event == PV_EVT_DRAG_SWING && frame.tile == (star ? 25 : 129), "摆动中段时钟错误")
            try tick(75)
            try check(frame.tile == (star ? 221 : 130), "摆动反向格错误")
            try tick(239)
            try check(frame.event == PV_EVT_DRAG_SWING && frame.tile == (star ? 25 : 129), "摆动不足 460 ms")
            try tick(1)
            try check(frame.event != PV_EVT_DRAG_SWING && frame.has(PV_FLAG_HELD), "摆动结束未归还提起姿势")
            for x in [400, 460, 400] {
                try move(CGFloat(x), 220, after: 150)
                try check(frame.event != PV_EVT_DRAG_SWING && frame.event != PV_EVT_DRAG_WAIT, "同次提起重复反应")
            }
            app.cancelGesture()
        }
        try swing(450)
        app.cancelGesture()
        try check(frame.flying && !app.gesture.dragging && frame.event != PV_EVT_DRAG_SWING, "失捕未撤姿势")
        let x = frame.x
        try tick(50)
        try prove("swing", frame.x == x)
        let control = try launch(swinging: false)
        let comparison = try launch(swinging: true)
        try prove("release", control == comparison)
        try swing(450)
        try move(-420, 220, after: 20)
        try check(app.display?.id == 2 && frame.event != PV_EVT_DRAG_SWING && frame.has(PV_FLAG_HELD),
                  "跨屏后残留摆动或丢失捕获")
        app.cancelGesture()
        app.trigger(.reduceMotion)
        try swing(450)
        try check(frame.reduced != 0 && frame.has(PV_FLAG_HELD) && frame.event != PV_EVT_DRAG_SWING,
                  "减弱时仍有摆动")
        app.cancelGesture()
        app.trigger(.normalMotion)
        app.trigger(.recover)
    }
}
