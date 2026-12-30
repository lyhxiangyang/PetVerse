import AppKit

extension SelfTest.LedgeFixture {
    func blowStale() throws {
        var old: NSMenu?
        try app.withMenu(inMenuBar: left) { root in
            let games = try suite.require(root.item(withTitle: "一起玩")?.submenu, "缺少旧菜单")
            old = games
            try tick(12_000)
            let i = games.indexOfItem(withTitle: "吹泡泡…")
            try check(i >= 0 && !games.items[i].isEnabled && app.nextWake == nil, "旧菜单超时没有禁用")
            games.items[i].isEnabled = true
            games.performActionForItem(at: i)
        }
        try checkBlow(PV_BUBBLE_CLOSED)
        try app.withMenu(inMenuBar: !left) { root in
            old?.performActionForItem(at: 2)
            try check(app.menuVisit?.wantsBubble == false, "旧菜单取得新会话权限")
            let games = try suite.require(root.item(withTitle: "一起玩")?.submenu, "缺少菜单")
            games.performActionForItem(at: 2)
            app.interruptInput()
        }
        try checkBlow(PV_BUBBLE_CLOSED)
        let a = try openBlow()
        let stale = a.onCommand, close = a.onDismiss
        let epoch = engine.epoch
        try check(a.board.blow.accessibilityPerformPress(), "没有进入首轮")
        let first = a.turn
        a.performClose(nil)
        let b = try openBlow()
        let currentClose = b.onDismiss
        try check(b.turn.token != first.token && !a.board.blow.accessibilityPerformPress() &&
                  b.board.blow.accessibilityPerformPress(), "旧控件仍可输入或令牌复用")
        close?()
        try check(stale?(PV_BUBBLE_WIND, first) == false, "已关闭窗口的送风生效")
        func reject(_ origin: UInt64, _ token: UInt64, _ round: UInt32, _ op: UInt32, _ expected: Int32) throws {
            var out = try suite.require(blowState, "无法读取当前状态")
            let error = pv_bubble(engine.handle, origin, token, round, op, &out)
            try check(error == expected && out.token == 0 && out.round == 0 && out.phase == 0 &&
                      out.size_permille == 0 && out.flags == 0, "错误未清零或错误码不对 \(error) / \(expected)")
        }
        try reject(epoch, first.token, 0, PV_BUBBLE_CLOSE, PV_PACK_REJECTED)
        try reject(epoch, first.token, 1, PV_BUBBLE_WIND, PV_PACK_REJECTED)
        let waiting = b.turn
        try reject(epoch, waiting.token, 1, PV_BUBBLE_CLOSE, -1)
        try reject(epoch &+ 1, waiting.token, 1, PV_BUBBLE_WIND, PV_STALE_EPOCH)
        try checkBlow(PV_BUBBLE_WAIT_WIND, 1, 600)
        let end = SelfTest.BlowOutcome.script(role)[1].duration
        try tick(5000)
        try checkBlow(PV_BUBBLE_READY, 1, 0)
        try check(frame.next_ms == 12_000 - (5000 - 2400 - end) && event == PV_EVT_POSE_BASE,
                  "迟到补播或从回调时刻续命")
        try check(b.board.blow.accessibilityPerformPress(), "同面板无法开始第二轮")
        for op in [PV_BUBBLE_BEGIN, PV_BUBBLE_RELEASE, PV_BUBBLE_WIND, PV_BUBBLE_FIXED, PV_BUBBLE_RESET] {
            try reject(epoch, waiting.token, 1, op, PV_PACK_REJECTED)
            try check(b.onCommand?(op, waiting) == false, "旧轮次命令串轮 \(op)")
        }
        try checkBlow(PV_BUBBLE_WAIT_WIND, 2, 600)
        currentClose?()
        try checkBlow(PV_BUBBLE_CLOSED)
        let c = try openBlow()
        try tick(11_999)
        try checkBlow(PV_BUBBLE_IDLE, 0, 0)
        clock.advance(1)
        try check(!c.board.blow.accessibilityPerformPress(), "闲置截止重新吹泡")
        try checkBlow(PV_BUBBLE_CLOSED)
        proofs.insert("stale")
    }

