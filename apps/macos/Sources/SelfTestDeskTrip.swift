import AppKit

extension SelfTest {
    func openDeskBook(_ r: DeskRun, page: DeskBook.Page) throws -> DesktopController.Surface<DeskBook> {
        try menu(page.title + "…", on: r.app, setting: true)
        let surface = try require(r.app.book, "未打开 \(page.title)")
        try r.check(surface.view.page == page && !surface.panel.isVisible && !surface.panel.isKeyWindow &&
                    surface.panel.styleMask.contains(.nonactivatingPanel) && !surface.panel.canBecomeMain &&
                    r.app.display?.usable.contains(surface.panel.frame) == true && !NSApp.isActive,
                    "设置面板越界或抢焦点")
        for (i, control) in surface.view.subviews.enumerated() where !control.isHidden {
            try r.check(surface.view.bounds.contains(control.frame) &&
                        surface.view.subviews.dropFirst(i + 1).allSatisfy { $0.isHidden || control.frame.intersection($0.frame).isEmpty },
                        "管理面板控件越界或重叠 \(control.frame)")
        }
        let close = try require(surface.view.controls.last, "没有关闭按钮")
        let center = CGPoint(x: close.frame.midX, y: close.frame.midY)
        try r.check(close.frame.width == 30 && close.frame.height == 30 && close.accessibilityLabel() == "关闭" &&
                    surface.view.hitTest(surface.view.convert(center, to: surface.view.superview)) === close, "关闭命中区变化")
        for label in surface.view.subviews.compactMap({ $0 as? NSTextField }) {
            try r.check(label.intrinsicContentSize.width <= label.frame.width + 1 &&
                        label.intrinsicContentSize.height <= label.frame.height, "设置文字截断 \(label.stringValue)")
        }
        return surface
    }

    func bookImages(_ view: DeskBook, name: String) throws {
        let key = try require(view.controls.last, "管理面板没有关闭键")
        for dark in [false, true] {
            let rep = try capture(view, dark: dark, scale: 2)
            let box = key.frame
            let x = Int(box.midX * 2), y = Int(box.midY * 2)
            func luma(_ x: Int, _ y: Int) throws -> Double {
                let c = try require(rep.colorAt(x: x, y: y)?.usingColorSpace(.sRGB), "关闭键缺少实绘像素")
                return 0.213 * c.redComponent + 0.715 * c.greenComponent + 0.072 * c.blueComponent
            }
            let ink = try luma(x, y), base = try luma(x + 17, y)
            try expect((dark ? ink - base : base - ink) > 0.40, "关闭叉对比不足 \(ink)/\(base)")
            try write(rep, "desktop-extra/" + name + (dark ? "-dark" : "-light"))
        }
    }

    /// Reopen both sides of the due date with an unrelated uptime origin.
    /// Only UTC can connect the two independent processes.
    private func pendingRestart(in temp: URL) throws {
        for gap: Int64 in [3000, 13_000] {
            let file = temp.appendingPathComponent(UUID().uuidString + ".sqlite3")
            var when: Int64 = 0
            do {
                let first = try DeskRun(self, file: file)
                defer { first.app.stop() }
                try first.run(1200)
                let view = try openDeskBook(first, page: .collection)
                try sendButtonAction(try require(view.view.explore, "缺少探索按钮"))
                try first.check(first.state.has(PV_DESK_PENDING), "探索未持久化")
                when = first.source.clock.unixMS
                first.app.desk.reset()
                try first.check(first.state.has(PV_DESK_PENDING), "失样丢失未结算探索")
                first.app.environmentChanged(Notification(name: NSWorkspace.willSleepNotification))
            }
            var after = [UInt32]()
            do {
                let reopened = try DeskRun(self, file: file, unix: when + gap)
                defer { reopened.app.stop() }
                if gap < 12_000 {
                    try reopened.check(reopened.state.has(PV_DESK_PENDING), "截止前重开丢失在途记录")
                }
                try reopened.run(14_000)
                after = [reopened.state.stars, reopened.state.leaves, reopened.state.letters]
                try reopened.check(!reopened.state.has(PV_DESK_PENDING) && after.reduce(0,+) == 1, "中断重开结算错误")
            }
            let final = try DeskRun(self, file: file, unix: when + 40_000)
            defer { final.app.stop() }
            try final.run(2300)
            try final.check(after == [final.state.stars, final.state.leaves, final.state.letters] &&
                            final.state.gift == 0 && !final.state.has(PV_DESK_PENDING), "再次重开重复发放")
        }
    }

