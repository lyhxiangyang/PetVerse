import AppKit

extension SelfTest {
    /// Both an overdue gift and a privacy edit can occupy DIRTY. Drive
    /// the real controls against a separate writer to disambiguate them.
    func checkDeskMixed(in temp: URL, role: Builtin) throws {
        try checkPrivacyReadback(in: temp, role: role)
        #if PETVERSE_DEV
        try checkMissingReadback(in: temp, role: role)
        #endif
        var problems = [String]()
        var proof = [[String: Any]]()
        for mode in ["gift", "empty", "clear", "revoke"] {
            let file = try deskIndividual(in: temp, seed: 4)
            let r = try DeskRun(self, file: file)
            defer { r.app.stop() }
            let a = r.app, writer = TestWriter(file)
            let mixed = mode == "clear" || mode == "revoke"
            let p = try openDeskBook(r, page: .memory)
            try require(p.view.memory, "没有记忆开关").performClick(nil)
            if mixed {
                try require(p.view.share, "没有展示开关").performClick(nil)
                if mode == "clear" { p.view.correction[2].performClick(nil) }
            }
            try helpKey(53, p.panel)
            try r.run(1200)
            let collection = try openDeskBook(r, page: .collection)
            try helpKey(36, collection.panel)
            try r.check(r.state.has(PV_DESK_PENDING), "未建立待收礼物")
            try r.run(11_900)
            try r.check(writer.lock(), "礼物到期前加锁失败")
            try r.run(100)
            let page = try openDeskBook(r, page: .memory)
            let clear = try require(page.view.forget, "缺少清除按钮")
            try r.check(clear.window === page.panel && clear.isEnabled && !clear.isHidden &&
                        r.state.has(PV_DESK_PENDING) && r.state.has(PV_DESK_DIRTY) &&
                        r.state.stars+r.state.leaves+r.state.letters == 0, "未复现礼物写忙或控件不可用")
            func state() -> [UInt32] {
                let s = r.state
                return [s.options, s.calm, s.play, s.correction, s.flags]
            }
            func log(_ step: String, sync: Bool? = nil) {
                let warning = page.view.status.stringValue.contains("未保存")
                let tracked = a.desk.privacyNeedsSave
                var entry: [String: Any] = ["case": mode, "step": step, "state": state(),
                                            "guard": tracked, "warning": warning]
                if let sync { entry["life_raw"] = r.engine.lifeStatus; entry["host_sync"] = sync }
                else if step != "due" { entry["desktop_raw"] = a.desk.writeStatus }
                proof.append(entry)
                print("mixed \(role.directory) \(mode) \(step) \(state()) desktop=\(a.desk.writeStatus) life=\(r.engine.lifeStatus) host=\(String(describing: sync)) guard=\(tracked) warning=\(warning)")
                let expected = mixed && step != "due" && step != "persisted"
                if expected != tracked || expected != warning { problems.append(mode + "/" + step) }
            }
            log("due")
            let initial = state()
            if mode == "revoke" {
                try require(page.view.share, "缺少停止展示按钮").performClick(nil)
            } else if mode != "gift" {
                clear.performClick(nil)
                clear.performClick(nil)
            }
            if mode != "gift" {
                log("first")
                try r.check(a.desk.writeStatus == (mixed ? PV_LIFE_STORAGE : PV_PACK_OK) &&
                            (mixed ? state() != initial : state() == initial), "首个操作错误码或状态不符")
                let after = state()
                clear.performClick(nil)
                clear.performClick(nil)
                log("empty")
                try r.check(after == state() && a.desk.writeStatus == (mixed ? PV_LIFE_STORAGE : PV_PACK_OK),
                            "重复空清除改变了状态或丢失保存状态")
                let version = r.engine.liveSyncVersion
                try r.check(!a.desk.change(PV_DESK_FORGET, origin: r.engine.epoch + 1) &&
                            version == r.engine.liveSyncVersion && after == state() &&
                            a.desk.privacyNeedsSave == mixed, "旧代次覆盖待存保护")
            }
            let busy = r.engine.sync(0)
            a.render()
            log("locked", sync: busy)
            try r.check(busy == !mixed && r.engine.lifeStatus == (mixed ? PV_LIFE_STORAGE : PV_PACK_OK),
                        "写锁期间原始同步和宿主返回不符")
            var asks = 0
            a.replayQuit = { _ in asks += 1; return .alertFirstButtonReturn }
            if mixed {
                a.quit()
                if asks != 1 || r.engine.hostFlags != 0 { problems.append(mode + "/missed-warning") }
            }
            try r.check(writer.unlock(), "混合写锁释放失败")
            let persisted = r.engine.sync(0)
            a.render()
            log("persisted", sync: persisted)
            try r.check(persisted && r.engine.lifeStatus == PV_PACK_OK &&
                        r.state.has(PV_DESK_DIRTY) && r.state.has(PV_DESK_PENDING), "未保留独立礼物待写状态")
            let before = asks
            let time = r.source.clock.unixMS
            a.quit()
            if asks != before || r.engine.hostFlags != PV_HOST_EXIT { problems.append(mode + "/false-exit") }
            a.stop()
            let next = try DeskRun(self, file: file, unix: time+2100)
            defer { next.app.stop() }
            try next.run(2400)
            let saved = next.state
            try next.check(saved.options == (mode == "clear" ? 63 : 31) && saved.correction == 0 &&
                           !saved.has(PV_DESK_PENDING) && saved.stars+saved.leaves+saved.letters == 1,
                           "重开未读回隐私更改或礼物重复")
        }
        deskProof.extra["mixed-\(role.directory)"] = proof
        try expect(problems.isEmpty, "礼物待写与隐私待写混淆 \(problems)")
    }

