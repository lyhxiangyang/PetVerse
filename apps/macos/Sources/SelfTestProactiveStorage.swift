import AppKit
import SQLite3

extension SelfTest {
    func testTalkLock(in temp: URL) throws {
        let f = TalkFixture()
        let file = try legacyFile(in:temp, seed:12)
        let host = try talkHost(f,file:file)
        defer { host.stop() }
        let e = host.engine
        var db: OpaquePointer?
        defer { sqlite3_close(db) }
        try expect(sqlite3_open(file.path,&db) == SQLITE_OK,"无法连接虚构档案")
        func lock() -> Bool { sqlite3_exec(db,"BEGIN IMMEDIATE",nil,nil,nil) == SQLITE_OK }
        func unlock() throws {
            try expect(sqlite3_exec(db,"ROLLBACK",nil,nil,nil) == SQLITE_OK,"释放合成写锁失败")
        }
        func saved() throws -> Int64 {
            var s: OpaquePointer?
            defer { sqlite3_finalize(s) }
            try expect(sqlite3_prepare_v2(db,"SELECT last_shown_ms FROM pet_proactive",-1,&s,nil) == SQLITE_OK &&
                       sqlite3_step(s) == SQLITE_ROW,"无法核对显示记录")
            return sqlite3_column_int64(s,0)
        }

        try expect(lock(),"无法占用设置写锁")
        try selectTalk("允许主动说话",on:host)
        try expect(e.proactive.options == 0 && host.nextWake == nil &&
                   talkMenu(host)?.item(withTitle:"未保存，未开启") != nil, "写入失败仍放宽权限或未说明")
        try unlock()
        try enableTalk(host)
        try expect(lock(),"无法占用空闲撤销写锁")
        try selectTalk("参考本机空闲时长",on:host)
        try expect(e.proactive.options == PV_PRO_ON && e.proactive.flags & PV_PRO_DIRTY != 0 &&
                   talkMenu(host)?.item(withTitle:"本次已停，设置待保存") != nil, "写忙撤权未立即生效或未提示")
        try expect(host.nextWake == 60 && !e.proactive.maySample, "写忙没有使用核心的低频截止")
        f.advance(host,59_999)
        try expect(f.idleReads == 0 && e.proactive.flags & PV_PRO_DIRTY != 0, "补存截止前违规采样")
        f.advance(host,1)
        try expect(host.nextWake == 120 && !e.proactive.maySample && f.idleReads == 0,
                   "持续写忙未退避或产生额外读取")
        try unlock()
        host.trigger(.pat)
        try expect(e.proactive.saved_options == PV_PRO_ON && e.proactive.flags & PV_PRO_DIRTY == 0 &&
                   talkMenu(host)?.item(withTitle:"未保存，未开启") == nil, "主动接触后撤权没有补存或残留错误")
        try selectTalk("参考本机空闲时长",on:host)
        var busy = false
        f.nextIdle = {
            if f.idleReads == 2 { busy = lock() }
            return 25
        }
        f.advance(host,180_000)
        f.nextIdle = nil
        let rejected = try saved()
        try expect(busy && f.draws == 0 && rejected == 0 && host.proactive.view == nil,
                   "复核写锁失败仍展示或计次")
        try unlock()
        busy = false
        f.afterPaint = { busy = lock() }
        f.advance(host,60_000)
        f.afterPaint = nil
        let shown = f.clock.unixMS, uncommitted = try saved()
        try expect(busy && f.draws == 1 && uncommitted == 0 && host.proactive.panel == nil &&
                   e.proactive.flags & PV_PRO_DIRTY != 0 && e.proactive.missed == 0, "确认上屏写忙未撤回或误判未答")
        try unlock()
        let observations = f.idleReads, gates = f.gateReads
        try expect(host.nextWake == 60 && !e.proactive.maySample, "显示回执缺失补存截止")
        f.advance(host,59_999)
        let stillPending = try saved()
        try expect(stillPending == 0 && f.idleReads == observations, "提前重试显示回执或读取空闲")
        f.advance(host,1)
        let repaired = try saved()
        try expect(f.draws == 1 && repaired == shown && e.proactive.flags & PV_PRO_DIRTY == 0 &&
                   f.idleReads == observations && f.gateReads == gates,
                   "低频补存回执时重播、取样或丢失原时刻")

        host.trigger(.pat)
        let pat = e.frame.next_ms, reads = f.idleReads
        try expect(lock(), "无法占用关闭写锁")
        try selectTalk("允许主动说话", on:host)
        try expect(e.proactive.options == 0 && e.proactive.saved_options == PV_PRO_ON | PV_PRO_IDLE &&
                   !host.proactive.active && host.proactive.deadline == nil && pat > 0 &&
                   host.nextWake.map { UInt32(($0*1000).rounded()) } == pat, "关主开关没有只留下原先的抚摸截止")
        f.advance(host,Int(pat))
        try expect(host.nextWake == nil && reads == f.idleReads, "原动作结束后仍有采样或唤醒")
        try selectTalk("允许主动说话",on:host)
        let feedback = try require(talkMenu(host), "写忙期间设置消失")
        try expect(feedback.item(withTitle:"本次已停，设置待保存") != nil &&
                   feedback.item(withTitle:"未保存，未开启") != nil && !host.proactive.active,
                   "收紧仍待保存时没有同时提示放宽失败")
        try unlock()
        host.stop()
        let restored = try talkHost(f,file:file)
        defer { restored.stop() }
        try expect(restored.engine.proactive.saved_options == 0 && !restored.proactive.active,
                   "退出补写失败或重开错误恢复权限")

        // A failed grant while muted and a failed unmute leave identical options.
        // Both menus must describe the action that was actually rejected.
        try enableTalk(restored, idle:false)
        try selectTalk("保持静音", on:restored)
        let muted = PV_PRO_ON | PV_PRO_MUTED
        let unmuteError = "未保存，仍保持静音", grantError = "未保存，未开启"
        try expect(restored.engine.proactive.saved_options == muted, "未保存静音基线")
        try expect(lock(), "无法占用取消静音写锁")
        for option in ["保持静音", "参考本机空闲时长", "允许晚安（21–23 点）", "保持静音"] {
            let unmute = option == "保持静音"
            try selectTalk(option, on:restored, bar:unmute)
            let menu = try require(talkMenu(restored, bar:!unmute), "静音时设置消失")
            let state = restored.engine.proactive
            try expect(state.options == muted && state.saved_options == muted && !restored.proactive.active &&
                       restored.nextWake == nil && menu.item(withTitle:"允许主动说话")?.state == .on &&
                       menu.item(withTitle:"保持静音")?.state == .on &&
                       menu.item(withTitle:unmute ? unmuteError : grantError) != nil &&
                       menu.item(withTitle:unmute ? grantError : unmuteError) == nil,
                       "静音写忙时错误放宽或提示错误 \(option)")
        }
        try unlock()
        f.advance(restored,180_000)
        try expect(restored.engine.proactive.options == muted && f.idleReads == reads &&
                   talkMenu(restored)?.item(withTitle:unmuteError) != nil, "释放写锁后擅自取消静音或清除失败提示")
        try selectTalk("保持静音", on:restored)
        let cleared = try require(talkMenu(restored, bar:true), "取消静音后设置消失")
        try expect(restored.proactive.active && restored.engine.proactive.saved_options == PV_PRO_ON &&
                   cleared.item(withTitle:"保持静音")?.state == .off &&
                   cleared.item(withTitle:unmuteError) == nil && cleared.item(withTitle:grantError) == nil,
                   "手动取消静音成功后残留失败提示")

        try expect(lock(), "无法占用静音写锁")
        try selectTalk("保持静音", on:restored)
        try selectTalk("保持静音", on:restored)
        let pending = try require(talkMenu(restored), "静音待保存时设置消失")
        try expect(pending.item(withTitle:"本次已停，设置待保存") != nil &&
                   pending.item(withTitle:unmuteError) != nil && !restored.proactive.active,
                   "取消静音失败遮蔽了收紧待存提示")
        try unlock()
    }

