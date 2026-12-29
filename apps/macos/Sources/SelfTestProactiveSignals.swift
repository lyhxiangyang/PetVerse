import AppKit
import SQLite3

extension SelfTest {
    func testTalkSignals(in temp: URL, report: inout [String:Any]) throws {
        let f = TalkFixture()
        let app = try talkHost(f,file:seededFile(in:temp,seed:12))
        defer { app.stop() }
        let engine = app.engine
        let keys = ["允许主动说话","参考本机空闲时长","允许晚安（21–23 点）","保持静音"]
        let local = try require(talkMenu(app), "右键缺少主动交流")
        let bar = try require(talkMenu(app,bar:true), "菜单栏缺少主动交流")
        try expect(local.items.map(\.title) == bar.items.map(\.title) &&
                   keys.allSatisfy { local.item(withTitle:$0)?.state == .off } &&
                   keys.dropFirst().allSatisfy { local.item(withTitle:$0)?.isEnabled == false },
                   "设置入口不一致或二级授权默认启用")
        f.gate = PV_PRO_CLEAR
        f.advance(app,300_000)
        app.checkCoverage()
        try expect(f.gateReads == 0 && f.idleReads == 0 && app.nextWake == nil, "禁用时因环境变化启动轮询")
        try enableTalk(app,idle:false)
        try expect(app.nextWake == nil, "无空闲授权且无互动仍然调度")
        f.gate = PV_PRO_UNAVAILABLE
        try touchBody(app)
        let first = try nextTalk(app,f,within:180_000)
        try expect(engine.proactive.flags & PV_PRO_FOLLOWUP != 0 && f.idleReads == 0, "未授权时没有保守接话")
        first.closeButton.performClick(nil)
        report["disabled_idle_reads"] = f.idleReads
        try selectTalk(keys[1], on:app)
        try selectTalk(keys[2], on:app)
        let options = engine.proactive.options
        try expect(app.nextWake == 14 * 60, "一小时冷却起点不应立刻为休息话题采样")
        f.advance(app,14*60_000-1)
        try expect(f.idleReads == 0, "休息话题所需的观察窗口前提前读取空闲")
        f.advance(app,1)
        let allowed = f.idleReads
        try expect(allowed > 0 && options == PV_PRO_ON | PV_PRO_IDLE | PV_PRO_NIGHT, "授权后无真实正向样本")
        try selectTalk(keys[3],on:app)
        f.advance(app,480_000)
        app.checkCoverage()
        try expect(app.nextWake == nil && f.idleReads == allowed &&
                   engine.proactive.saved_options == options | PV_PRO_MUTED, "静音没有持久化或仍在采样")
        try selectTalk(keys[3],on:app)
        f.advance(app,179_999)
        try expect(f.idleReads == allowed,"解除静音未等待三分钟")
        f.advance(app,1)
        try expect(f.idleReads == allowed+1,"解除静音未按时重新评估")
        try selectTalk(keys[1],on:app)
        f.advance(app,300_000)
        let revoked = f.idleReads
        try expect(revoked == allowed+1 && engine.proactive.options == PV_PRO_ON | PV_PRO_NIGHT,
                   "关闭空闲没有立即停读")
        try selectTalk(keys[1],on:app)
        try selectTalk(keys[0],on:app)
        f.advance(app,600_000)
        app.proactive.environmentChanged()
        try expect(engine.proactive.options == 0 && engine.proactive.saved_options == 0 &&
                   f.idleReads == revoked && app.nextWake == nil, "主开关未撤除二级授权或仍在唤醒")
        report["signals_revoked"] = revoked == f.idleReads

        for (seconds, bin) in [(Double?.none,PV_PRO_NO_SOURCE),(-1,PV_PRO_BAD_SAMPLE),
                               (.infinity,PV_PRO_BAD_SAMPLE),(.nan,PV_PRO_BAD_SAMPLE),
                               (19.999,PV_PRO_ACTIVE),(20,PV_PRO_PAUSE),(90,PV_PRO_PAUSE),(90.001,PV_PRO_AWAY)] {
            f.idle = seconds
            try expect(f.signals.sample() == bin, "空闲量化边界错误")
        }
        let quiet = TalkFixture()
        let host = try talkHost(quiet,file:seededFile(in:temp,seed:12))
        defer { host.stop() }
        try enableTalk(host)
        try touchBody(host)
        for seconds in [Double.nan, -1, 91, 1] {
            quiet.idle = seconds
            quiet.advance(host,quiet.idleReads == 0 ? 180_000 : 60_000)
            try expect(host.proactive.panel == nil && host.nextWake == 60, "缺样、忙碌或长离开时投递")
        }
        quiet.idle = nil
        quiet.advance(host,60_000)
        try expect(host.proactive.panel == nil, "长离开后仍保留旧互动")
        try touchBody(host)
        let followup = try nextTalk(host,quiet,within:60_000)
        try expect(host.engine.proactive.flags & PV_PRO_FOLLOWUP != 0, "明确无源没有回到互动延续")
        followup.closeButton.performClick(nil)
        try testEnvironmentGuards(in:temp)
        try testRescheduling(in:temp)
        try testAutoHiddenBars(in:temp)
    }

