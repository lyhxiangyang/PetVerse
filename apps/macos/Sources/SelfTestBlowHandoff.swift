import AppKit

extension SelfTest.ChainRun {
    func blowDuringHint() throws {
        let hint = try show(SelfTest.Route.routes(role)[left ? 1 : 0])
        let mood = frame.mood
        try app.withMenu(inMenuBar: left) { root in
            let games = try suite.require(root.item(withTitle: "一起玩")?.submenu, "接龙时缺少玩法菜单")
            let i = games.indexOfItem(withTitle: "吹泡泡…")
            try check(i >= 0 && games.items[i].isEnabled && !app.chain.visible && state?.phase == 0,
                      "菜单未撤销接龙或错误禁止吹泡泡")
            games.performActionForItem(at: i)
        }
        let board = try suite.require(app.bubble.panel?.board, "接龙退出后未打开泡泡")
        try check(board.blow.accessibilityPerformPress() && !app.chain.visible && app.chain.deadline == nil &&
                  engine.chain(PV_CHAIN_DISMISS, token: hint.token) == nil, "旧接龙仍可操作")
        app.bubble.close()
        try check(frame.mood == mood && state?.phase == 0 && !app.chain.visible, "旧提示重现或误奖励")
        try privacy()
    }
}

extension SelfTest.LedgeFixture {
    func blowHandoff() throws {
        for resignFirst in [false, true] {
            for script in SelfTest.BlowOutcome.script(role) {
                let panel = try openBlow()
                let view = panel.board
                try check(view.blow.accessibilityPerformPress(), "无法重现结局")
                if script.lift { try check(view.wind.accessibilityPerformPress(), "无法送风") }
                else { try tick(2400) }
                let visible = app.pet.displayed
                let point = try body()
                try check(visible.event == script.event && visible.zone_set == 0 &&
                          visible.has(PV_FLAG_TAPPABLE), "闭幕画面不可按")
                let hole = CGPoint(x: frame.x + 0.5, y: frame.y + 0.5)
                try mouse(.leftMouseDown, hole)
                try check(app.bubble.panel === panel && !app.gesture.isDown, "透明角吞掉点击或撤窗")
                if resignFirst {
                    // Deliberately let the injected clock move. Even one
                    // positive step after CLOSE would destroy dismissed_bubble.
                    panel.resignKey()
                    try checkBlow(PV_BUBBLE_CLOSED)
                    clock.advance(45)
                    try check(app.pet.displayed.event == visible.event && frame.event == PV_EVT_POSE_BASE &&
                              app.pet.tile == visible.tile, "失焦抢先换了命中原画")
                }
                try mouse(.leftMouseDown, point)
                if !resignFirst { panel.resignKey() }
                try checkBlow(PV_BUBBLE_CLOSED)
                try check(app.gesture.isDown && frame.input_stamp == visible.input_stamp,
                          "撤窗作废按下票")
                try mouse(.leftMouseUp, point, delay: 30)
                let ticket = try suite.require(app.gesture.pendingTouch, "闭幕按下取票失败，先失焦 \(resignFirst)")
                let deadline = try suite.require(app.gesture.deadline, "闭幕单击没有等待双击")
                app.settleClick(at: deadline)
                try check(event == PV_EVT_TOUCH_PAT && engine.commit(ticket) == PV_PACK_REJECTED,
                          "闭幕单击被吞、错用底姿分区或允许重复提交")
                app.trigger(.recover)
            }
        }
        let first = try openBlow()
        let p = try body()
        for clicks in 1...2 {
            clock.advance(50)
            try suite.mouse(.leftMouseDown, app, at: p, clicks: clicks, atTime: clock.uptime)
            try suite.mouse(.leftMouseUp, app, at: p, clicks: clicks, atTime: clock.uptime)
        }
        try check(!first.acceptsInput && app.interaction != nil && app.gesture.pendingTouch == nil &&
                  !app.bubble.canOpen, "泡泡吞掉原双击或同时聊天")
        app.closeInteraction()
        app.trigger(.recover)
        try openBlow()
        let drag = try body()
        try mouse(.leftMouseDown, drag)
        try mouse(.leftMouseDragged, CGPoint(x: drag.x + 26, y: drag.y - 36), delay: 30)
        try check(frame.has(PV_FLAG_HELD) && app.gesture.dragging && app.bubble.panel == nil, "抓取未抢占")
        app.cancelGesture()
        app.trigger(.recover)
        // A completed panel, including its callback closures, cannot act
        // on a new menu, a different active game or a later character.
        let panel = try openBlow()
        app.echo.open(origin: engine.epoch)
        app.proactive.preview()
        try mouse(.mouseMoved, body())
        try tick(800)
        try check(app.bubble.panel === panel && app.echo.panel == nil && app.proactive.panel == nil &&
                  app.hoverPoint == nil && !app.handVisible && !frame.has(PV_FLAG_HOVER_ELIGIBLE) &&
                  !app.chain.visible, "鼓面、读屏示例或悬停抢占泡泡")
        panel.cancelOperation(nil)
        app.echo.open(origin: engine.epoch)
        app.bubble.open(origin: engine.epoch)
        try check(app.bubble.panel == nil && app.echo.panel != nil && !app.bubble.canOpen, "泡泡抢占鼓面")
        app.echo.close()
        app.trigger(.recover)
        proofs.insert("exclusive")
    }

    func blowCompact() throws {
        let previous = app.desktop
        func resize(_ width: Int, _ height: Int) {
            let area = CGRect(x: -width, y: 0, width: width, height: height)
            let display = Desktop.Display(id: 4, frame: area, usable: area)
            app.updateDisplays(Desktop(top: CGFloat(height), displays: [display]), recover: true)
        }
        resize(247, 640)
        app.bubble.open(origin: engine.epoch)
        try check(!app.bubble.canOpen && app.bubble.panel == nil, "工作区过窄仍然抢焦点")
        resize(248, 260)
        try check(!app.bubble.canOpen, "面板可以遮挡宠物")
        resize(248, 640)
        let compact = try openBlow()
        try check(compact.frame.width == 248 && compact.frame.maxX <= 0, "紧凑布局越界")
        try boardImage("compact", compact: true)
        try check(compact.board.blow.accessibilityPerformPress(), "紧凑面板无法吹泡泡")
        try boardImage("compact-wind", compact: true)
        clock.advance(1)
        try blowMouse(.leftMouseDown, compact.board.close)
        try blowMouse(.leftMouseUp, compact.board.close)
        try checkBlow(PV_BUBBLE_CLOSED)
        app.updateDisplays(previous, recover: true)
    }
}
