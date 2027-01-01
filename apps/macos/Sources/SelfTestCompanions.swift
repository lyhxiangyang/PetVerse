import AppKit
import SQLite3

extension SelfTest {
    func touchBody(_ app: DesktopController, face: Bool = false) throws {
        let rect = app.desktop.flip(app.panel.frame)
        let u: CGFloat = face ? 0.43 : 0.32
        let p = CGPoint(x: rect.minX + (app.pet.facingLeft ? 1-u : u) * rect.width,
                        y: rect.minY + (face ? 0.42 : 0.72) * rect.height)
        try mouse(.leftMouseDown, app, at: p)
        try mouse(.leftMouseUp, app, at: p)
        let deadline = try require(app.gesture.deadline, "实体触摸未进入单击判定")
        try expect(app.gesture.pendingTouch != nil, "直接触摸缺少凭据")
        app.settleClick(at: deadline)
    }

    private func people(_ app: DesktopController, bar: Bool = false) throws -> NSMenu {
        let root = NSMenu()
        app.populate(root, inMenuBar: bar)
        return try require(root.item(withTitle: "我的伙伴")?.submenu, "没有伙伴子菜单")
    }

    private func choose(_ title: String, on app: DesktopController, bar: Bool = false) throws {
        try app.withMenu(inMenuBar: bar) { root in
            let menu = try require(root.item(withTitle: "我的伙伴")?.submenu, "没有伙伴子菜单")
            let index = menu.indexOfItem(withTitle: title)
            try expect(index >= 0 && menu.items[index].isEnabled, "缺少伙伴菜单项")
            menu.performActionForItem(at: index)
        }
    }

    private func rename(_ name: String, in app: DesktopController) throws {
        try menu("改名…", on: app)
        let form = try require(app.profile?.view, "无法打开改名表单")
        form.nameField.stringValue = name
        form.confirm.performClick(nil)
        try expect(app.profile == nil && app.engine.name == name, "改名没有提交到当前伙伴")
    }

    private func inspectCard(_ app: DesktopController, _ id: CompanionIdentity) throws {
        try choose("查看身份卡…", on: app, bar: true)
        let surface = try require(app.identityCard, "身份卡没有打开")
        let view = surface.view, panel = surface.panel
        try expect(view.nameLabel.stringValue == app.engine.name &&
                   view.values.map(\.stringValue) == [id.instanceID, id.packID] &&
                   view.values.allSatisfy { $0.isSelectable && !$0.isEditable } &&
                   view.copyButtons.map { $0.accessibilityLabel() } == ["复制伙伴编号", "复制角色包编号"],
                   "身份卡内容、读屏名称或选择权限错误")
        var copies: [String] = []
        view.onCopy = { copies.append($0); return true }
        try expect(!panel.isVisible && panel.firstResponder === view.copyButtons[0], "身份卡焦点不在伙伴编号")
        try pageKey(36, in: panel)
        try pageKey(48, in: panel)
        try pageKey(49, in: panel)
        try expect(copies == [id.instanceID, id.packID], "键盘复制了错误编号")
        try pageKey(53, in: panel)
        try expect(app.identityCard == nil && panel.contentView == nil, "关闭身份卡后保留旧编号")
    }

