import AppKit

extension SelfTest {
    private func invoke(_ title: String, in menu: NSMenu) throws {
        let index = menu.indexOfItem(withTitle: title)
        try expect(index >= 0 && menu.items[index].isEnabled, "未启用正式菜单项「\(title)」")
        menu.performActionForItem(at: index)
    }

    func saveFirst(_ file: URL, root: URL, role: Builtin, index: Int, name: String) throws -> CompanionIdentity {
        let fixture = TalkFixture()
        let launch = coldStart(file, root: root, fixture: fixture)
        defer { launch.stop() }
        let form = try require(launch.form, "独立空档未进入初遇")
        let panel = try require(launch.panel, "缺少初遇窗口")
        form.nameField.stringValue = "  " + name + " "
        try sendButtonAction(form.cards[1-index])
        try sendButtonAction(form.cards[index])
        try expect(form.selected?.role == role && !FileManager.default.fileExists(atPath: file.path),
                   "切卡提前建库或选错角色")
        if name.isEmpty {
            try expect(panel.makeFirstResponder(form.confirm), "默认名确认按钮未接收焦点")
            try pageKey(role == .starmoon ? 36 : 76, in: panel)
        } else {
            try expect(panel.makeFirstResponder(form.nameField), "昵称框未接收焦点")
            let editor = try require(form.nameField.currentEditor() as? NSTextView, "未创建昵称编辑器")
            editor.string = " " + name + " "
            form.confirm.performClick(nil)
        }
        let app = try require(launch.desktop, "领养未完成，\(form.problem)")
        let engine = app.engine
        let id = try require(engine.identity, "领养缺少身份")
        let expected = name.isEmpty ? engine.art.pack.text(PV_TEXT_DEFAULT_NAME) : name
        try expect(launch.form == nil && !launch.ready && !form.confirm.isEnabled &&
                   engine.mode == PV_OPEN_SINGLE && engine.mode == 3 && engine.persistent && !engine.preview &&
                   id.packID == role.rawValue && id.packID == engine.art.pack.text(PV_TEXT_ID) &&
                   id.epoch > 0 && CompanionIdentity.validID(id.instanceID) && id.instanceID != id.packID &&
                   engine.name == expected && engine.life?.days == 1 && engine.frame.size == 96 &&
                   engine.proactive.available && engine.proactive.options == 0 && !app.proactive.active &&
                   app.interaction == nil && app.profile == nil && !app.panel.isVisible, "首领身份、授权或初始帧有误")
        try pageKey(36, in: panel)
        try expect(engine.identity == id && launch.desktop === app, "旧确认回调重复领养")
        for _ in 0..<150 where !engine.frame.idle {
            let interval = try require(app.nextWake, "初次落地动作停表")
            fixture.advance(app, Int((interval * 1000).rounded()))
        }
        try expect(engine.frame.idle && app.pet.sprite != nil && app.pet.tile == engine.frame.tile, "伙伴未正常落地")
        try checkSingleCommands(app, id: id)
        try checkSingleMenus(app, id: id, role: role)
        try enableTalk(app, idle: false)
        try expect(engine.proactive.saved_options == PV_PRO_ON, "主动交流设置未落盘")
        let stored = try Engine.localIdentity(file)
        try expect(stored == id && fixture.idleReads == 0, "存档身份改变或擅读空闲信号")
        return id
    }

    private func checkSingleCommands(_ app: DesktopController, id: CompanionIdentity) throws {
        let engine = app.engine
        app.showProfile(.adoptAgain)
        app.showProfile(.adopt)
        try expect(app.profile == nil && !engine.allowsMultiple && engine.companions() == nil &&
                   !app.changeCompanion(.select(id.instanceID), origin: id.epoch) &&
                   !app.changeCompanion(.adopt("拦截"), origin: id.epoch) &&
                   !engine.switchTo(.adopt("拦截"), origin: id.epoch) &&
                   !engine.switchTo(.select(id.instanceID), origin: id.epoch), "宿主命令仍允许增领或切换")
        let pack = engine.art.pack.handle
        let add = pv_adopt_new(engine.handle, id.epoch, pack, "拦截")
        let pick = id.instanceID.withCString { pv_select_instance(engine.handle, id.epoch, pack, $0) }
        try expect(add == PV_PACK_REJECTED && pick == PV_PACK_REJECTED &&
                   pv_adopt(engine.handle, "重试") != PV_PACK_OK && engine.identity == id,
                   "核心未拒绝重复领养或重新选择当前实例")
    }