    func blowInterrupts() throws {
        let desktop = app.desktop
        func note(_ name: Notification.Name) { app.environmentChanged(Notification(name: name)) }
        for kind in ["esc","button","mouse","ime","cancel","space","backing","sleep","lock",
                     "hide","occluded","display","pause","focus","menu","chat","size","cover"] {
            app.trigger(.recover)
            let panel = try openBlow()
            clock.advance(1)
            try blowKey(49)
            try checkBlow(PV_BUBBLE_BLOWING, 1)
            let button = panel.board.blow
            let captured = panel.turn
            let callback = panel.onCommand
            switch kind {
            case "esc": try blowKey(53, equivalent: true)
            case "button": try check(panel.board.close.accessibilityPerformPress(), "持有时关闭不可用")
            case "mouse":
                clock.advance(1)
                try blowMouse(.leftMouseDown, panel.board.close)
            case "ime":
                button.setMarkedText("pao", selectedRange: NSRange(location: 3, length: 0),
                                     replacementRange: NSRange(location: NSNotFound, length: 0))
            case "cancel": panel.cancelOperation(nil)
            case "space": note(NSWorkspace.activeSpaceDidChangeNotification)
            case "backing": app.backingChanged()
            case "display":
                app.updateDisplays(Desktop(top: 0, displays: []))
                try check(app.dormant && !app.ticking && app.nextWake == nil, "无显示器仍在唤醒")
                app.updateDisplays(desktop)
            case "hide", "lock", "sleep":
                let pair: [Notification.Name] = kind == "hide"
                    ? [NSApplication.didHideNotification, NSApplication.didUnhideNotification]
                    : kind == "lock" ? [NSWorkspace.sessionDidResignActiveNotification,
                                        NSWorkspace.sessionDidBecomeActiveNotification]
                    : [NSWorkspace.willSleepNotification, NSWorkspace.didWakeNotification]
                note(pair[0])
                try check(app.dormant && app.nextWake == nil && app.bubble.panel == nil, "中断没有停表")
                clock.advance(20_000)
                note(pair[1])
            case "occluded": app.updateVisibility(false); app.updateVisibility(true)
            case "pause":
                app.trigger(.pause)
                try check(!app.bubble.canOpen && app.nextWake == nil, "暂停时仍能开局或继续唤醒")
                app.trigger(.resume)
            case "focus": panel.resignKey()
            case "menu": try mouse(.rightMouseDown, body())
            case "chat": app.showInteraction(); app.closeInteraction()
            case "size": app.trigger(size == 96 ? .size104 : .size96); app.trigger(size == 96 ? .size96 : .size104)
            default:
                app.updateDisplays(suite.base)
                app.trigger(.recover)
                let replacement = try openBlow()
                scene.rows = [PvWindow(id: 70, rect: suite.base.flip(suite.base.displays[0].frame))]
                app.checkCoverage()
                try check(app.dormant && !replacement.acceptsInput && app.nextWake == nil, "全屏遮挡未收起")
                scene.rows = []
                app.checkCoverage()
                app.updateDisplays(desktop)
            }
            try checkBlow(PV_BUBBLE_CLOSED)
            try check(!button.isHighlighted && !panel.acceptsInput && panel.contentView == nil &&
                      callback?(PV_BUBBLE_RELEASE, captured) == false &&
                      !CharacterPack.bubbleEvents.contains(frame.event) && NSApp.keyWindow == nil,
                      "\(kind) 取消变成释放、未清捕获或迟到回调越界")
        }
        app.trigger(.recover)
        try place([wide], center: 500, top: 360)
        let attached = try openBlow()
        let before = engine.life?.quiet_left_ms
        try check(before == 300_000 && attached.board.blow.accessibilityPerformPress(), "手放保护禁止手动玩法")
        try tick(250)
        try check(engine.life?.quiet_left_ms == 299_750 && engine.support == 1 && app.bubble.panel === attached,
                  "承托采样误关玩法或缩短保护")
        scene.rows = []
        try tick(250)
        try checkBlow(PV_BUBBLE_CLOSED)
        try check(frame.flying && engine.support == 0, "失撑未立即撤场")
        app.trigger(.recover)
        proofs.insert("interrupt")
    }
}
