import AppKit

extension SelfTest {
    private func checkCompactMemory(_ r: DeskRun, page: DesktopController.Surface<DeskBook>) throws {
        let view = page.view, panel = page.panel
        let memory = try require(view.memory, "记忆开关不见了")
        let close = try require(view.controls.last, "缺少关闭")
        let labels = view.subviews.compactMap { $0 as? NSTextField }
        let children = view.accessibilityChildren() ?? []
        for line in ["本机记录互动次数、偏好更正和纪念进度。", "停用会清除记忆，保留收藏。", "不开启也能照常陪伴和探索。"] {
            let label = try require(labels.first { $0.stringValue == line }, "缺少记忆说明 \(line)")
            let cell = try require(label.cell, "缺少记忆说明读屏项")
            try r.check(!label.isHidden && !label.isAccessibilityHidden() && cell.accessibilityRole() == .staticText &&
                        children.contains { ($0 as AnyObject) === cell } && label.accessibilityValue() == line &&
                        label.intrinsicContentSize.width <= label.frame.width &&
                        label.intrinsicContentSize.height <= label.frame.height, "记忆说明读屏不符或截断 \(line)")
        }
        let attached = view.controls.filter { $0.superview === view }
        let detached = view.controls.filter { $0.superview == nil }
        try r.check(view.bounds.height == 204 && panel.frame.size == view.bounds.size &&
                    attached == [memory, close] && memory.nextKeyView === close && close.nextKeyView === memory &&
                    detached.count == 5 && detached.allSatisfy {
                        $0.window == nil && !$0.isEnabled && $0.isHidden && $0.isAccessibilityHidden()
                    } && view.counts.first?.superview == nil &&
                    !view.subviews.compactMap({ $0 as? NSTextField }).contains { $0.stringValue == "更正偏好" },
                    "未授权面板残留记忆行、读屏子项、焦点或禁用控件")
        for key in detached {
            let point = CGPoint(x: key.frame.midX, y: key.frame.midY)
            try r.check(view.hitTest(view.convert(point, to: view.superview)) !== key,
                        "收起的按钮仍有命中")
        }
        try r.check(panel.firstResponder === memory, "收起后焦点未回到记忆开关")
        try helpKey(48, panel)
        try r.check(panel.firstResponder === close, "未授权时 Tab 到达隐藏控件")
        try helpKey(48, panel, shift: true)
        try r.check(panel.firstResponder === memory, "未授权时 Shift-Tab 无法返回")
    }

    private func checkSimpleSettings(_ r: DeskRun, role: Builtin) throws {
        for bar in [false, true] {
            try r.app.withMenu(inMenuBar: bar) { root in
                _ = try checkManagement(root, r.app, bar: bar)
                let menu = try require(root.item(withTitle: "设置")?.submenu, "无设置菜单")
                let excluded = ["桌面陪伴", "安静陪伴", "日常小事", "回应桌面变化", "本地探索"]
                @MainActor func inspect(_ items: [NSMenuItem]) throws {
                    for item in items {
                        try r.check(!excluded.contains(item.title) && !excluded.contains(item.accessibilityLabel() ?? ""),
                                    "仍有行为开关或快捷入口 \(item.title)")
                        if let submenu = item.submenu { try inspect(submenu.items) }
                    }
                }
                try inspect(root.items)
                let rows = menu.items.filter { !$0.isSeparatorItem }
                try r.check(rows.suffix(2).allSatisfy { $0.keyEquivalent.isEmpty && $0.submenu == nil },
                            "收藏或记忆仍藏有快捷键或行为清单")
                deskProof.extra["settings-\(role.directory)-\(bar ? "bar" : "context")"] = rows.map(\.title)
            }
        }
    }