    private func drawCards(_ speech: FrameworkSpeech) throws {
        // Never export a live ID, even one just generated in a temporary DB.
        let id = CompanionIdentity(epoch: 1, packID: "f0000000-0000-4000-8000-000000000001",
                                   instanceID: "a0000000-0000-4000-8000-000000000002")
        let long = String(repeating: "星月", count: 12)
        let form = ProfileCard(mode: .adoptAgain, name: "", art: art, speech: speech, simulated: true,
                               compact: true, availableWidth: 308)
        let host = ActionPanel(view: form, title: "模拟领养", movable: false)
        defer { host.close() }
        form.nameField.stringValue = long
        try export(form, "companions/new-narrow", scale: 1)
        try export(form, "companions/new-narrow-dark", dark: true, scale: 2)
        let labels = form.subviews.compactMap { $0 as? NSTextField }.filter { $0 !== form.nameField }
        try expect(form.bounds.height <= 428 && form.bounds.width == 308 && form.nameField.stringValue == long &&
                   form.nameField.lineBreakMode == .byTruncatingTail &&
                   labels.contains { $0.stringValue.contains("我的伙伴") } &&
                   labels.contains { $0.stringValue.contains("主动交流默认关闭") } &&
                   labels.allSatisfy { $0.stringValue != speech.compact && $0.intrinsicContentSize.width <= $0.frame.width &&
                       $0.intrinsicContentSize.height <= $0.frame.height }, "再领养提示截断或复用了首领引导")
        for (i, item) in form.subviews.enumerated() {
            try expect(form.bounds.contains(item.frame) &&
                       form.subviews.dropFirst(i+1).allSatisfy { !$0.frame.intersects(item.frame) }, "窄屏再领养控件重叠")
        }
        for narrow in [false, true] {
            let card = IdentityCard(name: narrow ? long : "月团", identity: id, portrait: art.portrait,
                                    available: narrow ? CGSize(width: 320, height: 440) : base.displays[0].usable.size,
                                    simulated: true)
            let panel = ActionPanel(view: card, title: "模拟身份", movable: false)
            defer { panel.close() }
            for dark in [false, true] {
                let name = "companions/identity" + (narrow ? "-narrow" : "") + (dark ? "-dark" : "")
                try export(card, name, dark: dark, scale: dark == narrow ? 2 : 1)
            }
            try expect(card.values.allSatisfy {
                $0.intrinsicContentSize.height <= $0.frame.height && $0.font?.isFixedPitch == true &&
                $0.accessibilityValue() == $0.stringValue
            }, "身份卡编号未完整显示或读屏值错误")
            for (i, item) in card.subviews.enumerated() {
                try expect(card.bounds.contains(item.frame) &&
                           card.subviews.dropFirst(i+1).allSatisfy { !$0.frame.intersects(item.frame) },
                           "身份卡控件重叠或越界")
            }
            try expect(!narrow || card.nameLabel.toolTip == long && card.nameLabel.lineBreakMode == .byTruncatingTail,
                       "长昵称缺少完整读法")
        }
    }

