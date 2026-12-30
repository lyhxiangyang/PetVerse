import AppKit

extension SelfTest.LedgeFixture {
    func refuseMenus(_ proof: SelfTest.ManagementProof) throws {
        app.trigger(.recover)
        var stale: NSMenu?, nested: NSMenu?
        try app.withKeyboard(inMenuBar: false) { menu in
            stale = menu
            try check(app.nextWake == 12 && app.menuVisit?.offer == nil, "辅助时限错误或在地面预约跳跃")
            clock.advance(11_999)
            menu.performActionForItem(at: menu.indexOfItem(withTitle: "本地互动"))
        }
        try check(app.interaction != nil && app.menuVisit == nil, "11999 毫秒的有效动作被拒")
        app.closeInteraction()
        try app.withKeyboard(inMenuBar: true) { menu in
            let first = try suite.require(stale, "没有首轮操作")
            first.performActionForItem(at: first.indexOfItem(withTitle: "吹泡泡…"))
            app.menuDidClose(first)
            try check(app.menuVisit?.root === menu && app.menuVisit?.wantsBubble == false, "陈旧菜单取得新权限")
            clock.advance(12_000)
            menu.performActionForItem(at: menu.indexOfItem(withTitle: "击掌"))
        }
        try check(event != PV_EVT_INVITE_OFFER && app.bubble.panel == nil, "12000 毫秒未等定时器却接受动作")
        let old = try suite.require(stale, "前一轮菜单丢失")
        let start = frame, prior = app.lastPerformance
        try countSamples(proof, help: false, empty: true) {
            try suite.nativeMenu(app, bar: false) { root in
                nested = root
                let pause = try suite.require(root.item(withTitle: "暂停自主活动"), "缺少真目标")
                let selector = try suite.require(pause.action, "缺少管理 selector")
                for label in ["走几步","小跑几步","站起来","坐下","表演","洗脸","撑伞","击掌","吹泡泡…","学节奏…","向右跳"] {
                    let fake = NSMenuItem(title: label, action: selector, keyEquivalent: "")
                    fake.target = app
                    fake.representedObject = pause.representedObject
                    root.addItem(fake)
                    try check(NSApp.sendAction(selector, to: app, from: fake), "伪造项未到达真实目标")
                }
                let form = NSButton()
                try check(NSApp.sendAction(selector, to: app, from: form), "错类回调未到达入口")
                for item in old.items where item.action != nil {
                    item.isEnabled = true
                    try check(NSApp.sendAction(item.action!, to: app, from: item), "陈旧动作未送到目标")
                }
                try check(!app.pet.accessibilityPerformPress(), "管理期间误收身体辅助动作")
            }
            try check(!frame.poseChanged(since: start) && frame.input_stamp == start.input_stamp &&
                      frame.paused == 0 && app.lastPerformance == prior && app.profile == nil &&
                      app.bubble.panel == nil && app.echo.panel == nil && app.interaction == nil,
                      "管理路径接受伪造、错类或旧行为")
        }
        try app.withKeyboard(inMenuBar: false) { menu in
            let root = try suite.require(nested, "没有管理菜单样本")
            root.performActionForItem(at: root.indexOfItem(withTitle: "暂停自主活动"))
            let first = try suite.require(menu.item(withTitle: "击掌"), "没有框架操作")
            let action = try suite.require(first.action, "没有框架目标")
            let copy = try suite.require(first.copy() as? NSMenuItem, "复制选择失败")
            menu.addItem(copy)
            try check(NSApp.sendAction(action, to: app, from: copy), "复制项未到达目标")
            let chat = try suite.require(menu.item(withTitle: "本地互动"), "没有聊天入口")
            chat.representedObject = first.representedObject
            menu.performActionForItem(at: menu.index(of: chat))
        }
        try check(frame.paused == 0 && event != PV_EVT_INVITE_OFFER && app.interaction == nil,
                  "辅助接受旧管理、复制或串换条目")
        for reason in ["focus","display","space","sleep","hidden","occluded","tracking","escape","busy","resign"] {
            app.trigger(.recover)
            try app.withKeyboard(inMenuBar: false) { menu in
                let i = menu.indexOfItem(withTitle: "吹泡泡…")
                menu.performActionForItem(at: i)
                try check(app.menuVisit?.wantsBubble == true && app.bubble.panel == nil, "中断前未持有选择")
                switch reason {
                case "focus": app.interruptInput()
                case "display": app.updateDisplays(app.desktop)
                case "space": app.environmentChanged(Notification(name: NSWorkspace.activeSpaceDidChangeNotification))
                case "sleep": app.environmentChanged(Notification(name: NSWorkspace.willSleepNotification))
                case "hidden": app.environmentChanged(Notification(name: NSApplication.didHideNotification))
                case "occluded": app.updateVisibility(false)
                case "tracking":
                    try app.withMenu(inMenuBar: true) { _ in throw PetError.test("允许同时跟踪两个菜单") }
                case "escape": app.pet.cancelOperation(nil)
                case "busy": app.beginInput(); app.endInput()
                default: scene.input.gate = PV_PRO_BLOCKED; app.menuWillOpen(menu)
                }
                try check(app.menuVisit?.cancelled == true && !menu.items[i].isEnabled && app.nextWake == nil,
                          "中断后未同步撤销跟踪 \(reason)")
                menu.items[i].isEnabled = true
                menu.performActionForItem(at: i)
            }
            scene.input.gate = PV_PRO_UNAVAILABLE
            if reason == "occluded" { app.updateVisibility(true) }
            if reason == "sleep" { app.environmentChanged(Notification(name: NSWorkspace.didWakeNotification)) }
            if reason == "hidden" { app.environmentChanged(Notification(name: NSApplication.didUnhideNotification)) }
            try check(!app.dormant && !app.busy && app.bubble.panel == nil && app.menuVisit == nil,
                      "已撤销的选择在恢复后复活 \(reason)")
        }
        proof.passed.formUnion(["no_play","cancel","stale"])
    }

