import AppKit

extension SelfTest {
    func companionStaleChecks(_ temp: URL) throws {
        for seed in [4,15] {
            try groundRound(temp, seed) { f in
                if seed == 4 { try f.offer() } else { try f.listen() }
                let active = f.state, visible = f.app.pet.displayed, epoch = f.engine.epoch
                let arg: UInt32 = seed == 4 ? 500 : 0
                for fault in ["epoch", "token", "stamp", "physical", "tile", "event", "facing", "arg", "point"] {
                    var frame = visible
                    var out = active
                    switch fault {
                    case "stamp": frame.input_stamp ^= 1
                    case "physical": frame.physical ^= 1
                    case "tile": frame.base.tile ^= 1
                    case "event": frame.event = PV_EVT_TOUCH_PAT
                    case "facing": frame.base.facing_left ^= 1
                    default: break
                    }
                    let result = pv_companion(f.engine.handle, fault == "epoch" ? epoch+1 : epoch,
                                              fault == "token" ? active.token &+ 1 : active.token, PV_COMPANION_PRESS,
                                              fault == "arg" ? 2001 : arg, &frame, fault == "point" ? -1 : 0.45, 0.72, &out)
                    let empty = withUnsafeBytes(of: out) { $0.allSatisfy { $0 == 0 } }
                    try f.check(result < 0 && empty && f.state.token == active.token && f.state.phase == active.phase &&
                                f.state.left_ms == active.left_ms && f.app.pet.displayed.input_stamp == visible.input_stamp,
                                "无效操作污染票池或原格 \(fault)")
                }
                try f.mouse(.leftMouseDown, after: 20)
                let lease = try require(f.app.companion.press, "拒绝坏票后未能正常按下")
                try f.mouse(.leftMouseUp, after: 5, stamp: lease.stamp - 0.1)
                try f.check(f.app.gesture.isDown && f.app.companion.press?.ticket == lease.ticket, "旧 up 结算新按下")
                if seed == 4 { try f.mouse(.leftMouseUp, after: 25) }
                let timers = f.scene.currentTimers
                f.app.interruptInput()
                try f.check(timers.allSatisfy { !$0.isValid } && f.engine.commit(lease.ticket) < 0 &&
                            !f.state.active && f.app.gesture.pendingTouch == nil, "硬中断保留旧票或旧回调")
                let start = f.ms
                try f.run(1_200_000) { f.state.offering }
                let next = f.state
                try f.check(next.offering && next.token != active.token && f.ms-start >= 170_000,
                            "取消后立刻补播或未进入下一轮")
                timers.forEach { $0.fire() }
                try f.mouse(.leftMouseUp, after: 1)
                try f.check(f.engine.commit(lease.ticket) < 0 &&
                            f.engine.companion(PV_COMPANION_PRESS, token: active.token, arg: arg, frame: visible,
                                               u: 0.45, v: 0.72) == nil &&
                            f.engine.companion(PV_COMPANION_CANCEL, token: lease.token) == nil &&
                            f.state.token == next.token && f.state.left_ms == next.left_ms &&
                            f.engine.life?.reward_left_ms == 0, "旧代消息套用了下一张票")
                try f.run(10)
                try f.join(hold: 20, debt: 20, final: false)
                print("stale seed=\(seed) rejected=9 next_phase=\(next.phase) next_at=\(f.ms-550) old_revoked=true")
            }
        }
        try checkMixedBacking(temp)
    }

    /// Decode the live physical cell at each native resolution. AppKit still
    /// delivers the same logical coordinates and the body owns the press.
    private func checkMixedBacking(_ temp: URL) throws {
        for first in [1,2] {
            try groundRound(temp, 15) { f in
                try f.listen()
                for (index, scale) in [first,3-first].enumerated() {
                    let view = f.app.pet
                    let sprite = try require(art.sprite(physical: f.frame.physical, pixels: f.size*scale), "缺少实格")
                    view.display(sprite: sprite, frame: f.frame)
                    let rep = try require(view.bitmapImageRepForCachingDisplay(in: view.bounds), "没有主体绘图上下文")
                    view.cacheDisplay(in: view.bounds, to: rep)
                    let p = CGPoint(x: f.center.x+8, y: f.center.y)
                    try f.mouse(.leftMouseDown, p, after: 20)
                    try f.check(f.app.companion.press?.listen == true, "不同倍率没有按相同逻辑点命中")
                    if index == 0 {
                        try f.mouse(.leftMouseUp, p, after: 20)
                        try f.check(f.state.count == 1 && f.state.listening, "倍率折算后松手未接拍")
                        try f.run(200)
                    } else {
                        f.app.backingChanged()
                        try f.mouse(.leftMouseUp, p, after: 20)
                        try f.check(!f.state.active && !f.app.gesture.isDown && f.app.pet.cue == nil &&
                                    f.engine.life?.reward_left_ms == 0, "换倍率后继续结算原捕获")
                    }
                }
                print("backing source=\(first)x->\(3-first)x logical=96 offset=8 change=cancel")
            }
        }
    }
}