    private func checkPreview(in file: URL) throws {
        let source = try require(Bundle.main.resourceURL, "内置素材丢失").appendingPathComponent("starmoon")
        let dir = file.deletingLastPathComponent().appendingPathComponent("预览")
        try FileManager.default.copyItem(at: source, to: dir)
        let manifest = dir.appendingPathComponent("manifest.json")
        var json = try require(try JSONSerialization.jsonObject(with: Data(contentsOf: manifest)) as? [String:Any],
                               "清单读取失败")
        var events = try require(json["events"] as? [String:Any], "缺少事件表")
        events.removeValue(forKey: "answer.spark")
        events.removeValue(forKey: "pose.stand")
        json["events"] = events
        try JSONSerialization.data(withJSONObject: json).write(to: manifest)
        let custom = try Artwork(directory: dir)
        let before = try Data(contentsOf: file)
        for mode in [PV_OPEN_LOCAL, PV_OPEN_PREVIEW] {
            var result: UnsafeMutableRawPointer?
            let status = file.path.withCString { pv_open_pack_ex($0, custom.pack.handle, mode, &result) }
            try expect(status < 0 && result == nil, "外包意外接入持久库")
        }
        let engine = try Engine(art: custom, storage: .preview, uptime: { 0 }, calendarClock: { (1_700_000_000_000, 0) })
        try expect(engine.save(name: "", renaming: false), "临时包无法领养")
        let fixture = TalkFixture()
        let app = DesktopController(engine: engine, testDesktop: base, testSignals: fixture.signals,
                                    testPresenter: fixture.present)
        app.start(recover: true)
        defer { app.stop() }
        let context = NSMenu()
        app.populate(context, inMenuBar: false)
        try expect(custom.pack.supports(PV_EVT_POSE_REST) && !custom.pack.supports(PV_EVT_POSE_STAND) &&
                   engine.frame.event == PV_EVT_POSE_BASE && context.item(withTitle: "站起来") == nil &&
                   context.item(withTitle: "坐下") == nil, "缺少站姿的预览包在基础姿态提供了无效命令")
        // The preview's temperament determines when its first rest begins.
        for _ in 0..<600 {
            guard engine.step(100) else { throw PetError.test("预览等待休息姿态时推进失败") }
            if engine.frame.event == PV_EVT_POSE_REST { break }
        }
        app.render()
        let rest = NSMenu()
        app.populate(rest, inMenuBar: true)
        try expect(engine.frame.idle && engine.frame.event == PV_EVT_POSE_REST &&
                   rest.item(withTitle: "站起来") == nil, "未进入无站姿包的休息状态")
        try expect(rest.item(withTitle: "坐下") == nil, "预览菜单出现姿态命令")
        try legacy(.sit, on: app)
        try expect(engine.frame.event == PV_EVT_POSE_BASE, "休息时公开接口不能坐回基础姿态")
        app.showProfile(.adoptAgain)
        try expect(context.item(withTitle: "我的伙伴") == nil && app.profile == nil && engine.companions() == nil,
                   "临时预览承诺保留原伙伴")
        app.showProfile(.rename)
        let rename = try require(app.profile?.view, "预览改名表单缺失")
        try expect(rename.subviews.compactMap { $0 as? NSTextField }.contains { $0.stringValue.contains("仅本次预览生效，不写入本地档案") },
                   "临时改名未说明保存范围")
        rename.dismissButton.performClick(nil)
        try selectTalk("看看示例", on: app)
        let after = try Data(contentsOf: file)
        try expect(app.proactive.view?.drawn == true && fixture.idleReads == 0 && fixture.gateReads == 0 &&
                   !engine.proactive.available && engine.proactive.hasExamples && engine.proactive.next_ms == 0 &&
                   engine.example(id: 19) == nil && engine.example(id: 26) == nil && engine.example(id: 7) != nil &&
                   engine.example(id: 3) != nil && before == after, "预览越权、过滤异常或污染档案")
    }

    @discardableResult
    private func checkTraits(_ engine: Engine, in file: URL, count: Int) throws -> Int32 {
        var db, row: OpaquePointer?
        defer { sqlite3_finalize(row); sqlite3_close(db) }
        let sql = """
            SELECT seed, trait_version, p.instance_id, p.pack_id, s.epoch, l.reward_left_ms, r.options,
                   (SELECT count(*) FROM pet JOIN pet_life USING(instance_id)
                      JOIN pet_proactive USING(instance_id) JOIN pack USING(pack_id)),
                   (SELECT user_version FROM pragma_user_version)
            FROM pet p JOIN pet_life l USING(instance_id) JOIN pet_proactive r USING(instance_id)
                 JOIN app_state s ON s.active_instance_id=p.instance_id
            """
        try expect(sqlite3_open_v2(file.path, &db, SQLITE_OPEN_READONLY, nil) == SQLITE_OK &&
                   sqlite3_prepare_v2(db, sql, -1, &row, nil) == SQLITE_OK && sqlite3_step(row) == SQLITE_ROW,
                   "系统 SQLite 不能读取核心创建的关系")
        let snapshot = try require(engine.life, "缺少性格快照")
        let id = try require(engine.identity, "无法读取活动身份")
        var seed = UInt64(bitPattern: sqlite3_column_int64(row, 0))
        func axis() -> UInt32 {
            seed &+= 0x9e3779b97f4a7c15
            var z = seed
            z = (z ^ (z >> 30)) &* 0xbf58476d1ce4e5b9
            z = (z ^ (z >> 27)) &* 0x94d049bb133111eb
            return UInt32((z ^ (z >> 31)) % 101)
        }
        try expect(sqlite3_column_int(row, 1) == 1 && snapshot.activity == axis() && snapshot.curiosity == axis() &&
                   String(cString: sqlite3_column_text(row, 2)) == id.instanceID &&
                   String(cString: sqlite3_column_text(row, 3)) == id.packID &&
                   sqlite3_column_int64(row, 4) == id.epoch &&
                   sqlite3_column_int(row, 5) == snapshot.reward_left_ms &&
                   sqlite3_column_int(row, 6) == engine.proactive.saved_options && sqlite3_column_int(row, 7) == count,
                   "种子、两轴性格、授权、冷却或关系未按伙伴恢复")
        let version = sqlite3_column_int(row, 8)
        try expect(version == 5, "原生组件读出的版本不符")
        return version
    }

