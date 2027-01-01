import AppKit

extension SelfTest {
    /// Compare a successful retry against an exit with the lock still
    /// held. Both cases use new SINGLE files. No process is killed.
    func checkDeskPrivacyBoundary(in temp: URL, role: Builtin) throws {
        let shared = PV_DESK_DEFAULT | PV_DESK_MEMORY | PV_DESK_SHARE
        var observed = [[UInt32]]()
        for retry in [false, true] {
            let file = try deskIndividual(in: temp, seed: 4)
            let writer = TestWriter(file)
            var next: Int64 = 0
            do {
                let r = try DeskRun(self, file: file, width: 308)
                defer { r.app.stop() }
                let initial = try openDeskBook(r, page: .memory)
                try require(initial.view.memory, "没有记忆授权").performClick(nil)
                try require(initial.view.share, "没有展示授权").performClick(nil)
                initial.view.correction[2].performClick(nil)
                let obsolete = initial.view.action
                try helpKey(53, initial.panel)
                try r.check(r.state.options == shared && r.state.correction == PV_DESK_PLAY &&
                            initial.view.status.stringValue.isEmpty &&
                            initial.view.counts.allSatisfy { $0.stringValue.isEmpty }, "关窗仍有记忆副本")
                try r.run(1500)
                r.app.desk.reset()
                r.app.showInteraction()
                let prior = try require(r.app.interaction, "缺少带授权状态的互动面板")
                let oldReply = try require(prior.view.onReply, "没有旧问答回调")
                try r.check(prior.view.statusLabel.stringValue.contains("喜欢一起玩耍") &&
                            prior.view.statusLabel.toolTip == prior.view.statusLabel.stringValue, "未显示已授权偏好")
                r.app.openBook(.memory)
                try r.check(prior.view.statusLabel.stringValue.isEmpty && prior.view.statusLabel.toolTip == nil &&
                            prior.panel.contentView == nil && prior.view.onReply == nil,
                            "管理页打开后旧偏好文本仍可访问")
                r.app.closeBook(resuming: true)
                try r.run(30_000) { r.state.has(PV_DESK_CONTEXT) }
                try r.tap(twice: true)
                let old = try require(r.app.dialogue.view, "旧情境问句缺失")
                let ticket = r.state.token, late = old.choices[0].actionHandler
                try r.check(ticket != 0 && !old.line.text.isEmpty && r.state.has(PV_DESK_CHOICES),
                            "旧情境问句未实显")
                r.app.openBook(.memory)
                let page = try require(r.app.book, "无法进入撤销界面")
                let memory = try require(page.view.memory, "缺少撤销开关")
                try r.check(writer.lock(), "撤销写锁失败")
                memory.performClick(nil)
                late?()
                obsolete?(.consent(PV_DESK_SHARE, true))
                let kind = try require(ReplyKind.allCases.first, "缺少聊天类别")
                let before = r.state
                let notice = page.view.status
                try r.check(oldReply(kind) == nil && r.app.interaction == nil && r.app.dialogue.panel == nil &&
                            old.window == nil && old.isHidden && old.choices.allSatisfy { !$0.isEnabled } &&
                            !old.choices[0].accessibilityPerformPress() &&
                            r.engine.deskText(PV_DESK_LINE, token: ticket).isEmpty &&
                            r.engine.desk(PV_DESK_FIRST, token: ticket) == PV_PACK_REJECTED,
                            "写锁下旧情境、旧按钮或聊天回调仍有效")
                try r.check(before.options == PV_DESK_DEFAULT && before.has(PV_DESK_DIRTY) &&
                            before.correction == 0 && before.preference == PV_DESK_AUTO && before.token == 0 &&
                            r.state.options == before.options && r.app.desk.displayPreference == PV_DESK_AUTO &&
                            page.view.share?.state == .off && page.view.share?.isEnabled == false &&
                            page.view.counts.first?.stringValue == "未开启长期记忆" &&
                            notice.stringValue.contains("仅本次生效") && notice.stringValue.contains("未保存") &&
                            notice.stringValue.contains("重开可能恢复") &&
                            notice.intrinsicContentSize.width <= notice.frame.width,
                            "撤销未即时生效、误报已保存或窄版提示截断")
                if !retry { try bookImages(page.view, name: "memory-unsaved-\(role.directory)") }
                try r.check(!r.engine.sync(0) && r.state.has(PV_DESK_DIRTY) && r.app.desk.saveFailed,
                            "写锁仍在时误报成功")
                if retry {
                    try r.check(writer.unlock(), "解锁失败")
                    r.app.closeBook(resuming: true)
                    let read = try openDeskBook(r, page: .memory)
                    try r.check(!r.state.has(PV_DESK_DIRTY) && !r.app.desk.saveFailed &&
                                read.view.memory?.state == .off && !read.view.status.stringValue.contains("未保存"),
                                "解除写锁后没有正常补存")
                }
                next = r.source.clock.unixMS + 1000
            }
            if !retry { try expect(writer.unlock(), "写锁下退出后解锁失败") }
            let restored = try DeskRun(self, file: file, unix: next)
            defer { restored.app.stop() }
            let read = try openDeskBook(restored, page: .memory)
            let s = restored.state
            observed.append([retry ? 1 : 0, s.options, s.correction])
            try restored.check(s.options == (retry ? PV_DESK_DEFAULT : shared) &&
                               s.correction == (retry ? PV_DESK_AUTO : PV_DESK_PLAY) &&
                               read.view.share?.state == (retry ? .off : .on) && !s.has(PV_DESK_DIRTY),
                               "失败退出和成功补存未按实际持久化结果恢复")
        }
        deskProof.extra["revocation-reopen-\(role.directory)"] = observed
    }
}
