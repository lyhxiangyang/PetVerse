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
        return surface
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
                r.app.desk.reset()
                try r.check(r.state.has(PV_DESK_PENDING), "中断丢失在途记录")
                r.app.checkCoverage()
                try r.run(180_000) { !r.state.has(PV_DESK_PENDING) }
                let obtained = [r.state.stars, r.state.leaves, r.state.letters]
                try r.check(!r.state.has(PV_DESK_PENDING) && obtained.reduce(0,+) == 1 &&
                            r.state.token == 0, "无人应答的旅程未自动收好或重复发放")
                gift = UInt32((try require(obtained.firstIndex(of: 1), "没有礼物")) + 1)
                if pending != 0 { try r.check(gift == pending, "在途类别发生变化") }
                expected = obtained
                record(r.state)
                let updated = try openDeskBook(r, page: .collection)
                try r.check(updated.view.counts.map(\.stringValue) == obtained.map(String.init), "收藏界面未刷新")
                try export(updated.view, "desktop-extra/collection-\(role.directory)-\(size)", dark: size == 104)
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
            }
            deskProof.report["trip"] = trace
            deskProof.report["gift"] = gift
        }
        deskProof.report["collection"] = true
    }
}
