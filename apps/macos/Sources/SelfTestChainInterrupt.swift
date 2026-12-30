import AppKit

extension SelfTest.ChainRun {
    func interrupt(_ rule: SelfTest.Route) throws {
        let area = app.desktop.displays[0]
        for command in ["menu","focus","scale","space","sleep","lock","cover","hide","chat",
                        "help","echo","example","pause","reduce","size","recover","walk","action"] {
            app.trigger(.sit)
            try ready()
            let hint = try show(rule)
            let mood = frame.mood
            func note(_ name: Notification.Name) { app.environmentChanged(Notification(name: name)) }
            switch command {
            case "menu":
                app.trackMenu(true)
                try check(!app.chain.visible && state?.phase == 0, "菜单未同步撤标")
                clock.advance(7000)
                app.trackMenu(false)
            case "focus": app.interruptInput()
            case "scale": app.backingChanged()
            case "space": note(NSWorkspace.activeSpaceDidChangeNotification)
            case "sleep", "lock", "hide":
                let names: [Notification.Name] = command == "sleep"
                    ? [NSWorkspace.willSleepNotification, NSWorkspace.didWakeNotification]
                    : command == "lock" ? [NSWorkspace.sessionDidResignActiveNotification,
                                           NSWorkspace.sessionDidBecomeActiveNotification]
                    : [NSApplication.didHideNotification, NSApplication.didUnhideNotification]
                note(names[0])
                try check(app.dormant && app.nextWake == nil && !app.chain.visible && state?.phase == 0,
                          "静默时仍有唤醒或残留提示")
                clock.advance(7100)
                app.advanceFrame()
                note(names[1])
            case "cover":
                source.cover = [PvWindow(id: 43, rect: app.desktop.flip(area.frame))]
                app.checkCoverage()
                try check(app.dormant && !app.chain.visible && app.nextWake == nil, "全屏未停表")
                source.cover = []
                app.checkCoverage()
            case "chat":
                app.showInteraction()
                try check(app.interaction != nil && !app.chain.visible, "聊天与提示重叠")
                app.interaction?.panel.onResign?()
            case "help":
                app.showProfile(.help)
                try check(app.profile != nil && !app.chain.visible, "帮助与提示重叠")
                app.profile?.panel.onDismiss?()
            case "echo":
                app.echo.open(origin: engine.epoch)
                try check(app.echo.panel != nil && !app.chain.visible, "鼓面与提示重叠")
                app.echo.close()
            case "example":
                app.proactive.preview()
                try check(app.proactive.view?.manual == true && !app.chain.visible, "示例与提示重叠")
                app.proactive.dismiss()
            case "pause": app.trigger(.pause); app.trigger(.resume)
            case "reduce": app.trigger(.reduceMotion); app.trigger(.normalMotion)
            case "size":
                app.trigger(size == 96 ? .size104 : .size96)
                app.trigger(size == 96 ? .size96 : .size104)
            case "recover": app.trigger(.recover); try face()
            case "walk": app.trigger(.walk)
            default: app.performMenuItem(0, origin: engine.epoch)
            }
            try check(!app.dormant && app.chain.deadline == nil && !app.chain.visible && state?.phase == 0 &&
                      engine.chain(PV_CHAIN_DISMISS, token: hint.token) == nil && !app.gesture.isDown &&
                      app.interaction == nil && app.profile == nil && frame.mood == mood, "\(command) 旧标复现、奖励或残留手势")
        }
        app.trigger(.sit)
        try ready()
        try begin(rule)
        app.interruptInput()
        try advance(rule.ms + 400)
        try check(!app.chain.visible && state?.phase == 0, "首段失焦后补亮")
        app.trigger(.sit)
        try ready()
        try show(rule)
        let ticket = try press(rule.at)
        app.interruptInput()
        clock.advance(501)
        app.settleClick(at: clock.uptime)
        try check(frame.event != rule.event && app.chain.pressing == nil &&
                  engine.commit(ticket) == PV_PACK_REJECTED, "失焦后兑现旧票")
        try show(rule)
        try mouse(.leftMouseDown, rule.at)
        try mouse(.leftMouseDown, rule.at)
        try mouse(.leftMouseUp, rule.at)
        try check(app.gesture.deadline == nil && !app.gesture.isDown && app.chain.pressing == nil,
                  "重复按下转移了配对票")
        try show(rule)
        let down = point(rule.at)
        try mouse(.leftMouseDown, rule.at)
        clock.advance(30)
        let moved = CGPoint(x: down.x + 40, y: down.y - 34)
        try suite.mouse(.leftMouseDragged, app, at: moved, atTime: clock.uptime)
        try check(app.gesture.dragging && frame.has(PV_FLAG_HELD) && !app.chain.visible &&
                  app.chain.pressing == nil, "拖动没有撤销票")
        app.cancelGesture()
        try check(app.gesture.deadline == nil && !app.gesture.isDown && state?.phase == 0,
                  "撤回抓取时补发结尾")
        try check(!app.panel.isVisible && !app.ticking && source.idleReads == 0 && NSApp.keyWindow == nil,
                  "中断过程悄悄采样或抢焦")
    }

