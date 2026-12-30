import AppKit

extension SelfTest.LedgeFixture {
    func keyActions(_ proof: SelfTest.ManagementProof) throws {
        for (key, title) in [(UInt16(36),"吹泡泡…"),(UInt16(49),"学节奏…"),(UInt16(76),"本地互动")] {
            app.trigger(.recover)
            try suite.nativeMenu(app, bar: key == 49) {
                $0.performActionForItem(at: $0.indexOfItem(withTitle: "手势帮助"))
            }
            let help = try suite.require(app.profile, "管理未打开帮助")
            let action = try suite.require(help.view.onKeyboard, "键盘按钮未绑定")
            let button = try suite.require(help.view.keyboard, "没有操作按钮")
            try suite.helpKey(48, help.panel)
            var result: Result<Void, Error>?
            app.replayOperations = { [unowned self] menu in
                result = Result {
                    try self.check(self.app.profile == nil && !help.panel.isVisible &&
                                   help.view.onKeyboard == nil && self.app.busy &&
                                   !self.app.panel.canBecomeKey && !self.app.panel.canBecomeMain &&
                                   self.app.panel.styleMask.contains(.nonactivatingPanel) &&
                                   self.app.menuVisit?.opened == self.clock.uptime &&
                                   self.app.menuVisit?.keyboard == true && menu.delegate === self.app &&
                                   self.app.menuVisit?.root === menu, "帮助和辅助窗口重叠、抢焦或起点不新鲜")
                    let rows = ["本地互动","摸一摸","击掌","吹泡泡…","学节奏…","向左跳","向右跳"]
                    try self.check(menu.items.map(\.title) == rows && menu.items.allSatisfy {
                        $0.submenu == nil && $0.target === self.app && $0.action != nil &&
                        $0.isEnabled == !$0.title.hasSuffix("跳")
                    }, "正式辅助能力或顺序错误 \(menu.items.map(\.title))")
                    proof.snapshots[self.prefix + "-operations"] = self.suite.menuRows(menu)
                    let active = self.app.menuVisit
                    action()
                    try self.check(!button.accessibilityPerformPress() && self.app.menuVisit === active,
                                   "旧帮助动作覆盖当前操作")
                    let i = menu.indexOfItem(withTitle: title)
                    if key == 49 { menu.delegate?.menuDidClose?(menu) }
                    menu.performActionForItem(at: i)
                    menu.performActionForItem(at: menu.indexOfItem(withTitle: "击掌"))
                    try self.check(self.app.interaction == nil && self.app.echo.panel == nil &&
                                   self.app.bubble.panel == nil && self.event != PV_EVT_INVITE_OFFER,
                                   "原生跟踪返回前开了面板或重复派发")
                }
            }
            try suite.helpKey(key, help.panel, equivalent: key == 49)
            app.replayOperations = nil
            try suite.require(result, "键盘选择没有进入原生列表").get()
            switch key {
            case 36:
                let panel = try suite.require(app.bubble.panel, "未进入吹泡泡")
                try check(panel.firstResponder === panel.board.blow && panel.board.blow.accessibilityPerformPress() &&
                          panel.board.wind.accessibilityPerformPress() && event == PV_EVT_BUBBLE_LIFT,
                          "吹气面板焦点或辅助动作错误")
                clock.advance(1)
                try blowKey(53, equivalent: true)
                try check(app.bubble.panel == nil, "Esc 未关闭吹泡泡")
                proof.passed.insert("bubble")
            case 49:
                let panel = try suite.require(app.echo.panel, "未进入学节奏")
                try check(panel.firstResponder === app.echo.view?.drum &&
                          engine.echoState?.phase == PV_ECHO_LISTENING && !panel.isVisible,
                          "节奏面板焦点或阶段错误")
                panel.cancelOperation(nil)
                try check(app.echo.panel == nil, "未关闭学节奏")
                proof.passed.insert("rhythm")
            default:
                try check(app.interaction != nil && event == PV_EVT_CHAT_OPEN, "没有进入本地互动")
                app.closeInteraction()
            }
            try check(!app.busy && app.menuVisit == nil && !NSApp.isActive && NSApp.keyWindow == nil,
                      "面板关闭后残留会话或改变实际前台")
        }
        app.trigger(.recover)
        let reward = engine.life?.reward_left_ms
        try suite.keyboardItem("摸一摸", on: app)
        try check(event == PV_EVT_TOUCH_PAT && engine.life?.reward_left_ms == reward, "辅助触碰模拟实体奖励")
        proof.passed.insert("keyboard")
    }

