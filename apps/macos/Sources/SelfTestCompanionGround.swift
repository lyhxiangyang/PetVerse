import AppKit

extension SelfTest.CompanionRun {
    func demonstration(record: Bool) throws {
        try first(PV_COMPANION_PHASE_RHYTHM_DEMO)
        stageStart = ms
        try check(event == PV_EVT_ECHO_FIRST && state.count == 1 && app.pet.cue == nil, "没有第一拍")
        if record { try picture("demo1") }
        try mouse(.mouseMoved, body())
        try check(app.handVisible && app.hoverPoint == nil, "示范移入唤起旧悬停")
        try run(419)
        try check(event == PV_EVT_ECHO_FIRST, "第二拍提早")
        try run(1)
        try check(event == PV_EVT_ECHO_SECOND && state.count == 2, "第二拍没在 420 ms 开始")
        if record { try picture("demo2") }
        try mouse(.mouseMoved, CGPoint(x: 2, y: 2))
        try mouse(.mouseMoved, body())
        try run(539)
        try check(event == PV_EVT_ECHO_SECOND, "第三拍提早")
        try run(1)
        try check(event == PV_EVT_ECHO_THIRD && state.count == 3, "第三拍没在 960 ms 开始")
        if record { try picture("demo3") }
        try run(Int(state.left_ms)-1)
        try check(event == PV_EVT_ECHO_THIRD && app.hoverPoint == nil && app.pet.cue == nil, "末拍被抢")
        try run(1)
        stageStart = ms
        try check(phase == PV_COMPANION_PHASE_RHYTHM_OFFER && state.left_ms == 4500 &&
                  event == PV_EVT_POSE_BASE && app.pet.cue == .invitation(0), "示范没有自然转入邀请")
        if record {
            try run(260)
            try picture("invite", primary: true)
        }
    }

    func join(hold: Int = 600, debt: Int = 80, final: Bool = true, outside: Bool = false) throws {
        let bubble = phase == PV_COMPANION_PHASE_BUBBLE_OFFER
        let token = state.token, deadline = ms + Int(state.left_ms)
        if final { try run(Int(state.left_ms) - 1 - debt) }
        let p = outside ? try body(outside: true) : center
        try mouse(.leftMouseDown, p, after: debt)
        let ticket = try suite.require(app.companion.press?.ticket, "邀请按下未保留参与票 \(event)/\(phase) \(ms) \(debt)")
        let wait = Int((app.doubleClick*1000).rounded())
        try check(state.held && state.token != token && app.gesture.isDown && app.ticking &&
                  state.left_ms == UInt32(750 + wait - debt) && (!final || ms == deadline-1),
                  "首帧票、末毫秒或欠时不符")
        try run(hold)
        try check(state.held && app.companion.press?.ticket == ticket, "按住期间提前丢票")
        try mouse(.leftMouseUp, p)
        try check(app.gesture.pendingTouch == ticket && app.companion.press?.released == true &&
                  !app.gesture.isDown && state.held, "松手未等双击")
        try run(wait-1)
        try check(state.held && engine.life?.reward_left_ms == 0, "冷却或确认早于双击截止")
        try run(1)
        stageStart = ms
        try check(app.gesture.deadline == nil && app.companion.press == nil &&
                  phase == (bubble ? PV_COMPANION_PHASE_BUBBLE_LIFT : PV_COMPANION_PHASE_RHYTHM_LISTEN) &&
                  (bubble ? app.pet.cue == nil : app.pet.cue == .listen(0)), "系统单击未按时确认 \(wait)")
        try check(engine.commit(ticket) < 0, "已交邀请可以重放")
    }