    func checkDeskMemory(in temp: URL, role: Builtin) throws {
        for size in [96, 104] {
            let file = temp.appendingPathComponent(UUID().uuidString + ".sqlite3")
            let width = size == 96 ? 1200 : 308
            var trace = [[UInt32]]()
            var savedAt: Int64 = 0
            let allowed = PV_DESK_DEFAULT | PV_DESK_MEMORY
            func values(_ state: PvDesktopState) -> [UInt32] {
                [state.options, state.calm, state.play, state.correction]
            }
            do {
                let r = try DeskRun(self, file: file, size: size, width: width)
                defer { r.app.stop() }
                try r.run(1100)
                try r.tap()
                try r.run(800)
                try r.check(values(r.state) == [PV_DESK_DEFAULT,0,0,0] &&
                            r.app.desk.displayPreference == PV_DESK_AUTO, "未经同意已记录或展示")
                trace.append(values(r.state))
                try r.check(r.engine.desk(PV_DESK_SET, arg: allowed | PV_DESK_SHARE) != PV_PACK_OK &&
                            values(r.state) == trace[0], "一次操作同时授予记忆和展示")
                try checkSimpleSettings(r, role: role)
                let page = try openDeskBook(r, page: .memory)
                try checkCompactMemory(r, page: page)
                try bookImages(page.view, name: "memory-compact-\(role.directory)-\(size)")
                let consent = try require(page.view.memory, "缺少记忆开关")
                let display = try require(page.view.share, "缺少单独展示开关")
                try r.check(consent.state == .off && !display.isEnabled && display.state == .off &&
                            page.view.correction.allSatisfy { !$0.isEnabled } &&
                            page.panel.firstResponder === consent, "初始授权或键盘焦点错误")
                let stale = page.view.action
                try helpKey(49, page.panel, equivalent: true)
                try r.check(r.state.options == allowed && r.state.calm == 0 && display.isEnabled &&
                            display.state == .off && r.app.desk.displayPreference == PV_DESK_AUTO &&
                            page.view.bounds.height == 386 && page.panel.frame.size == page.view.bounds.size &&
                            r.app.display?.usable.contains(page.panel.frame) == true &&
                            page.view.controls.allSatisfy { $0.superview === page.view && !$0.isHidden } &&
                            !display.isAccessibilityHidden(), "同意后未展开，自动授权展示或回填旧互动")
                try bookImages(page.view, name: "memory-private-\(role.directory)-\(size)")
                try helpKey(48, page.panel, equivalent: true)
                try r.check(page.panel.firstResponder === display, "Tab 没有到达展示设置")
                try helpKey(48, page.panel, shift: true)
                try r.check(page.panel.firstResponder === consent, "直接 Shift-Tab 没有回到记忆开关")
                try helpKey(49, page.panel, repeatKey: true)
                try r.check(r.state.options == allowed && consent.state == .on, "按住空格反复切换授权")
                try helpKey(53, page.panel)
                stale?(.consent(PV_DESK_SHARE, true))
                try r.check(r.state.options == allowed && r.app.book == nil, "旧面板能授权展示")
                try r.run(5200)
                try r.tap()
                try r.run(800)
                try r.check(r.state.calm == 1 && r.state.play == 0 && r.state.preference == PV_DESK_AUTO,
                            "首次有效抚摸没有记录或被当成长久偏好 \(values(r.state))")
                try r.tap()
                try r.run(800)
                try r.check(r.state.calm == 1, "连续点按在合并窗内重复计数")
                trace.append(values(r.state))
                let update = try openDeskBook(r, page: .memory)
                let share = try require(update.view.share, "缺少展示按钮")
                try r.check(share.title == "允许在气泡中提起这些记忆" && share.accessibilityLabel() == share.title &&
                            share.state == .off, "展示授权按钮文案、辅助名称或默认状态不符")
                share.performClick(nil)
                try r.check(r.state.options == allowed | PV_DESK_SHARE && r.state.correction == PV_DESK_AUTO,
                            "独立开启展示失败")
                update.view.correction[2].performClick(nil)
                try r.check(r.state.correction == PV_DESK_PLAY && r.state.preference == PV_DESK_PLAY &&
                            r.app.desk.displayPreference == PV_DESK_PLAY && r.state.calm == 1 &&
                            r.state.play == 0 && update.view.correction[2].state == .on, "更正未生效或伪造经历")
                trace.append(values(r.state))
                try bookImages(update.view, name: "memory-\(role.directory)-\(size)")
                try sendButtonAction(try require(update.view.controls.last, "缺少记忆关闭键"))
                try r.check(r.app.book == nil && values(r.state) == trace[2], "关闭窗口改变了授权、记忆或更正")
                let escape = try openDeskBook(r, page: .memory)
                try helpKey(53, escape.panel, equivalent: true)
                try r.check(r.app.book == nil && values(r.state) == trace[2], "Esc 改变了授权、记忆或更正")
                // Exercise stored non-default masks directly. No menu
                // exposes the four autonomous features as preferences.
                for flag in [PV_DESK_QUIET, PV_DESK_DAILY, PV_DESK_ENV, PV_DESK_TRIPS] {
                    var changed = trace[2]
                    changed[0] ^= flag
                    try r.check(r.app.desk.change(PV_DESK_SET, arg: changed[0], origin: r.engine.epoch) &&
                                values(r.state) == changed, "底层开关改变了其他设置、授权或记忆")
                    try r.check(r.app.desk.change(PV_DESK_SET, arg: trace[2][0], origin: r.engine.epoch) &&
                                values(r.state) == trace[2], "底层非默认设置没有恢复")
                }
                let visible = try openDeskBook(r, page: .memory)
                r.app.environmentChanged(Notification(name: NSWorkspace.sessionDidResignActiveNotification))
                try r.check(r.app.book == nil && visible.panel.contentView == nil &&
                            visible.view.controls.allSatisfy { !$0.isEnabled }, "会话失活后仍显示记忆")
                r.app.environmentChanged(Notification(name: NSWorkspace.sessionDidBecomeActiveNotification))
                savedAt = r.source.clock.unixMS
            }
            do {
                let other = try DeskRun(self, file: temp.appendingPathComponent(UUID().uuidString + ".sqlite3"))
                defer { other.app.stop() }
                try other.check(values(other.state) == trace[0] && other.state.preference == PV_DESK_AUTO,
                                "同角色另一个体读到了其他记忆")
                let r = try DeskRun(self, file: file, size: size, width: width, unix: savedAt + 2000)
                defer { r.app.stop() }
                try r.check(values(r.state) == trace[2] && r.app.desk.displayPreference == PV_DESK_PLAY,
                            "同版重开丢失更正")
                trace.append(values(r.state))
                let page = try openDeskBook(r, page: .memory)
                let memory = try require(page.view.memory, "没有撤销记忆入口")
                let display = try require(page.view.share, "没有撤销展示入口")
                display.performClick(nil)
                try r.check(r.state.options == allowed && r.state.correction == PV_DESK_PLAY &&
                            r.app.desk.displayPreference == PV_DESK_AUTO, "停止展示删除了记录或仍在展示")
                display.performClick(nil)
                try r.check(page.panel.makeFirstResponder(display), "无法聚焦展示控件")
                memory.performClick(nil)
                try checkCompactMemory(r, page: page)
                try r.check(values(r.state) == trace[0] && !display.isEnabled && r.state.preference == PV_DESK_AUTO,
                            "撤销后未清除计数、展示与更正")
                trace.append(values(r.state))
                memory.performClick(nil)
                try helpKey(53, page.panel, equivalent: true)
                for n in 1...3 {
                    try r.run(5300)
                    try r.tap()
                    try r.run(800)
                    try r.check(r.state.calm == n && r.state.preference == (n < 3 ? PV_DESK_AUTO : PV_DESK_CALM) &&
                                r.app.desk.displayPreference == PV_DESK_AUTO, "重复经历、最低门槛或单独展示边界不符")
                }
                let forget = try openDeskBook(r, page: .memory)
                let clear = try require(forget.view.forget, "没有删除记忆入口")
                forget.view.correction[2].performClick(nil)
                forget.view.correction[0].performClick(nil)
                try r.check(r.state.preference == PV_DESK_CALM && r.state.correction == 0, "取消更正未恢复观察结果")
                clear.performClick(nil)
                try r.check(r.state.calm == 3, "确认前已经删除记忆")
                clear.performClick(nil)
                try r.check(values(r.state) == [allowed,0,0,0] && r.state.preference == PV_DESK_AUTO &&
                            forget.view.memory?.state == .on && values(other.state) == trace[0],
                            "显式遗忘改变授权、保留计数或影响其他档案")
                savedAt = r.source.clock.unixMS + 2000
            }
            let check = try DeskRun(self, file: file, size: size, unix: savedAt)
            defer { check.app.stop() }
            try check.check(values(check.state) == [allowed,0,0,0], "重开后已删除记录复现")
            deskProof.report["memory"] = trace
        }
        deskProof.report["forget"] = true
        deskProof.report["isolated"] = true
    }
}