    private func checkSameFrame(_ app: DesktopController, _ b: String, _ a: String) throws {
        let e = app.engine
        app.trigger(.recover)
        let pose = e.frame
        let control = NSMenu()
        app.populate(control, inMenuBar: true)
        let old = try require(e.identity, "切换前身份丢失")
        let ticket = try require(e.probe(pose, u: 0.32, v: 0.72), "同姿旧票无法取得")
        let menuTicket = try require(e.intent(pose, accepting: false, origin: old.epoch), "缺少菜单抚摸凭据")
        let view = app.pet
        try choose(b, on: app)
        app.trigger(.recover)
        // The first two slots held a body press and menu intent for A.
        // Now exercise an actual unresolved single click for B on return.
        let active = app.pet
        let size = e.frame.size
        let pressPoint = CGPoint(x: size * (active.facingLeft ? 0.68 : 0.32), y: size * 0.28)
        for type in [NSEvent.EventType.leftMouseDown, .leftMouseUp] {
            let event = try require(NSEvent.mouseEvent(with: type, location: pressPoint, modifierFlags: [],
                timestamp: e.uptime() + 0.02, windowNumber: app.panel.windowNumber, context: nil, eventNumber: 1,
                clickCount: 1, pressure: 1), "无法构造换人前单击")
            if type == .leftMouseDown { active.mouseDown(with: event) } else { active.mouseUp(with: event) }
        }
        let pending = try require(app.gesture.pendingTouch, "切换前未形成待判定单击")
        let deadline = try require(app.gesture.deadline, "切换前没有双击截止时间")
        try choose(a, on: app)
        app.settleClick(at: deadline)
        try expect(app.gesture.deadline == nil && !app.gesture.isDown && e.life?.reward_left_ms == 0 &&
                   pv_commit_touch(e.handle, pending.token) == PV_PACK_REJECTED, "旧单击在新伙伴身上结算")
        app.trigger(.recover)
        let now = e.frame
        try expect(e.identity?.instanceID == old.instanceID && e.epoch != old.epoch &&
                   now.physical == pose.physical && now.input_stamp != pose.input_stamp &&
                   e.probe(pose, u: 0.32, v: 0.72) == nil && e.commit(ticket) == PV_STALE_EPOCH &&
                   e.intent(pose, accepting: false, origin: e.epoch) == nil &&
                   pv_commit_touch(e.handle, menuTicket.token) == PV_PACK_REJECTED &&
                   pv_commit_touch(e.handle, ticket.token) == PV_PACK_REJECTED, "同像素换人后误收旧帧或票据")
        app.menuWillOpen(control)
        try expect(!app.busy, "旧菜单的打开回调干扰当前伙伴")
        app.trackMenu(true)
        app.menuDidClose(control)
        try expect(app.busy, "旧菜单的收起回调关闭了新菜单")
        app.trackMenu(false)
        control.performActionForItem(at: control.indexOfItem(withTitle: "暂停自主活动"))
        _ = view.accessibilityPerformPress()
        let delayed = try require(NSEvent.mouseEvent(with: .leftMouseDown,
            location: CGPoint(x: 50, y: 50), modifierFlags: [], timestamp: 1, windowNumber: app.panel.windowNumber,
            context: nil, eventNumber: 1, clickCount: 2, pressure: 1), "无法创建延迟合成输入")
        app.pet.mouseDown(with: delayed)
        try expect(e.frame.paused == now.paused && e.frame.input_stamp == now.input_stamp &&
                   !app.gesture.isDown && app.interaction == nil &&
                   pv_command(e.handle, old.epoch, PV_CMD_PAUSE) == PV_STALE_EPOCH &&
                   pv_perform(e.handle, old.epoch, 0) == PV_STALE_EPOCH &&
                   pv_proactive_set(e.handle, old.epoch, PV_PRO_ON) == PV_STALE_EPOCH &&
                   pv_rename(e.handle, old.epoch, "迟到") == PV_STALE_EPOCH, "同名切回后旧命令仍有效")
    }

