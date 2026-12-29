import AppKit

extension SelfTest.PlayFixture {
    func testEdges(save: Bool) throws {
        let area = app.desktop.flip(test.base.displays[0].usable)
        let stem = star ? "star" : "qingya"
        let first: UInt32 = star ? 12 : 47
        func real(_ event: UInt32, _ code: UInt32, right: Bool, name: String? = nil) throws -> Data {
            try check(frame.has(PV_FLAG_EDGE) && !frame.has(PV_FLAG_TRANSITION) && frame.event == event &&
                      frame.action == code && app.pet.facingLeft == right, "贴边方向、动作或原格不符")
            let rep = try test.capturePose(app)
            let png = try test.require(rep.representation(using: .png, properties: [:]), "贴边实绘失败")
            if let name, save && !right { try test.write(rep, "roam/\(stem)-\(name)") }
            return png
        }
        for right in [false, true] {
            let edge = right ? area.maxX - frame.size : area.minX
            app.trigger(.recover)
            try grab(edge, 260)
            try move(edge, 260, after: 80, up: true)
            try check(frame.event == PV_EVT_PLACE_SIDE, "没有轻放侧边提示")
            try tick(125)
            let peek = try real(PV_EVT_EDGE_PEEK, first, right: right)
            try tick(375)
            let other = try real(PV_EVT_EDGE_PEEK, first, right: right)
            try check(other != peek && frame.x == edge, "探头没有换帧或偏离边缘")
            try tick(1499)
            try check(frame.event == PV_EVT_EDGE_PEEK && frame.y == 260, "未满 2 秒提前爬降")
            try tick(1)
            let grip = try real(PV_EVT_EDGE_CLIMB, first + 1, right: right)
            let y = frame.y
            try tick(50)
            try check(frame.y == y, "缺少抓稳")
            try tick(290)
            let step = try real(PV_EVT_EDGE_CLIMB, first + 1, right: right, name: "climb")
            let next = frame.y
            try tick(333)
            try check(grip != step && frame.x == edge && y < next && next < frame.y, "没有交替换握并逐级下降")
            for _ in 0..<500 where frame.event == PV_EVT_EDGE_CLIMB { try tick(Int(frame.next_ms)) }
            try check(frame.event == PV_EVT_LAND_CLIMB && frame.y == area.maxY - frame.size, "爬降没有落地")
            _ = try test.capturePose(app)

            // Both top corners must select the hook, even at a side edge.
            app.trigger(.recover)
            try grab(edge, area.minY + 5)
            try move(edge, area.minY + 5, after: 80, up: true)
            try check(frame.event == PV_EVT_PLACE_TOP, "顶角未优先抓顶")
            try tick(125)
            let hang = try real(PV_EVT_EDGE_HANG, first + 2, right: right)
            try tick(250)
            let shifted = try real(PV_EVT_EDGE_HANG, first + 2, right: right, name: "hang")
            try check(hang != shifted && frame.y == area.minY, "悬挂没有换帧或脱离顶边")
            try tick(3624)
            try check(frame.event == PV_EVT_EDGE_HANG, "未满 4 秒提前松手")
            try tick(1)
            try check(frame.event == PV_EVT_EDGE_HANG_DROP && frame.flying, "挂满 4 秒未松手")
            _ = try test.capturePose(app)
        }
        app.trigger(.recover)
        try grab(400, area.minY)
        app.cancelGesture()
        try check(!frame.has(PV_FLAG_EDGE) && frame.flying && !app.gesture.isDown, "捕获丢失误贴边")
        for mode in [PetEvent.pause, .reduceMotion] {
            app.trigger(.recover)
            app.trigger(mode)
            try grab(0, 260)
            try move(0, 260, after: 80, up: true)
            try tick(181)
            try check(!frame.has(PV_FLAG_EDGE), "暂停或减弱仍贴边")
            app.trigger(mode == .pause ? .resume : .normalMotion)
        }
    }
}
