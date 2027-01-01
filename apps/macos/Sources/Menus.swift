import AppKit

extension DesktopController: NSMenuDelegate {
    // Only the active synchronous tracking stack holds a grant. Snapshotting
    // a menu, copying an item or replaying its target cannot start a visit.
    final class MenuID {}
    fileprivate enum Management {
        case adoptAgain, identity, select(String), rename, help, quit, example, permission(UInt32)
        case pause, resume, small, large, reduce, normal, recover, desk(UInt32), book(DeskBook.Page)
    }
    fileprivate enum Operation {
        case chat, touch(PvFrameEx), invite, bubble, echo, jump(UInt32), manual(UInt32)
    }
    fileprivate enum Command {
        case manage(Management), play(Operation)
    }

    @MainActor fileprivate final class Selection {
        let id: MenuID
        let command: Command
        let title: String
        let enabled: Bool
        weak var entry: NSMenuItem?
        weak var parent: NSMenu?

        init(_ item: NSMenuItem, in menu: NSMenu, id: MenuID, command: Command) {
            self.id = id
            self.command = command
            title = item.title
            enabled = item.isEnabled
            entry = item
            parent = menu
        }

        func valid(in visit: MenuVisit) -> Bool {
            guard id === visit.id, enabled, let entry, entry.isEnabled, !entry.isHidden,
                  entry.title == title, let parent, entry.menu === parent,
                  entry.representedObject as? Selection === self else { return false }
            var level = parent
            while level !== visit.root {
                guard let up = level.supermenu,
                      up.items.contains(where: { $0.submenu === level && $0.isEnabled && !$0.isHidden })
                else { return false }
                level = up
            }
            return true
        }
    }

    @MainActor final class MenuVisit {
        static let timeout: TimeInterval = 12
        let root = NSMenu()
        fileprivate let id = MenuID()
        let keyboard: Bool
        let origin: UInt64
        let opened: TimeInterval
        var tracking = false
        var cancelled = false
        var offer: PvLedgeState?
        fileprivate var selected: Selection?
        var choice: UInt32? {
            guard case .play(.jump(let direction)) = selected?.command else { return nil }
            return direction
        }
        var wantsBubble: Bool {
            if case .play(.bubble) = selected?.command { return true }
            return false
        }

        init(keyboard: Bool, engine: Engine) {
            self.keyboard = keyboard
            origin = engine.epoch
            opened = engine.uptime()
        }
        var expiry: TimeInterval? { keyboard && !cancelled ? opened + Self.timeout : nil }
        func expired(at now: TimeInterval) -> Bool { keyboard && (now < opened || now >= opened + Self.timeout) }

        func disable() {
            offer = nil
            root.item(withTitle: "向左跳")?.isEnabled = false
            root.item(withTitle: "向右跳")?.isEnabled = false
        }
    }

    func installStatusItem() -> NSStatusItem {
        let status = NSStatusBar.system.statusItem(withLength: NSStatusItem.squareLength)
        let image = NSImage(systemSymbolName: "moon.stars.fill", accessibilityDescription: art.pack.text(PV_TEXT_DISPLAY_NAME))
        image?.isTemplate = true
        status.button?.image = image
        status.button?.toolTip = "PetVerse · " + art.pack.text(PV_TEXT_DISPLAY_NAME)
        if let button = status.button { bindStatusAction(button) }
        return status
    }

    func bindStatusAction(_ button: NSButton) {
        statusButton = button
        button.target = self
        button.action = #selector(showStatusMenu(_:))
        button.sendAction(on: [.leftMouseDown, .rightMouseDown])
    }

    @objc private func showStatusMenu(_ source: Any?) {
        guard let sender = source as? NSButton, sender === statusButton else { return }
        withMenu(inMenuBar: true) { root in
            if offscreen { replayManagement?(root) }
            else { root.popUp(positioning: nil, at: NSPoint(x: 0, y: sender.bounds.maxY), in: sender) }
        }
    }

    func showContextMenu(_ event: NSEvent) {
        guard currentInput(event), event.window === panel,
              pet.containsBody(pet.convert(event.locationInWindow, from: nil)) else { return }
        withMenu(inMenuBar: false) { root in
            if offscreen { replayManagement?(root) }
            else { NSMenu.popUpContextMenu(root, with: event, for: pet) }
        }
    }