    #if PETVERSE_DEV
    // The write and sync are real. Suppress an otherwise valid STATE
    // response at the Swift bridge, first on revoke, then only on retry.
    private func checkMissingReadback(in temp: URL, role: Builtin) throws {
        for first in [true, false] {
            let file = try deskIndividual(in: temp, seed: 4)
            let r = try DeskRun(self, file: file)
            let app = r.app
            defer { app.stop() }
            let page = try openDeskBook(r, page: .memory)
            let memory = try require(page.view.memory, "缺少记忆开关")
            memory.performClick(nil)
            try require(page.view.share, "缺少展示开关").performClick(nil)
            page.view.correction[2].performClick(nil)
            try r.check(r.state.options == 63 && r.state.correction == PV_DESK_PLAY, "未建立可撤销偏好")
            var blocked = first, reads = 0
            r.engine.rejectDeskRead = { state in
                guard blocked, state.options == PV_DESK_DEFAULT else { return false }
                reads += 1
                return true
            }
            let writer = TestWriter(file)
            try r.check(writer.lock(), "首次撤销前加锁失败")
            memory.performClick(nil)
            let raw = app.desk.writeStatus
            let pending = app.desk.privacyNeedsSave
            try r.check(raw == PV_LIFE_STORAGE && pending && (first ? reads > 0 : reads == 0) &&
                        (first ? app.desk.state == nil : app.desk.state?.options == PV_DESK_DEFAULT),
                        "首次撤销的读回失败丢失保护")
            blocked = true
            var prompts = 0
            app.replayQuit = { _ in prompts += 1; return .alertFirstButtonReturn }
            app.quit()
            try r.check(prompts == 1 && r.engine.lifeStatus == PV_LIFE_STORAGE &&
                        r.engine.hostFlags == 0 && app.desk.privacyNeedsSave &&
                        page.view.status.stringValue.contains("尚未确认保存") && !memory.isEnabled &&
                        page.view.share?.superview == nil && page.view.counts.first?.stringValue == "" &&
                        page.view.correction.allSatisfy { !$0.isEnabled && $0.superview == nil },
                        "无法读回时退出未受保护或仍暴露旧记忆")
            try r.check(writer.unlock() && r.engine.sync(0), "解除写锁后仍未写入")
            app.render()
            let afterSync = app.desk.privacyNeedsSave
            try r.check(afterSync && app.desk.state == nil && reads > 0, "同步后读取失败错误解除保护")
            let independent = try DeskRun(self, file: deskIndividual(in: temp, seed: 5))
            defer { independent.app.stop() }
            try independent.check(!independent.app.desk.privacyNeedsSave && independent.state.options == 15,
                                  "待确认状态传给其他个体")
            r.engine.rejectDeskRead = nil
            app.render()
            let afterRead = app.desk.privacyNeedsSave
            try r.check(!afterRead && memory.isEnabled && memory.state == .off && r.state.options == 15 &&
                        !page.view.status.stringValue.contains("保存"), "有效读回未解除保护或未恢复控件")
            print("mixed \(role.directory) firstFailure=\(first) raw=\(raw) pending=\(pending) sync=\(r.engine.lifeStatus) unreadable=\(afterSync) restored=\(afterRead)")
            deskProof.extra["unavailable-\(role.directory)-\(first ? "first" : "later")"] = [
                "desktop_raw": raw, "pending": pending, "prompts": prompts, "life_raw": r.engine.lifeStatus,
                "guard_until_read": afterSync, "guard_after_read": afterRead, "failed_reads": reads
            ] as [String: Any]
        }
    }
    #endif