    private func checkWriteFeedback(_ app: DesktopController, status: Int32) throws {
        let stale = status == PV_STALE_EPOCH
        let name = app.engine.name
        try menu("改名…", on: app)
        let form = try require(app.profile?.view, "写入失败测试缺少改名表单")
        form.nameField.stringValue = "未提交"
        try sendButtonAction(form.confirm)
        let message = stale ? "档案已更改，请重新打开应用。" : "档案正忙，昵称未保存。请稍后再试。"
        try expect(app.engine.nameStatus == status && app.engine.name == name && app.profile?.view === form &&
                   form.subviews.compactMap { $0 as? NSTextField }.contains { !$0.isHidden && $0.stringValue == message },
                   "改名未区分写忙和档案过期，或未保留原名与表单")
        try sendButtonAction(form.dismissButton)
        try menu("大一些（104 点）", on: app, setting: true)
        let bar = NSMenu()
        app.populate(bar, inMenuBar: true)
        let settings = try require(bar.item(withTitle: "设置")?.submenu, "缺少设置子菜单")
        let hint = stale ? "档案已更改，请重新打开应用" : "设置未保存，请稍后重试"
        try expect(app.engine.preferenceStatus == status && app.engine.frame.size == 96 &&
                   settings.item(withTitle: hint)?.isEnabled == false &&
                   settings.item(withTitle: "标准大小（96 点）")?.state == .on &&
                   settings.item(withTitle: "大一些（104 点）")?.state == .off,
                   "偏好未区分写忙和档案过期，或错误改变了菜单勾选")
    }

    private func checkStaleWriters(in temp: URL) throws {
        let file = try seededFile(in: temp, seed: 10)
        let owner = try makeEngine(storage: .file(file), uptime: { 0 })
        owner.bounds(base.flip(base.displays[0].usable))
        let stale = try makeEngine(storage: .file(file), uptime: { 0 })
        let old = try require(stale.identity, "无法取得并行句柄身份")
        try expect(owner.switchTo(.adopt("月团"), origin: old.epoch), "并行句柄测试无法再领养")
        owner.bounds(base.flip(base.displays[0].usable))
        try expect(!stale.save(name: "过期", renaming: true) && stale.nameStatus == PV_STALE_EPOCH &&
                   stale.name == "团团", "并行改名未拒绝陈旧代次")
        stale.send(.size104)
        let reader = try makeEngine(storage: .file(file), uptime: { 0 })
        try expect(stale.preferenceStatus == PV_STALE_EPOCH && stale.frame.size == 96 &&
                   reader.identity == owner.identity && reader.name == "月团" && reader.frame.size == 96,
                   "并行设置未拒绝陈旧代次或覆盖当前伙伴")
        let app = DesktopController(engine: stale, testDesktop: base)
        app.start(recover: true)
        defer { app.stop() }
        try checkWriteFeedback(app, status: PV_STALE_EPOCH)
    }

    private func checkLateInvitation(in temp: URL) throws {
        let signals = TalkFixture()
        let app = try talkHost(signals, file: seededFile(in: temp, seed: 12))
        defer { app.stop() }
        try enableTalk(app)
        let invitation = try nextTalk(app, signals, within: 180_000)
        let respond = try require(invitation.onAction, "原邀请缺少回调")
        let e = app.engine, token = e.proactive.token, origin = e.epoch
        try expect(token != 0 && invitation.choices.count == 2, "旧主动邀请缺失")
        try choose("再领养…", on: app)
        let form = try require(app.profile?.view, "未能从邀请切到再领养")
        form.confirm.performClick(nil)
        let stamp = e.frame.input_stamp, samples = signals.idleReads, gates = signals.gateReads
        respond(.yes)
        try expect(e.epoch != origin && e.report(PV_PRO_YES, token: token) == nil &&
                   e.proactive.options == 0 && e.proactive.token == 0 && !app.proactive.active &&
                   app.proactive.view == nil && invitation.isHidden && invitation.window == nil &&
                   e.frame.input_stamp == stamp && signals.idleReads == samples && signals.gateReads == gates,
                   "旧主动邀请、答复或采样串入新档案")
    }