    func withMenu(inMenuBar: Bool, track: (NSMenu) throws -> Void) rethrows {
        guard canManage(inMenuBar: inMenuBar), menuVisit == nil, keyboardRequest == nil else {
            cancelMenus()
            return
        }
        let visit = MenuVisit(keyboard: false, engine: engine)
        try withVisit(visit, inMenuBar: inMenuBar, track: track)
    }

    func openOperations(from source: ProfileCard, origin: UInt64) {
        guard let help = profile, help.view === source, source.window === help.panel, source.mode == .help, accepts(origin),
              source.keyboard?.isEnabled == true, offscreen || help.panel.isKeyWindow,
              keyboardRequest == nil, menuVisit == nil, !dormant else { return }
        // Only the request survives orderOut. No old pose, direction, contact
        // or pointer input travels from the help panel into the new menu.
        let request = MenuID()
        keyboardRequest = request
        dismissProfile()
        guard keyboardRequest === request else { return }
        keyboardRequest = nil
        guard accepts(origin), keyboardReady, !busy, menuVisit == nil else { return }
        let visit = MenuVisit(keyboard: true, engine: engine)
        withVisit(visit, inMenuBar: false) { root in
            if offscreen { replayOperations?(root) }
            else if !root.popUp(positioning: nil, at: NSPoint(x: pet.bounds.maxX, y: pet.bounds.maxY), in: pet) {
                cancelMenus()
            }
        }
    }

    private func withVisit(_ visit: MenuVisit, inMenuBar: Bool, track: (NSMenu) throws -> Void) rethrows {
        invalidateJump()
        menuVisit = visit
        defer { finishMenu(visit) }
        trackMenu(true)
        guard current(visit) else { return }
        if visit.keyboard {
            beginJump(visit)
            guard current(visit) else { return }
            populateOperations(visit)
        } else {
            populate(visit.root, inMenuBar: inMenuBar, id: visit.id)
        }
        visit.root.delegate = self
        visit.tracking = true
        scheduleWake()
        do { try track(visit.root) }
        catch { cancelMenus(); throw error }
    }

    private func current(_ visit: MenuVisit) -> Bool {
        menuVisit === visit && accepts(visit.origin) && !visit.cancelled &&
            (!visit.keyboard || (keyboardReady && !visit.expired(at: engine.uptime())))
    }

    func menuWillOpen(_ menu: NSMenu) {
        guard let visit = menuVisit, visit.root === menu else { return }
        if !current(visit) { cancelMenus() }
    }

    func menuDidClose(_ menu: NSMenu) {
        // AppKit can deliver the target on either side of this callback.
        // The return from popUp, not this notification, ends the grant.
        guard let visit = menuVisit, visit.root === menu else { return }
        if !current(visit) { cancelMenus() }
    }

    func cancelMenus() {
        keyboardRequest = nil
        guard let visit = menuVisit, !visit.cancelled else { return }
        visit.cancelled = true
        visit.selected = nil
        if visit.keyboard { invalidateJump() }
        for item in visit.root.items { item.isEnabled = false }
        visit.root.cancelTrackingWithoutAnimation()
    }

    private func finishMenu(_ visit: MenuVisit) {
        guard menuVisit === visit else { return }
        visit.tracking = false
        visit.root.delegate = nil
        settleMenuInvitation()
        if !current(visit) || visit.selected?.valid(in: visit) != true { visit.selected = nil }
        if visit.keyboard { endJump(visit) }
        visit.disable()
        guard menuVisit === visit else { return }
        trackMenu(false)
        let valid = current(visit)
        menuVisit = nil
        guard valid, let selection = visit.selected, selection.valid(in: visit) else { return }
        switch selection.command {
        case .manage(let action) where !visit.keyboard:
            manage(action, origin: visit.origin)
        case .play(let action) where visit.keyboard && !busy:
            execute(action, origin: visit.origin)
        default: break
        }
    }