    func bubbleOutcome(joined: Bool, record: Bool) throws {
        try first(PV_COMPANION_PHASE_BUBBLE_OFFER)
        stageStart = ms
        let initial = frame.rect, habit = engine.life?.play_habit
        try check(state.left_ms == 4000 && app.pet.cue == .bubble(0), "首帧弧光或时长不对")
        try run(1000)
        try check(frame.rect == initial && app.pet.cue == .bubble(1000), "泡泡没有在原位长大")
        if record && joined { try picture("bubble", primary: true) }
        if joined { try join() }
        else {
            try run(2999)
            try check(state.offering && state.left_ms == 1, "泡泡提前破了")
            try run(1)
            stageStart = ms
        }
        let outcome = joined ? PV_EVT_BUBBLE_LIFT : PV_EVT_BUBBLE_POP
        try check(event == outcome && frame.rect == initial && app.pet.cue == nil &&
                  engine.life?.reward_left_ms == (joined ? 5000 : 0), "泡泡结局、位置或奖励不符")
        if record { try picture(joined ? "lift" : "pop") }
        let duration = Int(state.left_ms)
        try run(duration - 1)
        try check(event == outcome && frame.rect == initial, "结局没有完整播完")
        try run(1)
        try check(!state.active && frame.rect == initial && app.pet.cue == nil && !app.chain.visible &&
                  engine.life?.play_habit == habit.map { $0 + (joined ? 1 : 0) }, "结局重复奖励或未收势")
        print("bubble \(name) \(size) \(direction) seed=\(seed) offer=\(arrival) outcome=\(stageStart) event=\(outcome) duration=\(duration)")
    }

    func beat(after gap: Int, hold: Int, clicks: Int = 1) throws {
        try run(gap - hold)
        let start = state.token
        try mouse(.leftMouseDown, clicks: clicks)
        try check(app.companion.press?.listen == true && start == state.token &&
                  app.gesture.deadline == nil, "亮圈内没拿到本拍")
        try mouse(.leftMouseUp, after: hold, clicks: clicks)
        try check(app.companion.press == nil && app.gesture.deadline == nil && app.interaction == nil &&
                  !app.gesture.isDown, "本拍进入了普通单双击")
    }

    func rhythmOutcome(joined: Bool, record: Bool, long: Bool = false) throws {
        try demonstration(record: record && joined)
        let initial = frame.rect, habit = engine.life?.play_habit
        if !joined {
            try run(Int(state.left_ms)-1)
            try check(state.offering && app.pet.cue != nil, "示范无人时提前收场")
            try run(1)
            try check(!state.active && app.pet.cue == nil && engine.life?.reward_left_ms == 0 &&
                      engine.life?.play_habit == habit && frame.rect == initial, "无人答复触发了额外事件")
            return
        }
        try join()
        if record { try picture("listen", primary: true) }
        let listening = ms
        let holds = long ? [90, 100, 120] : [30, 40, 60]
        for (i, gap) in [240, 300, 320].enumerated() {
            let token = state.token
            try beat(after: gap, hold: holds[i], clicks: i+1)
            try check(token != state.token && frame.rect == initial, "接拍未换票或移动")
            if i < 2 {
                stageStart = ms
                try check(state.listening && state.count == UInt32(i+1) && app.pet.cue == .listen(UInt32(i+1)) &&
                          engine.life?.reward_left_ms == 0 && state.left_ms == 1501, "确认拍或计时不对")
                if i == 1 && record { try picture("two", primary: true) }
            }
        }
        stageStart = ms
        try check(ms-listening == 860 && phase == PV_COMPANION_PHASE_RHYTHM_REPLY && state.count == 0 &&
                  app.pet.cue == nil && engine.life?.reward_left_ms == 5000, "第三拍没有一次锁定")
        var actual = [Int]()
        for (index, gap) in [300, 300, 320].enumerated() {
            try run(gap-1)
            try check(state.count == UInt32(index), "回演提前")
            try run(1)
            actual.append(ms-listening)
            try check(event == CharacterPack.echoEvents[index] && state.count == UInt32(index+1) &&
                      !app.chain.visible && app.pet.cue == nil, "回演错拍")
            if record { try picture("reply\(index+1)") }
        }
        try run(Int(state.left_ms))
        try check(actual == [1160, 1460, 1780] && !state.active && app.pet.cue == nil &&
                  frame.rect == initial && engine.life?.play_habit == habit.map { $0+1 }, "没有还原松手间隔或二次奖励")
        print("rhythm \(name) \(size) \(direction) seed=\(seed) demo=\(arrival) listen=\(listening) holds=\(holds) reply=\(actual)")
    }
}