    func testSupportAndMotion(in temp: URL) throws {
        let f = TalkFixture()
        let app = try talkHost(f,file:legacyFile(in:temp,seed:12))
        defer { app.stop() }
        let e = app.engine
        try enableTalk(app)
        let ledge = PvWindow(id:17,left:180,top:360,right:920,bottom:600)
        f.ledges = [ledge]
        e.drag(to:CGPoint(x:420,y:ledge.top - art.pack.foot(96) + 2))
        e.windows(f.ledges)
        e.release(velocity:.zero)
        app.render()
        f.advance(app,350)
        try expect(e.support == ledge.id,"没有落在合成窗沿")
        f.advance(app,180_000)
        try expect(app.proactive.view == nil, "手放五分钟内主动开口")
        let view = try nextTalk(app,f,within:240_000)
        try expect(f.clock.unixMS - 1_700_013_600_000 >= 300_000, "手放保护期缩短")
        f.ledges = []
        f.advance(app,250)
        try expect(e.support == 0 && e.frame.flying && app.proactive.panel == nil && view.isHidden &&
                   e.proactive.missed == 0, "失撑没有立刻撤去气泡及按键")

        let normal = TalkFixture()
        let host = try talkHost(normal,file:legacyFile(in:temp,seed:12), reduced:false)
        defer { host.stop() }
        try enableTalk(host)
        let bubble = try nextTalk(host,normal,within:600_000)
        let animal = host.engine.frame
        try expect(animal.reduced == 0 && !bubble.choices.isEmpty, "未在正常动作中获得邀请")
        bubble.choices[0].performClick(nil)
        let reply = try require(host.proactive.view, "正常动作下未答复")
        let clip = host.engine.frame.clip
        var frames = Set<UInt32>()
        let start = normal.clock.unixMS
        while host.proactive.view != nil && normal.clock.unixMS-start <= 6000 {
            let frame = host.engine.frame
            try expect(frame.rect == animal.rect && host.proactive.view === reply &&
                       frame.clip == host.pet.displayed.clip, "作答时移位、自主活动抢占或显示未同步")
            if frame.clip == clip { frames.insert(frame.physical) }
            let next = try require(host.nextWake,"答复时意外停表")
            normal.advance(host,Int((next*1000).rounded()))
        }
        try expect(frames.count > 1 && normal.clock.unixMS-start == 6000 && host.proactive.view == nil,
                   "肯定后没有实际播放多帧动作，或短答被动作截止吞掉")
    }

    func compareManual(_ app: DesktopController, in temp: URL, report: inout [String:Any]) throws {
        let control = try talkHost(TalkFixture(),file:legacyFile(in:temp,seed:12))
        defer { control.stop() }
        // Exercise all three original reply cursors after a real YES and
        // multiple manual examples, with a fresh untouched pet as control.
        app.showInteraction()
        control.showInteraction()
        let real = try require(app.interaction?.view,"正式回应后不能双击互动")
        let baseline = try require(control.interaction?.view,"对照组缺少双击互动")
        var matches = 0
        for (a,b) in zip(real.choices,baseline.choices) {
            for _ in 1...4 {
                a.performClick(nil)
                b.performClick(nil)
                try expect(real.message == baseline.message && real.line.style == baseline.line.style &&
                           app.engine.frame.clip == control.engine.frame.clip, "原有互动的文案、动作或游标被改变")
                matches += 1
            }
        }
        try expect(matches == 12, "旧互动对照不足十二句")
        report["manual_untouched"] = matches == 12
        app.closeInteraction()
    }
}