    private func checkSingleMenus(_ app: DesktopController, id: CompanionIdentity, role: Builtin) throws {
        let engine = app.engine
        func commands(_ menu: NSMenu) -> [String] {
            menu.items.flatMap { [$0.title] + ($0.submenu.map(commands) ?? []) }
        }
        for bar in [false, true] {
            let menu = NSMenu()
            let acts = try require(app.populate(menu, inMenuBar: bar), "缺少表演菜单")
            let titles = commands(menu)
            try expect(!titles.contains(where: { $0.contains("领养") || $0.contains("切换") ||
                       $0.contains("商城") || $0 == "我的伙伴" }) &&
                       ["改名…", "找回桌宠", "设置", "查看身份卡…", "主动交流"].allSatisfy(titles.contains) &&
                       acts.items.map(\.title) == engine.menuLabels && acts.items.count == (role == .starmoon ? 6 : 7),
                       "正式菜单混入多伙伴功能或遗漏角色功能")
            try invoke("查看身份卡…", in: menu)
            let identity = try require(app.identityCard, "正式身份卡未出现")
            try expect(identity.view.values.map(\.stringValue) == [id.instanceID, id.packID] &&
                       identity.view.nameLabel.stringValue == engine.name, "正式身份卡绑定错误")
            try pageKey(53, in: identity.panel)
            let settings = try require(menu.item(withTitle: "设置")?.submenu, "设置子菜单缺失")
            try invoke(bar ? "标准大小（96 点）" : "大一些（104 点）", in: settings)
            try expect(engine.frame.size == (bar ? 96 : 104) && app.panel.frame.width == engine.frame.size &&
                       app.pet.sprite != nil, "正式设置大小和画面不一致")
        }
        let menu = NSMenu()
        let acts = try require(app.populate(menu, inMenuBar: true), "伙伴表演不可用")
        try invoke(role == .starmoon ? "洗脸" : "撑伞", in: acts)
        try expect(app.lastPerformance == 1 && engine.identity == id, "角色表演分派不正确")
        try invoke("找回桌宠", in: menu)
        let settings = try require(menu.item(withTitle: "设置")?.submenu, "设置缺失")
        try invoke("大一些（104 点）", in: settings)
        try invoke("减弱动效", in: settings)
        try expect(engine.frame.size == 104 && engine.frame.reduced == 1 && engine.preferenceStatus == PV_PACK_OK,
                   "设置未生效")
    }

    func restoreFirst(_ file: URL, root: URL, expected: CompanionIdentity, name: String) throws {
        let fixture = TalkFixture()
        do {
            let launch = coldStart(file, root: root, fixture: fixture)
            defer { launch.stop() }
            let app = try require(launch.desktop, "同版重开未直达原伙伴")
            let engine = app.engine
            try expect(launch.panel == nil && engine.identity == expected && engine.name == name &&
                       engine.frame.size == 104 && engine.frame.reduced == 1 &&
                       engine.proactive.saved_options == PV_PRO_ON && app.proactive.active &&
                       app.proactive.view == nil && engine.art.pack.text(PV_TEXT_ID) == expected.packID &&
                       !engine.speech.welcome.text.isEmpty && app.interaction == nil, "重启后身份、昵称、话术或设置丢失")
            try selectTalk("允许主动说话", on: app, bar: true)
            try expect(engine.proactive.saved_options == 0 && !app.proactive.active, "撤销授权未成功")
            let menu = NSMenu()
            app.populate(menu, inMenuBar: false)
            try invoke("改名…", in: menu)
            let rename = try require(app.profile?.view, "正式改名页未出现")
            rename.nameField.stringValue = "小伙伴"
            try sendButtonAction(rename.confirm)
            try expect(engine.name == "小伙伴" && engine.identity == expected && app.profile == nil, "改名改变身份")
        }
        let again = coldStart(file, root: root, fixture: fixture)
        defer { again.stop() }
        let app = try require(again.desktop, "改名后无法重新打开")
        try expect(app.engine.name == "小伙伴" && app.engine.identity == expected &&
                   app.engine.proactive.saved_options == 0 && again.panel == nil, "改名或撤权未持久化")
    }
}