    private func checkPrivacyReadback(in temp: URL, role: Builtin) throws {
        let file = try deskIndividual(in: temp, seed: 4)
        let old = try DeskRun(self, file: file)
        defer { old.app.stop() }
        let page = try openDeskBook(old, page: .memory)
        try require(page.view.memory, "缺少记忆开关").performClick(nil)
        try require(page.view.share, "缺少展示开关").performClick(nil)
        let owner = try require(old.engine.identity, "缺少个体身份")
        let other = try DeskRun(self, file: file)
        defer { other.app.stop() }
        let writer = TestWriter(file)
        try old.check(writer.lock(), "修订冲突写锁失败")
        try require(page.view.share, "缺少撤销按钮").performClick(nil)
        let version = old.engine.liveSyncVersion
        try old.check(old.app.desk.writeStatus == PV_LIFE_STORAGE && old.app.desk.privacyNeedsSave &&
                      writer.unlock(), "未形成真实待存撤销")
        try other.check(other.engine.desk(PV_DESK_CORRECT, arg: PV_DESK_PLAY) == PV_PACK_OK &&
                        other.state.correction == PV_DESK_PLAY, "无法建立竞争修订")
        let ok = old.engine.sync(0)
        old.app.render()
        print("mixed \(role.directory) conflict life=\(old.engine.lifeStatus) host=\(ok) guard=\(old.app.desk.privacyNeedsSave)")
        try old.check(!ok && old.engine.lifeStatus == PV_LIFE_STORAGE && old.engine.liveSyncVersion == version &&
                      old.app.desk.privacyNeedsSave && page.view.status.stringValue.contains("未保存"),
                      "竞争修订被误判为补存成功")
        deskProof.extra["conflict-\(role.directory)"] = ["life_raw": old.engine.lifeStatus, "host_sync": ok,
                                                         "guard": old.app.desk.privacyNeedsSave] as [String: Any]

        // Fault injection for conditions that can't be obtained from a valid
        // core read. No invalid state is sent into the real session.
        let edit = DeskPrivacyEdit(owner: owner, version: version, removed: PV_DESK_SHARE, erased: true)
        var good = old.state
        good.flags |= PV_DESK_PENDING | PV_DESK_DIRTY
        let wrong = CompanionIdentity(epoch: owner.epoch, packID: owner.packID,
                                      instanceID: UUID().uuidString.lowercased())
        let next = CompanionIdentity(epoch: owner.epoch+1, packID: owner.packID, instanceID: owner.instanceID)
        func accepts(_ state: PvDesktopState?) -> Bool {
            edit.confirmed(owner: owner, version: version+1, state: state)
        }
        try old.check(accepts(good) && !accepts(nil) && !accepts(PvDesktopState()) &&
                      !edit.confirmed(owner: nil, version: version+1, state: good) &&
                      !edit.confirmed(owner: wrong, version: version+1, state: good) &&
                      !edit.confirmed(owner: next, version: version+1, state: good) &&
                      !edit.confirmed(owner: owner, version: version-1, state: good) &&
                      !edit.confirmed(owner: owner, version: version, state: good),
                      "读取失败、旧版本或异个体错误解除保护")
        for key in [\PvDesktopState.reserved0, \.calm, \.play, \.correction, \.preference] {
            var invalid = good
            invalid[keyPath: key] = 1
            try old.check(!accepts(invalid), "无效或未清除的状态错误解除保护")
        }
        good.options |= PV_DESK_SHARE
        try old.check(!accepts(good), "展示仍有授权时错误解除保护")
    }
}