    private func testAutoHiddenBars(in temp: URL) throws {
        let frame = base.displays[0].frame
        let display = Desktop.Display(id:1,frame:frame,usable:frame)
        let desktop = Desktop(top:base.top,displays:[display])
        let region = desktop.flip(frame)
        let normal = PvWindow(id:10,rect:region.insetBy(dx:100,dy:100))
        let full = PvWindow(id:11,rect:region)
        let f = TalkFixture()
        let host = try talkHost(f,file:seededFile(in:temp,seed:12))
        defer { host.stop() }
        f.cover = [full]
        host.updateDisplays(desktop)
        try enableTalk(host)
        f.advance(host,180_000)
        try expect(host.proactive.panel == nil && f.idleReads == 0 && host.nextWake == nil &&
                   talkMenu(host)?.item(withTitle:"暂时无法确认显示条件，已暂停主动说话") != nil,
                   "双隐藏时错误放行与整屏同大的窗口，或没有说明")
        f.cover = [normal]
        f.reliable = false
        host.checkCoverage()
        f.advance(host,60_000)
        try expect(host.proactive.panel == nil && f.idleReads == 0, "双隐藏且快照不可用仍放行")
        f.reliable = true
        host.checkCoverage()
        _ = try nextTalk(host,f,within:180_000)
        try expect(!host.proactive.uncertain && f.idleReads == 2, "双隐藏时错误拦截可靠的普通桌面")
        f.cover = [normal,full]
        host.checkCoverage()
        try expect(host.proactive.panel == nil && host.engine.proactive.missed == 0,
                   "双隐藏时出现整屏遮挡未撤窗")
    }

    private func testRescheduling(in temp: URL) throws {
        for reduced in [false,true] {
            let f = TalkFixture()
            let host = try talkHost(f,file:seededFile(in:temp,seed:12),reduced:reduced)
            defer { host.stop() }
            try enableTalk(host)
            let pet = host.engine.frame
            let body = CGPoint(x:pet.x + pet.size/2,y:pet.y + pet.size/2)
            try mouse(.mouseMoved,host,at:body)
            try expect(host.handVisible && host.proactive.deadline == nil &&
                       (reduced || host.hoverPoint != nil), "实体悬停没有取消主动截止")
            let exit = try require(NSEvent.enterExitEvent(with:.mouseExited, location:.zero, modifierFlags:[],
                timestamp:f.clock.uptime, windowNumber:host.panel.windowNumber, context:nil, eventNumber:1,
                trackingNumber:1, userData:nil), "无法创建悬停离开")
            host.pet.mouseExited(with:exit)
            try expect(!host.handVisible && host.hoverPoint == nil && host.proactive.deadline != nil &&
                       f.idleReads == 0, "离开宠物后未重新调度或擅自读取空闲")
            if reduced {
                let before = f.clock.unixMS
                f.clock.unixMS = -1
                host.proactive.environmentChanged()
                try expect(host.nextWake == nil && f.idleReads == 0, "非法时钟仍在采样")
                f.clock.unixMS = before
                host.proactive.environmentChanged()
                try expect(host.nextWake == 180, "日历恢复未重新留白")
                f.advance(host,179_999)
                try mouse(.mouseMoved,host,at:body)
                f.advance(host,1)
                try expect(f.idleReads == 0 && host.proactive.view == nil, "到期与实体悬停冲突时仍然开口")
                host.pet.mouseExited(with:exit)
            }
            _ = try nextTalk(host,f,within:600_000)
        }
    }

    private func testEnvironmentGuards(in temp: URL) throws {
        for gate in [PV_PRO_BLOCKED,PV_PRO_UNKNOWN] {
            let f = TalkFixture()
            let app = try talkHost(f,file:seededFile(in:temp,seed:12))
            defer { app.stop() }
            try enableTalk(app)
            try touchBody(app)
            f.gate = gate
            f.advance(app,180_000)
            try expect(f.idleReads == 0 && app.proactive.view == nil && app.nextWake == nil,
                       "明确禁止或未知工况仍采样")
            f.gate = PV_PRO_CLEAR
            app.checkCoverage()
            app.environmentChanged(Notification(name:NSWorkspace.sessionDidResignActiveNotification))
            f.advance(app,320_000)
            app.environmentChanged(Notification(name:NSWorkspace.sessionDidBecomeActiveNotification))
            f.advance(app,179_999)
            try expect(f.idleReads == 0 && app.proactive.panel == nil, "锁屏、恢复期仍然采样")
            f.advance(app,1)
            try expect(app.proactive.panel != nil && f.idleReads == 2, "解锁三分钟后没有重新判断")
        }

        let f = TalkFixture()
        let app = try talkHost(f,file:seededFile(in:temp,seed:12))
        defer { app.stop() }
        try enableTalk(app)
        let area = base.displays[0].frame
        for work in [CGRect(x:0,y:60,width:280,height:680), CGRect(x:0,y:60,width:440,height:185)] {
            app.updateDisplays(Desktop(top:base.top,displays:[.init(id:1,frame:area,usable:work)]))
            f.advance(app,180_000)
            try expect(f.idleReads == 0 && app.proactive.panel == nil, "全屏判断有歧义或空间不足仍采样")
        }
        app.updateDisplays(base)
        f.reliable = false
        app.checkCoverage()
        f.advance(app,60_000)
        try expect(f.idleReads == 0 && app.nextWake == nil, "几何读取失败仍投递")
        f.reliable = true
        app.checkCoverage()
        f.nextIdle = { f.idleReads == 1 ? 20 : 0 }
        f.advance(app,60_000)
        f.nextIdle = nil
        try expect(f.idleReads == 2 && f.draws == 0 && app.engine.proactive.missed == 0, "复核转忙仍上屏")
        f.paint = false
        f.advance(app,60_000)
        try expect(f.draws == 0 && app.proactive.panel == nil && app.engine.proactive.token == 0,
                   "没有实绘就确认了上屏")
        f.paint = true
        _ = try nextTalk(app,f,within:60_000)
        try expect(f.draws == 1, "绘制失败消耗了频次")
    }
}