    private func checkFrameworkAndEffects(_ clock: Clock) throws {
        let app = try lifeHost(clock)
        defer { app.stop() }
        let e = app.engine
        let feedback = app.feedback.view
        let panel = PetPanel(view: feedback, passive: true)
        defer { panel.close() }
        let life = try require(e.life, "菜单抚摸前缺少生活快照")
        feedback.progress = 0.75
        try keyboardItem(e.speech.pat, on: app)
        try expect(e.frame.event == PV_EVT_TOUCH_PAT && feedback.progress == 0.75 &&
                   e.life?.mood == life.mood && e.life?.reward_left_ms == life.reward_left_ms &&
                   e.life?.calm_habit == life.calm_habit, "菜单抚摸误发特效或直接接触奖励")
        for face in [false, true] {
            app.trigger(.recover)
            feedback.affectionate = face
            try touchBody(app, face: face)
            try expect(feedback.affectionate != face && !feedback.reduced && feedback.progress == 0 &&
                       e.frame.event == (face ? PV_EVT_TOUCH_PART : PV_EVT_TOUCH_PAT), "触摸返回的特效没有按类型显示")
            feedback.progress = 0.36
            try export(feedback, face ? "companions/effects/spark" : "companions/effects/heart")
        }
        app.trigger(.recover)
        app.showInteraction()
        let chat = try require(app.interaction?.view, "无法打开框架互动")
        try expect(chat.choices.map(\.title) == e.speech.choices && chat.message == e.speech.welcome.text &&
                   chat.line.style == .cloud, "框架欢迎和按钮接入错误")
        var read = Set([chat.message])
        for button in chat.choices {
            for _ in 0..<4 {
                try sendButtonAction(button)
                try expect(read.insert(chat.message).inserted && chat.speech.contentFits &&
                           chat.speech.lineText.replacingOccurrences(of: "\n", with: "") == chat.message,
                           "互动内容重复、为空或未按原文显示")
                _ = try capture(chat)
            }
        }
        try expect(read.count == 13 && chat.speech.drawn, "三组台词没有全部实际绘制")
    }