    func controlHandoff(_ proof: SelfTest.ManagementProof) throws {
        for reason in ["pending","press","busy","lost","hidden","closed"] {
            app.trigger(.recover)
            try suite.menu("手势帮助", on: app)
            let help = try suite.require(app.profile, "没有帮助")
            let request = try suite.require(help.view.onKeyboard, "没有意愿目标")
            var opened = 0
            app.replayOperations = { _ in opened += 1 }
            switch reason {
            case "busy": app.beginInput()
            case "lost": scene.input.gate = PV_PRO_BLOCKED
            case "hidden": app.updateVisibility(false)
            case "closed":
                try suite.helpKey(53, help.panel)
                try suite.menu("手势帮助", on: app)
            default:
                // Keep a genuine press/pending stream when invoking an old
                // action. The normal help view does not pass clicks through.
                try mouse(.leftMouseDown, body())
                try check(!app.gesture.isDown && app.profile?.view === help.view, "帮助期间身体点击穿透")
                try suite.helpKey(53, help.panel)
                try mouse(.leftMouseDown, body())
                if reason == "pending" { try mouse(.leftMouseUp, body()) }
                try check(reason == "press" ? app.gesture.isDown : app.gesture.deadline != nil, "没有按压或待决流")
            }
            request()
            if reason == "busy" { app.endInput() }
            if reason == "hidden" { app.updateVisibility(true) }
            scene.input.gate = PV_PRO_UNAVAILABLE
            app.replayOperations = nil
            if reason == "closed" {
                try check(app.profile != nil && app.profile?.view !== help.view, "陈旧目标关闭了新帮助")
            }
            app.profile?.panel.cancelOperation(nil)
            app.cancelGesture()
            try check(opened == 0 && app.menuVisit == nil && !app.busy, "资格失效仍进入辅助 \(reason)")
        }
    }
}

extension SelfTest {
    func menuTimers(in temp: URL) throws {
        let run = try CompanionRun(self, temp, seed: 4)
        defer { run.app.stop() }
        let app = run.app, scene = run.scene
        try menu("手势帮助", on: app)
        let request = try require(app.profile?.view.onKeyboard, "捕获反例缺少帮助回调")
        var opened = 0
        app.replayOperations = { _ in opened += 1 }
        app.watchCapture(true)
        request()
        app.watchCapture(false)
        app.replayOperations = nil
        try run.check(opened == 0 && app.menuVisit == nil && !app.busy, "捕获期间打开键盘列表")
        var expired: Timer?
        try app.withKeyboard(inMenuBar: false) { root in
            expired = scene.currentTimers.first
            try run.check(scene.next == scene.ms + 12_000 && scene.currentTimers.count == 1, "未排定独立过期回调")
            scene.clock.advance(12_000)
            try scene.fire()
            try run.check(app.menuVisit?.cancelled == true && root.items.allSatisfy { !$0.isEnabled } &&
                          scene.currentTimers.isEmpty, "过期未主动终止跟踪")
        }
        try app.withKeyboard(inMenuBar: true) { root in
            let before = scene.currentTimers.first
            expired?.fire()
            try run.check(before != nil && scene.currentTimers.first === before && app.menuVisit?.root === root &&
                          app.menuVisit?.cancelled == false, "旧时钟关闭了重新打开的菜单")
            root.performActionForItem(at: root.indexOfItem(withTitle: "学节奏…"))
            app.stop()
        }
        try run.check(app.dormant && app.echo.panel == nil && app.menuVisit == nil &&
                      scene.currentTimers.isEmpty && !app.panel.isVisible, "退出后迟到回调打开节奏")
    }
}
