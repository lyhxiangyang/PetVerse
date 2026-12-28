import AppKit

extension SelfTest {
    func testHoverGate() throws {
        var clock: TimeInterval = 100
        let engine = try Engine(art: art, storage: .memory, uptime: { clock })
        try expect(engine.save(name: "", renaming: false), "实体停留自测领养失败")
        let app = DesktopController(engine: engine, testDesktop: base)
        app.start(recover: true)
        defer { app.stop() }
        let box = base.flip(app.panel.frame)
        let face = CGPoint(x: box.midX, y: box.minY + 0.44 * box.height)
        let clear = CGPoint(x: box.minX + 1, y: box.minY + 1)
        // The old ABI is inert even for repeated nearby and corner signals.
        var delay = pv_pointer_delay(engine.handle)
        let original = engine.frame
        for i in 0..<120 {
            let p = i % 3 == 0 ? CGPoint.zero : CGPoint(x: box.midX - 120, y: box.midY - CGFloat(i % 2) * 60)
            pv_pointer(engine.handle, p.x, p.y, 1)
            engine.step(0)
            delay = max(delay, pv_pointer_delay(engine.handle))
            try expect(!engine.frame.poseChanged(since: original) && engine.frame.rect == original.rect,
                       "兼容指针输入改变了姿势")
        }
        try expect(delay == 0, "兼容接口仍请求指针采样")
        facts["pointer_delay_ms"] = delay
        func enter() throws {
            try mouse(.mouseMoved, app, at: face)
            try expect(app.handVisible && engine.frame.has(PV_FLAG_HOVER_PENDING) &&
                       !engine.frame.has(PV_FLAG_HOVER_GREETING) && engine.frame.idle &&
                       (app.nextWake ?? 1) <= 0.200001, "首次移入未排程或过早打断")
        }
        try enter()
        clock += 0.199
        try mouse(.mouseMoved, app, at: clear)
        try expect(!engine.frame.has(PV_FLAG_HOVER_PENDING) && !app.handVisible && engine.frame.idle,
                   "199 毫秒离开未取消问候")
        try enter()
        clock += 0.199
        app.advanceFrame()
        try expect(engine.frame.next_ms == 1 && engine.frame.idle, "第 199 毫秒提前问候")
        try mouse(.leftMouseDown, app, at: face)
        try expect(app.gesture.isDown && !engine.frame.has(PV_FLAG_HOVER_PENDING), "按下未取消候选")
        try mouse(.leftMouseUp, app, at: face)
        let deadline = try require(app.gesture.deadline, "按下未进入单击判定")
        app.settleClick(at: deadline)
        try expect(engine.frame.action == 26, "候选期间按下未按实显脸区回应")
        app.trigger(.recover)
        try enter()
        clock += 0.199
        try selectPerformance(app, index: 1)
        try expect(!engine.frame.has(PV_FLAG_HOVER_PENDING) && engine.frame.action == 22, "手动表演未抢占候选")
        app.trigger(.recover)
        let start = clock
        try enter()
        clock += 0.199
        app.advanceFrame()
        try expect(engine.frame.idle && engine.frame.next_ms == 1, "实体停留不足 200 毫秒就改变姿势")
        clock += try require(app.nextWake, "丢失问候时钟")
        app.advanceFrame()
        let gate = Int(((clock - start) * 1000).rounded())
        try expect(gate == 200 && engine.frame.has(PV_FLAG_HOVER_GREETING), "问候时刻不正确或取消消耗冷却")
        facts["hover_gate_ms"] = gate
        clock += 0.999
        app.advanceFrame()
        try expect(engine.frame.has(PV_FLAG_HOVER_GREETING) && engine.frame.next_ms == 1, "问候不足 1000 毫秒")
        clock += 0.001
        app.advanceFrame()
        try expect(engine.frame.has(PV_FLAG_INVITING) && !engine.frame.awaitingHighFive, "1200 毫秒未邀请")
        clock += 0.417
        app.advanceFrame()
        try expect(engine.frame.awaitingHighFive, "1617 毫秒不可接掌")
    }
}