    func testCompanions(in temp: URL) throws {
        try FileManager.default.createDirectory(at: output.appendingPathComponent("companions/effects"),
                                                withIntermediateDirectories: true)
        let file = temp.appendingPathComponent("profiles-v4.sqlite3")
        let clock = Clock()
        let app = try lifeHost(clock, storage: .file(file))
        defer { app.stop() }
        let e = app.engine
        try drawCards(e.speech)
        let a = try require(e.identity, "首位伙伴身份缺失")
        try expect(a.packID == art.pack.text(PV_TEXT_ID) && a.instanceID != a.packID && a.epoch > 0, "首领身份错误")
        try inspectCard(app, a)
        try rename("星团", in: app)
        try choose("再领养…", on: app)
        let form = try require(app.profile, "再领养入口失效")
        let input = form.view.nameField
        try expect(form.view.mode == .adoptAgain && form.panel.initialFirstResponder === input &&
                   input.accessibilityLabel()?.contains("昵称") == true, "再领养没有昵称焦点或读屏标签")
        try expect(form.panel.makeFirstResponder(input), "无法让输入框接收焦点")
        let editor = try require(input.currentEditor() as? NSTextView, "没有系统字段编辑器")
        editor.setMarkedText("xing", selectedRange: NSRange(location: 4, length: 0),
                             replacementRange: NSRange(location: NSNotFound, length: 0))
        form.view.confirm.performClick(nil)
        try expect(editor.hasMarkedText() && app.profile?.view === form.view && e.identity == a, "输入法选字被当成提交")
        editor.unmarkText()
        input.stringValue = "星团"
        form.panel.makeFirstResponder(form.view.confirm)
        try export(form.view, "companions/new")
        try export(form.view, "companions/new-dark", dark: true, scale: 1)
        try pageKey(53, in: form.panel)
        try expect(app.profile == nil && e.identity == a && e.companions()?.count == 1, "取消再领养修改档案")
        try enableTalk(app, idle: false)
        try menu("大一些（104 点）", on: app, setting: true)
        try menu("减弱动效", on: app, setting: true)
        try touchBody(app)
        let stateA = try require(e.life, "伙伴 A 生活快照缺失")
        try expect(stateA.reward_left_ms == 5000 && app.feedback.view.reduced &&
                   app.feedback.view.affectionate, "A 的冷却、心形或减弱效果错误")
        try checkTraits(e, in: file, count: 1)
        let oldMenu = NSMenu()
        app.populate(oldMenu, inMenuBar: false)
        let oldTalk = try require(talkMenu(app), "主动菜单缺失")
        try menu("改名…", on: app)
        let oldForm = try require(app.profile?.view, "缺少原改名回调")
        let save = try require(oldForm.onSave, "改名回调未设置")
        oldForm.dismissButton.performClick(nil)
        app.showInteraction()
        let oldChat = try require(app.interaction?.view, "旧互动缺失")
        let reply = try require(oldChat.onReply, "旧回复回调缺失")
        app.closeInteraction()
        app.trigger(.sit)
        try choose("再领养…", on: app)
        let second = try require(app.profile?.view, "未打开第二次领养")
        second.nameField.stringValue = "星团"
        let oldPet = app.pet, stamp = e.frame
        let ticket = try require(e.probe(stamp, u: 0.32, v: 0.72), "未保留原始触摸票")
        second.confirm.performClick(nil)
        let b = try require(e.identity, "再次领养无身份")
        try expect(app.profile == nil && b.epoch != a.epoch && b.packID == a.packID && b.instanceID != a.instanceID &&
                   e.name == "星团" && app.pet !== oldPet && oldPet.input == nil && !app.gesture.isDown &&
                   app.gesture.deadline == nil && app.hoverPoint == nil && e.support == 0 &&
                   e.proactive.options == 0 && e.life?.reward_left_ms == 0 && e.frame.size == 96 && e.frame.reduced == 0,
                   "同名领养没有建立全新独立档案")
        app.trigger(.recover)
        let stateB = try require(e.life, "伙伴 B 生活快照缺失")
        let roster = try people(app, bar: true)
        let same = roster.items.filter { $0.title.contains("星团") }
        try expect(same.count == 2 && same[0].title != same[1].title && same.filter { $0.state == .on }.count == 1 &&
                   roster.items.allSatisfy { !$0.title.contains(b.packID) && !$0.title.contains(b.instanceID) },
                   "重复昵称无法区分、缺少系统选中勾或泄漏编号")
        try inspectCard(app, b)
        try rename("小月", in: app)
        try checkTraits(e, in: file, count: 2)
        try checkPreview(in: file)
        func replayLateEvents() throws {
            let current = e.frame
            let currentID = e.identity, oldName = e.name, options = e.proactive.options
            oldMenu.performActionForItem(at: oldMenu.indexOfItem(withTitle: "暂停自主活动"))
            oldTalk.performActionForItem(at: oldTalk.indexOfItem(withTitle: "允许主动说话"))
            let staleSave = save("迟到")
            try expect(!staleSave && reply(.greet) == nil && e.commit(ticket) == PV_STALE_EPOCH &&
                       pv_commit_touch(e.handle, ticket.token) == PV_PACK_REJECTED &&
                       e.probe(stamp, u: 0.32, v: 0.72) == nil && e.identity == currentID && e.name == oldName &&
                       e.frame.input_stamp == current.input_stamp && e.frame.paused == current.paused &&
                       e.proactive.options == options && !current.poseChanged(since: e.frame),
                       "旧菜单、改名、回复、视觉帧或触摸票串入新伙伴")
        }
        try replayLateEvents()
        let writer = TestWriter(file)
        try expect(writer.lock(), "双伙伴写锁获取失败")
        try checkWriteFeedback(app, status: PV_STORE_BUSY)
        try selectTalk("允许主动说话", on: app)
        try expect(e.proactive.options == 0 && !app.proactive.active, "写锁下错误授予权限")
        try choose("再领养…", on: app)
        let blocked = try require(app.profile?.view, "写锁期间没有再领养表单")
        blocked.confirm.performClick(nil)
        try expect(e.identity == b && app.profile != nil && e.companions()?.count == 2, "写锁期间创建了新伙伴")
        blocked.dismissButton.performClick(nil)
        try expect(writer.unlock(), "双伙伴写锁释放失败")
        app.stop()

        let reopened = try lifeHost(clock, storage: .file(file))
        defer { reopened.stop() }
        let live = reopened.engine
        try expect(live.identity == b && live.name == "小月" && live.life?.activity == stateB.activity &&
                   live.life?.curiosity == stateB.curiosity && live.frame.size == 96 && live.proactive.options == 0,
                   "重开未恢复 B 的身份、性格、名称或状态")
        try checkTraits(live, in: file, count: 2)
        let toA = try people(reopened)
        let firstTitle = try require(toA.items.first { $0.title.contains("星团") }?.title, "无法找到原伙伴")
        clock.advance(35 * 60_000)
        try choose(firstTitle, on: reopened)
        let back = try require(live.identity, "切换后身份丢失")
        let restored = try require(live.life, "切回 A 后快照缺失")
        try expect(back.instanceID == a.instanceID && back.packID == a.packID && back.epoch != a.epoch &&
                   live.name == "星团" && live.frame.size == 104 && live.frame.reduced == 1 &&
                   live.proactive.options == PV_PRO_ON && restored.activity == stateA.activity &&
                   restored.curiosity == stateA.curiosity && restored.reward_left_ms == 0 &&
                   restored.energy == stateA.energy + 11 && restored.mood == stateA.mood &&
                   restored.flags & (PV_LIFE_REUNION_PENDING | PV_LIFE_REUNION_ACTIVE) == 0,
                   "切回 A 后档案混淆、离线结算错误或补演重逢")
        try checkTraits(live, in: file, count: 2)
        let toB = try people(reopened)
        let secondTitle = try require(toB.items.first { $0.title.contains("小月") }?.title, "无法找到新伙伴")
        try expect(writer.lock(), "撤权写锁失败")
        try selectTalk("允许主动说话", on: reopened)
        try choose(secondTitle, on: reopened)
        try expect(live.identity == back && live.proactive.options == 0 && live.proactive.saved_options == PV_PRO_ON &&
                   live.proactive.flags & PV_PRO_DIRTY != 0 && !reopened.proactive.active, "未落盘撤权被跨档切换绕过")
        try expect(writer.unlock(), "撤权写锁释放失败")
        try choose(secondTitle, on: reopened)
        try expect(live.identity?.instanceID == b.instanceID && live.proactive.options == 0, "解除写锁后未恢复切换")
        try choose(firstTitle, on: reopened)
        try expect(live.identity?.instanceID == a.instanceID && live.proactive.saved_options == 0 &&
                   live.life?.energy == restored.energy && live.life?.activity == restored.activity,
                   "A→B→A 补存撤权、能量或性格错误")
        let version = try checkTraits(live, in: file, count: 2)
        try checkStaleWriters(in: temp)
        try checkLateInvitation(in: temp)
        try checkSameFrame(reopened, secondTitle, firstTitle)
        try checkFrameworkAndEffects(clock)
        facts["companions"] = [
            "schema": art.pack.info.schema, "store_version": version, "distinct_instances": a.instanceID != b.instanceID,
            "same_pack": a.packID == b.packID, "reopened_active": true, "state_isolated": true,
            "stale_input_rejected": true, "preview_isolated": true, "menu_switch": true, "framework_speech": true
        ] as [String: Any]
    }
}