    func invitations(_ proof: SelfTest.ManagementProof) throws {
        let opens = role == .starmoon ? 417 : 360, closes = role == .starmoon ? 3300 : 3360
        func offer(_ ms: Int) throws {
            app.trigger(.recover)
            try suite.keyboardItem("击掌", on: app, bar: ms == opens)
            try check(event == PV_EVT_INVITE_OFFER && app.lastPerformance == 0 && !app.pet.awaitingHighFive,
                      "发起失败、下标错误或立即可接")
            try tick(ms)
            let enabled = ms >= opens && ms < closes
            try check(app.pet.displayed.awaitingHighFive == enabled && frame.awaitingHighFive == enabled &&
                      app.pet.displayed.input_stamp == frame.input_stamp &&
                      (app.pet.accessibilityValue() != nil) == enabled, "举手标志或读屏提示与窗口不符")
            print("invite \(prefix) ms=\(ms) event=\(event) cell=\(frame.tile) CAN_ACCEPT=\(enabled)")
        }
        try offer(opens - 1)
        try app.withKeyboard(inMenuBar: false) { menu in
            try check(menu.item(withTitle: "回应击掌") == nil && menu.item(withTitle: "摸一摸")?.isEnabled == true,
                      "未举手就要求接掌")
            clock.advance(1)
            menu.performActionForItem(at: menu.indexOfItem(withTitle: "摸一摸"))
        }
        try check(event == PV_EVT_INVITE_OFFER && frame.awaitingHighFive, "早到的抚摸变成接掌")
        try offer(opens)
        try check(app.pet.accessibilityPerformPress() && event == PV_EVT_INVITE_HIT && app.interaction == nil,
                  "宠物读屏按钮未直达击掌")
        try offer(closes - 1)
        try app.withKeyboard(inMenuBar: true) { menu in
            try check(menu.item(withTitle: "摸一摸") == nil &&
                      menu.item(withTitle: "回应击掌")?.isEnabled == true, "举手时菜单语义错误")
            menu.performActionForItem(at: menu.indexOfItem(withTitle: "回应击掌"))
            clock.advance(1) // Late even without an animation or timeout timer.
        }
        try check(event == (role == .starmoon ? PV_EVT_INVITE_OFFER : PV_EVT_INVITE_TIMEOUT) &&
                  !frame.awaitingHighFive, "过期接掌被续时或降级为摸一摸")
        try offer(closes)
        try app.withKeyboard(inMenuBar: false) { menu in
            try check(menu.item(withTitle: "回应击掌") == nil, "结束后仍有回应项")
        }
        try offer(opens)
        try suite.keyboardItem("回应击掌", on: app)
        try check(event == PV_EVT_INVITE_HIT, "有效键盘接掌未命中")
        try offer(closes - 1)
        let p = try body()
        try mouse(.leftMouseDown, p)
        try mouse(.leftMouseUp, p)
        let deadline = try suite.require(app.gesture.deadline, "直接单击没有等待双击")
        app.settleClick(at: deadline)
        try check(event == PV_EVT_INVITE_HIT && app.menuVisit == nil, "末毫秒实体命中被误换为普通摸摸")
        try offer(opens)
        try app.withKeyboard(inMenuBar: false) { menu in
            menu.performActionForItem(at: menu.indexOfItem(withTitle: "回应击掌"))
            app.interruptInput()
        }
        try check(event != PV_EVT_INVITE_HIT && event != PV_EVT_TOUCH_PAT, "失焦后仍提交过期击掌")
        proof.passed.insert("invite")
    }
}