    func support(_ rule: SelfTest.Route) throws {
        for loss in [false, true] {
            let rect = CGRect(x: 200, y: 395, width: 700, height: 310)
            source.ledges = [PvWindow(id: 7, rect: rect)]
            engine.drag(to: CGPoint(x: 478, y: rect.minY - suite.art.pack.foot(CGFloat(size)) + 3))
            engine.windows(source.ledges)
            engine.release(velocity: .zero)
            clock.advance(350)
            try check(engine.step(350) && engine.support == 7, "手放未附着虚构窗沿")
            app.render()
            app.trigger(.sit)
            try ready()
            let quiet = try suite.require(engine.life?.quiet_left_ms, "手放保护不可读")
            let start = time
            try show(rule)
            try advance(250)
            try check(quiet == 300000 && engine.life?.quiet_left_ms == quiet - UInt32(time-start) &&
                      engine.support == 7 && !frame.flying,
                      "手放保护 \(quiet)→\(engine.life?.quiet_left_ms ?? 0)，耗时 \(time-start) ms，承托 \(engine.support)")
            if loss { _ = try press(rule.at) }
            source.ledges = loss ? [] : [PvWindow(id: 7, rect: rect.offsetBy(dx: 36, dy: -12))]
            clock.advance(250)
            app.advanceFrame()
            try check(!app.chain.visible && state?.phase == 0 && frame.event != rule.event &&
                      app.gesture.pendingTouch == nil && (loss ? engine.support == 0 : engine.support == 7),
                      "窗沿移动或失撑后保留了配对资格")
            app.trigger(.recover)
            try face()
        }
    }
}

extension SelfTest {
    func chainReopen(_ role: Builtin, in temp: URL) throws {
        let file = temp.appendingPathComponent("chain-\(role.directory).sqlite3")
        let first = Route.routes(role)[0]
        let initial = try ChainRun(self, role: role, size: 104, left: false, storage: .single(file))
        defer { initial.app.stop() }
        let session = initial.app
        try enableTalk(session, idle: false)
        try selectTalk("保持静音", on: session)
        try initial.show(first)
        try initial.check(initial.source.idleReads == 0 && session.proactive.panel == nil, "保持静音时采样或开口")
        try selectTalk("保持静音", on: session)
        try initial.check(!session.chain.visible && initial.state?.phase == 0, "切换静音后保留旧标")
        try selectTalk("允许主动说话", on: session)
        try initial.show(first)
        let old = try require(initial.state?.token, "原代无提示票")
        let identity = try require(initial.engine.identity, "没有原始身份")
        let life = try require(initial.engine.life, "没有存档快照")
        session.stop()
        try initial.check(!session.chain.visible && !session.ticking, "退出后提示未关闭")
        let clock = initial.clock
        let restored = try Engine(art: art, storage: .single(file), uptime: { clock.uptime }, calendarClock: clock.calendar)
        let host = DesktopController(engine: restored, testDesktop: base, testSignals: initial.source.signals)
        host.start()
        defer { host.stop() }
        let after = try require(restored.life, "没有恢复生活快照")
        try expect(identity.instanceID == restored.identity?.instanceID && identity.packID == restored.identity?.packID &&
                   after.play_habit == life.play_habit && after.calm_habit == life.calm_habit &&
                   after.reward_left_ms == life.reward_left_ms && after.quiet_left_ms == life.quiet_left_ms &&
                   after.mood == life.mood && !host.chain.visible && restored.chainState?.phase == 0 &&
                   restored.chain(PV_CHAIN_DISMISS, token: old) == nil, "重建后复用了提示或丢失身份、习惯、冷却")
        // Reopening the same instance can retain its epoch. Its old
        // controller and its old hint token still have no authority.
        try expect(!session.accepts(identity.epoch) && restored.identity == identity &&
                   restored.chainState?.token == 0 && !host.ticking, "旧控制器仍有权限或重开更改了身份")
    }
}
