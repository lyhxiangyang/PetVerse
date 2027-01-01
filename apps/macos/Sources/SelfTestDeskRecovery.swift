import AppKit

extension SelfTest {
    func checkDeskCadence(in temp: URL, role: Builtin) throws {
        let r = try DeskRun(self, file: deskIndividual(in: temp, seed: 19), cost: 100)
        defer { r.app.stop() }
        try r.check(r.source.reads.count == 1 && r.source.reads.first?.time == 0 &&
                    r.state.next_ms == 150 && r.app.desk.deadline == 100.250,
                    "满 100ms 的首样本没有从采样起算续期 \(r.state.next_ms)")
        r.source.cost = 0
        try r.run(149)
        try r.check(r.source.reads.count == 1, "相同样本过早重采")
        try r.run(1)
        try r.check(r.source.reads.count == 2 && r.source.reads.last?.time == 250,
                    "250ms 没有按截止重采")
        try r.check(r.app.desk.change(PV_DESK_SET, arg: PV_DESK_QUIET, origin: r.engine.epoch),
                    "无法单独开启安静陪伴")
        r.source.input.gate = PV_PRO_UNAVAILABLE
        r.app.checkCoverage()
        try r.run(5000) { r.state.scene == PV_DESK_NEAR }
        try r.check(r.state.scene == PV_DESK_NEAR && r.state.phase == PV_DESK_LOOK &&
                    !r.state.has(PV_DESK_EXACT) && r.state.token == 0, "无专注能力的宿主未按一般陪伴处理")
        let start = r.ms
        r.app.desk.reset()
        r.app.checkCoverage()
        for _ in 0..<3 {
            try r.run(30_000)
            r.source.reliable = false
            r.app.checkCoverage()
            try r.check(!r.state.has(PV_DESK_CONTEXT | PV_DESK_SAFE) && r.state.token == 0, "丢样后资格未清零")
            r.source.reliable = true
            r.app.checkCoverage()
        }
        try r.check(r.scenes.filter { $0 == PV_DESK_NEAR }.count == 1 && r.state.token == 0,
                    "重采绕过冷却")
        try r.run(220_000) { r.state.scene == PV_DESK_NEAR }
        let elapsed = r.ms - start
        try r.check(r.state.scene == PV_DESK_NEAR && elapsed >= 150_000 &&
                    r.scenes.filter { $0 == PV_DESK_NEAR }.count == 2 && r.state.token == 0 &&
                    !r.state.has(PV_DESK_EXACT), "中断后冷却不符 \(elapsed)")
        r.app.trigger(.pause)
        try r.check(r.state.next_ms == 0 && r.app.desk.deadline == nil, "零截止仍保留陪伴闹钟")
        deskProof.extra["near-cooldown-ms-\(role.directory)"] = elapsed
    }

    /// Retain the provenance of a synthetic walk through pauses, questions,
    /// answers and a completed rest. Lost evidence must revoke hit testing.
    func checkWritingLoss(role: Builtin) throws {
        var trace = [[UInt32]]()
        for phase in [PV_DESK_LOOK, PV_DESK_QUESTION, PV_DESK_REPLY, PV_DESK_IDLE] {
            let r = try DeskRun(self)
            defer { r.app.stop() }
            try r.run(1200)
            let initial = r.frame.rect
            r.input.writing()
            r.source.rows = [r.window]
            r.app.checkCoverage()
            try r.run(6000) { r.state.phase == PV_DESK_REST }
            try r.check(r.state.phase == PV_DESK_REST && r.phases.contains(PV_DESK_WALK) &&
                        initial != r.frame.rect && r.state.has(PV_DESK_EXACT), "合成移动未到达休息位")
            if phase == PV_DESK_IDLE {
                try r.run(18_000) { r.state.phase == PV_DESK_IDLE }
            } else {
                r.input.writing(PV_DESK_PAUSE)
                r.app.checkCoverage()
                if phase == PV_DESK_QUESTION || phase == PV_DESK_REPLY {
                    try r.tap(twice: true)
                    let view = try require(r.app.dialogue.view, "停笔时未接管情境对话")
                    if phase == PV_DESK_REPLY {
                        try r.check(view.choices[0].accessibilityPerformPress(), "无法切换答语")
                    }
                }
            }
            try r.check(r.state.phase == phase && !r.app.pet.withdrawn &&
                        r.phases.filter { $0 == PV_DESK_WALK }.count == 1, "失效前置阶段不符 \(phase)")
            let stale = r.state.token
            let old = r.app.dialogue.view
            r.source.reliable = false
            r.app.checkCoverage()
            let hidden = r.state
            try r.check(hidden.has(PV_DESK_HIDE) && r.app.pet.withdrawn && hidden.token == 0 &&
                        !hidden.has(PV_DESK_CONTEXT | PV_DESK_EXACT | PV_DESK_CHOICES | PV_DESK_SAFE) &&
                        r.app.dialogue.view == nil && old?.window == nil && !r.app.pet.accessibilityPerformPress() &&
                        !r.app.dormant && r.source.next != nil, "失效后遗留选项、命中或停止恢复")
            if stale != 0 {
                try r.check(r.engine.desk(PV_DESK_DISMISS, token: stale) == PV_PACK_REJECTED, "已失效对话票可复用")
            }
            try r.run(600)
            try r.check(r.app.pet.withdrawn && r.engine.hostFlags == 0, "无证据解除隐藏或回灌宿主不可见")
            r.input.extra = PvDesktopInput()
            r.source.rows = []
            r.source.reliable = true
            try r.run(1000) { !r.app.pet.withdrawn }
            try r.check(!r.app.pet.withdrawn && r.state.has(PV_DESK_SAFE) &&
                        !r.state.has(PV_DESK_HIDE | PV_DESK_EXACT | PV_DESK_CHOICES) && r.state.token == 0,
                        "安全重采未恢复或还原了旧情境票")
            trace.append([phase, hidden.flags, r.state.flags])
        }
        deskProof.extra["fixture-loss-\(role.directory)"] = trace
    }
}