    func checkDeskTrip(in temp: URL, role: Builtin) throws {
        for size in [96, 104] {
            let file = temp.appendingPathComponent(UUID().uuidString + ".sqlite3")
            let width = size == 96 ? 1200 : 308
            var trace = [[Any]]()
            func record(_ s: PvDesktopState) { trace.append([s.has(PV_DESK_PENDING), s.stars, s.leaves, s.letters]) }
            var gift: UInt32 = 0
            var now: Int64 = 0
            var expected: [UInt32] = [0,0,0]
            do {
                let r = try DeskRun(self, file: file, size: size, width: width)
                defer { r.app.stop() }
                try r.run(1500)
                let surface = try openDeskBook(r, page: .collection)
                let view = surface.view
                let names = (1...3).map { r.engine.deskText(PV_DESK_ITEM_NAME, item: UInt32($0)) }
                try r.check(Set(names).count == 3 && !names.contains("") &&
                            view.labels.map(\.stringValue) == names && view.counts.map(\.stringValue) == ["0","0","0"] &&
                            !r.state.has(PV_DESK_PENDING), "空收藏、名称或授权错误")
                record(r.state)
                let key = try require(view.explore, "没有探索按钮")
                let saved = key.actionHandler
                try r.check(key.isEnabled && surface.panel.firstResponder === key, "探索不可用或无法键盘访问")
                try helpKey(36, surface.panel, equivalent: true)
                try r.check(r.state.has(PV_DESK_PENDING) && r.app.book == nil && !key.isEnabled,
                            "探索未发起 \(r.app.book?.view.status.stringValue ?? "")")
                record(r.state)
                saved?()
                let pending = r.state.gift
                try r.check(r.state.has(PV_DESK_PENDING) && r.state.gift == pending, "旧按钮重复发起")
                try r.check(r.state.phase == PV_DESK_AWAY && r.engine.desk(PV_DESK_EXPLORE) == PV_PACK_REJECTED,
                            "重复探索未被拒绝")
                try r.run(11_999)
                try r.check(r.state.has(PV_DESK_PENDING) && r.state.stars+r.state.leaves+r.state.letters == 0,
                            "到期前已经发放")
                try r.run(1)
                try r.check(r.state.phase == PV_DESK_RETURN && (1...3).contains(r.state.gift), "未如期归来")
                gift = r.state.gift
                try r.run(1200)
                try r.check(r.state.phase == PV_DESK_GIFT, "未展示礼物")
                try r.picture("gift-\(role.directory)-\(size)")
                try r.run(3500)
                try r.check(r.state.phase == PV_DESK_KEEP, "无人回应未收好")
                try r.run(1300)
                try r.check(r.state.phase == PV_DESK_IDLE, "未自然收尾")
                let obtained = [r.state.stars, r.state.leaves, r.state.letters]
                try r.check(!r.state.has(PV_DESK_PENDING) && obtained.reduce(0,+) == 1 &&
                            r.state.token == 0, "无人应答的旅程未自动收好或重复发放")
                try r.check(obtained.firstIndex(of: 1) == Int(gift)-1, "礼物类别不对应")
                if pending != 0 { try r.check(gift == pending, "在途类别发生变化") }
                expected = obtained
                record(r.state)
                let updated = try openDeskBook(r, page: .collection)
                try r.check(updated.view.counts.map(\.stringValue) == obtained.map(String.init), "收藏界面未刷新")
                try bookImages(updated.view, name: "collection-\(role.directory)-\(size)")
                try helpKey(53, updated.panel, equivalent: true)
                try r.check(r.app.book == nil && updated.panel.contentView == nil, "Esc 留下失效窗口")
                now = r.source.clock.unixMS
            }
            do {
                let restored = try DeskRun(self, file: file, size: size, width: width, unix: now + 2000)
                defer { restored.app.stop() }
                try restored.run(4000)
                try restored.check(!restored.state.has(PV_DESK_PENDING) &&
                                   [restored.state.stars,restored.state.leaves,restored.state.letters] == expected,
                                   "重开后丢失或重复发放")
                record(restored.state)
                let memory = try openDeskBook(restored, page: .memory)
                let allow = try require(memory.view.memory, "未找到记忆开关")
                let clear = try require(memory.view.forget, "未找到遗忘操作")
                allow.performClick(nil)
                memory.view.correction[1].performClick(nil)
                clear.performClick(nil)
                clear.performClick(nil)
                try restored.check(restored.state.correction == 0 && restored.state.options & PV_DESK_MEMORY != 0 &&
                                   [restored.state.stars,restored.state.leaves,restored.state.letters] == expected,
                                   "遗忘改变了收藏或记忆开关")
                allow.performClick(nil)
                try restored.check(restored.state.options == PV_DESK_DEFAULT &&
                                   [restored.state.stars,restored.state.leaves,restored.state.letters] == expected,
                                   "停用记忆清空了收藏")
            }
            deskProof.report["trip"] = trace
            deskProof.report["gift"] = gift
        }
        try pendingRestart(in: temp)
        deskProof.report["collection"] = true
    }
}