    @objc private func menuChoice(_ source: Any?) {
        guard let sender = source as? NSMenuItem, let visit = menuVisit, visit.tracking, visit.selected == nil, current(visit),
              let selected = sender.representedObject as? Selection, selected.entry === sender,
              selected.valid(in: visit) else { return }
        switch selected.command {
        case .manage where !visit.keyboard: break
        case .play where visit.keyboard: break
        default: return
        }
        visit.selected = selected
    }

    private func add(_ title: String, _ command: Command, id: MenuID, to menu: NSMenu,
                     symbol: String? = nil, checked: Bool = false, enabled: Bool = true, key: String = "") {
        let entry = NSMenuItem(title: title, action: #selector(menuChoice(_:)), keyEquivalent: key)
        entry.target = self
        entry.isEnabled = enabled
        entry.state = checked ? .on : .off
        entry.representedObject = Selection(entry, in: menu, id: id, command: command)
        if let symbol { entry.image = NSImage(systemSymbolName: symbol, accessibilityDescription: nil) }
        menu.addItem(entry)
    }

    func populate(_ menu: NSMenu, inMenuBar: Bool) {
        populate(menu, inMenuBar: inMenuBar, id: MenuID())
    }

    private func populate(_ menu: NSMenu, inMenuBar: Bool, id: MenuID) {
        menu.removeAllItems()
        menu.autoenablesItems = false
        let state = engine.frame
        func item(_ title: String, _ command: Management, symbol: String? = nil,
                  checked: Bool = false, enabled: Bool = true, key: String = "", parent: NSMenu? = nil) {
            add(title, .manage(command), id: id, to: parent ?? menu, symbol: symbol,
                checked: checked, enabled: enabled, key: inMenuBar ? key : "")
        }
        if state.hasPet {
            if engine.mode == PV_OPEN_SINGLE {
                item("查看身份卡…", .identity, symbol: "person.text.rectangle", enabled: !dormant)
            } else if engine.allowsMultiple {
                let branch = NSMenuItem(title: "我的伙伴", action: nil, keyEquivalent: "")
                branch.image = NSImage(systemSymbolName: "moon.stars", accessibilityDescription: nil)
                let people = NSMenu(title: branch.title)
                people.autoenablesItems = false
                if let rows = engine.companions() {
                    let date = DateFormatter()
                    date.locale = Locale(identifier: "zh_CN")
                    date.dateFormat = "yyyy.MM.dd"
                    for (index, row) in rows.enumerated() {
                        let day = date.string(from: Date(timeIntervalSince1970: TimeInterval(row.adoptedAt)))
                        let title = "\(index+1)  \(row.name)  ·  \(day)"
                        item(title, .select(row.instanceID), checked: row.active, enabled: !dormant, parent: people)
                    }
                } else {
                    item("暂时无法读取伙伴列表", .identity, enabled: false, parent: people)
                }
                if switchFailed { item("未能切换，请稍后重试", .identity, enabled: false, parent: people) }
                people.addItem(.separator())
                item("查看身份卡…", .identity, symbol: "person.text.rectangle", enabled: !dormant, parent: people)
                item("再领养…", .adoptAgain, symbol: "plus.circle", enabled: !dormant, parent: people)
                branch.submenu = people
                menu.addItem(branch)
            }
            item("改名…", .rename, symbol: "pencil", enabled: !dormant)
            let branch = NSMenuItem(title: "设置", action: nil, keyEquivalent: "")
            branch.image = NSImage(systemSymbolName: "gearshape", accessibilityDescription: nil)
            let settings = NSMenu(title: "设置")
            settings.autoenablesItems = false
            if engine.preferenceStatus != PV_PACK_OK {
                let hint = engine.preferenceStatus == PV_STALE_EPOCH
                    ? "档案已更改，请重新打开应用" : "设置未保存，请稍后重试"
                item(hint, .identity, enabled: false, parent: settings)
            }
            item("标准大小（96 点）", .small, checked: state.size == 96, parent: settings)
            item("大一些（104 点）", .large, checked: state.size == 104, parent: settings)
            settings.addItem(.separator())
            item("减弱动效", state.reduced == 0 ? .reduce : .normal,
                 checked: state.reduced == 1, parent: settings)
            let talk = engine.proactive
            if (engine.persistent && talk.available) || talk.hasExamples {
                let entry = NSMenuItem(title: "主动交流", action: nil, keyEquivalent: "")
                let options = NSMenu(title: entry.title)
                options.autoenablesItems = false
                func hint(_ title: String) {
                    let row = NSMenuItem(title: title, action: nil, keyEquivalent: "")
                    row.isEnabled = false
                    options.addItem(row)
                }
                if engine.persistent && talk.available {
                    if talk.flags & PV_PRO_DIRTY != 0 {
                        hint(talk.options != talk.saved_options ? "本次已停，设置待保存" : "记录待保存，暂不主动说话")
                    }
                    if let option = proactive.rejectedOption {
                        let unmute = option == PV_PRO_MUTED && talk.options & PV_PRO_MUTED != 0
                        hint(unmute ? "未保存，仍保持静音" : "未保存，未开启")
                    }
                    if proactive.active && proactive.uncertain { hint("暂时无法确认显示条件，已暂停主动说话") }
                    hint("仅在本机判断，系统专注可能不同步")
                    func toggle(_ title: String, _ flag: UInt32) {
                        item(title, .permission(flag), checked: talk.options & flag != 0,
                             enabled: flag == PV_PRO_ON || talk.options & PV_PRO_ON != 0, parent: options)
                    }
                    toggle("允许主动说话", PV_PRO_ON)
                    hint("默认只在互动后接一句")
                    options.addItem(.separator())
                    toggle("参考本机空闲时长", PV_PRO_IDLE)
                    hint("开启后，本机短暂空闲时也可能开口")
                    hint("只取距上次输入的时长，不记录、不上传")
                    toggle("允许晚安（21–23 点）", PV_PRO_NIGHT)
                    toggle("保持静音", PV_PRO_MUTED)
                    hint("手动取消静音前不会主动说话")
                } else { hint("临时角色包仅提供示例") }
                options.addItem(.separator())
                item("看看示例", .example, symbol: "eye", enabled: !dormant && profile == nil && identityCard == nil &&
                     interaction == nil && proactive.hasExamples, parent: options)
                entry.submenu = options
                settings.addItem(entry)
            }
            if engine.mode == PV_OPEN_SINGLE, let status = desk.state {
                let entry = NSMenuItem(title: "桌面陪伴", action: nil, keyEquivalent: "")
                let options = NSMenu(title: entry.title)
                options.autoenablesItems = false
                if desk.saveFailed || status.has(PV_DESK_DIRTY) {
                    let notice = status.has(PV_DESK_DIRTY) ? "未保存，重开可能恢复旧设置" : "本次更改未保存，请稍后重试"
                    item(notice, .identity, enabled: false, parent: options)
                }
                for (title, flag) in [("安静陪伴", PV_DESK_QUIET), ("日常小事", PV_DESK_DAILY),
                                      ("回应桌面变化", PV_DESK_ENV), ("本地探索", PV_DESK_TRIPS)] {
                    item(title, .desk(flag), checked: status.options & flag != 0, enabled: !dormant, parent: options)
                }
                entry.submenu = options
                settings.addItem(entry)
                item("探索收藏…", .book(.collection), symbol: "shippingbox", enabled: canOpenBook, parent: settings)
                item("陪伴记忆…", .book(.memory), symbol: "hand.raised", enabled: canOpenBook, parent: settings)
            }
            branch.submenu = settings
            menu.addItem(branch)
            item(state.paused == 0 ? "暂停自主活动" : "恢复自主活动",
                 state.paused == 0 ? .pause : .resume, symbol: state.paused == 0 ? "pause.circle" : "play.circle")
            item("手势帮助", .help, symbol: "questionmark.circle", enabled: !dormant)
            item("找回桌宠", .recover, symbol: "location")
            menu.addItem(.separator())
        }
        item(engine.preview ? "结束预览" : "退出 PetVerse", .quit, symbol: "power", key: "q")
    }

    private func manage(_ action: Management, origin: UInt64) {
        switch action {
        case .adoptAgain:
            if engine.allowsMultiple { showProfile(.adoptAgain) }
        case .identity: showIdentity()
        case .select(let id):
            if engine.allowsMultiple { changeCompanion(.select(id), origin: origin) }
        case .help: showProfile(.help)
        case .rename: showProfile(.rename)
        case .quit: quit()
        case .example: proactive.preview()
        case .desk(let flag): desk.toggle(flag, origin: origin)
        case .book(let page): openBook(page)
        case .permission(let flag):
            if engine.persistent { proactive.toggle(flag, origin: origin) }
        case .pause: trigger(.pause, origin: origin)
        case .resume: trigger(.resume, origin: origin)
        case .small: trigger(.size96, origin: origin)
        case .large: trigger(.size104, origin: origin)
        case .reduce: trigger(.reduceMotion, origin: origin)
        case .normal: trigger(.normalMotion, origin: origin)
        case .recover: trigger(.recover, origin: origin)
        }
    }

    private var allowsManual: Bool {
        engine.preview || (offscreen && engine.mode == PV_OPEN_LOCAL)
    }

    private func populateOperations(_ visit: MenuVisit) {
        let menu = visit.root
        menu.title = "键盘操作"
        menu.autoenablesItems = false
        let frame = pet.displayed
        let pack = art.pack
        func op(_ title: String, _ operation: Operation, enabled: Bool = true, in parent: NSMenu? = nil) {
            add(title, .play(operation), id: visit.id, to: parent ?? menu, enabled: enabled)
        }
        op("本地互动", .chat)
        if frame.awaitingHighFive && pack.hasInvite {
            op(engine.speech.accept, .touch(frame))
        } else if pack.supports(PV_EVT_TOUCH_PAT) {
            op(engine.speech.pat, .touch(frame), enabled: frame.has(PV_FLAG_CAN_PAT))
        }
        if pack.hasInvite, let title = engine.menuLabels.first {
            op(title, .invite, enabled: frame.has(PV_FLAG_CAN_PERFORM))
        }
        if bubble.available { op("吹泡泡…", .bubble, enabled: bubble.ready) }
        if echo.available { op("学节奏…", .echo, enabled: echo.canOpen) }
        if offersDirections {
            let directions = visit.offer?.directions ?? 0
            op("向左跳", .jump(PV_LEDGE_LEFT), enabled: directions & PV_LEDGE_DIR_LEFT != 0)
            op("向右跳", .jump(PV_LEDGE_RIGHT), enabled: directions & PV_LEDGE_DIR_RIGHT != 0)
        }
        if allowsManual, !pack.manualIndices.isEmpty {
            let entry = NSMenuItem(title: "包内表演", action: nil, keyEquivalent: "")
            let performances = NSMenu(title: entry.title)
            performances.autoenablesItems = false
            entry.isEnabled = frame.has(PV_FLAG_CAN_PERFORM)
            for index in pack.manualIndices {
                op(engine.menuLabels[Int(index)], .manual(index), enabled: entry.isEnabled, in: performances)
            }
            entry.submenu = performances
            menu.addItem(entry)
        }
    }

    private func execute(_ operation: Operation, origin: UInt64) {
        let frame = pet.displayed
        switch operation {
        case .chat: showInteraction()
        case .touch(let shown):
            guard shown.input_stamp == frame.input_stamp, shown.awaitingHighFive == frame.awaitingHighFive,
                  frame.awaitingHighFive ? art.pack.hasInvite : frame.has(PV_FLAG_CAN_PAT) else { return }
            activateIntent(frame, origin: origin)
        case .invite:
            guard art.pack.hasInvite, frame.has(PV_FLAG_CAN_PERFORM) else { return }
            performMenuItem(0, origin: origin)
        case .manual(let index):
            guard allowsManual, art.pack.manualIndices.contains(index), frame.has(PV_FLAG_CAN_PERFORM) else { return }
            performMenuItem(index, origin: origin)
        case .bubble:
            if bubble.canOpen { bubble.open(origin: origin) }
        case .echo:
            if echo.canOpen { echo.open(origin: origin) }
        case .jump: break // PICK was checked against its OPEN token before releasing BUSY.
        }
    }
}
