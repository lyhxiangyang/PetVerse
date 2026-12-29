import AppKit

extension DesktopController: NSMenuDelegate {
    private enum Command {
        case adopt, chat, echo, rename, help, quit, example, permission(UInt32)
        case adoptAgain, identity, select(String), touch(PvFrameEx)
        case event(PetEvent), perform(UInt32)
    }

    private struct Selection {
        let origin: UInt64
        let command: Command
    }

    func installStatusItem() -> NSStatusItem {
        let status = NSStatusBar.system.statusItem(withLength: NSStatusItem.squareLength)
        let image = NSImage(systemSymbolName: "moon.stars.fill", accessibilityDescription: art.pack.text(PV_TEXT_DISPLAY_NAME))
        image?.isTemplate = true
        status.button?.image = image
        status.button?.toolTip = "PetVerse · " + art.pack.text(PV_TEXT_DISPLAY_NAME)
        let menu = NSMenu()
        menu.delegate = self
        status.menu = menu
        return status
    }

    func menuNeedsUpdate(_ menu: NSMenu) {
        populate(menu, inMenuBar: true)
    }

    private func track(_ menu: NSMenu, open: Bool) {
        if let first = menu.items.first?.representedObject as? Selection, !accepts(first.origin) { return }
        trackMenu(open)
    }

    func menuWillOpen(_ menu: NSMenu) { track(menu, open: true) }
    func menuDidClose(_ menu: NSMenu) { track(menu, open: false) }

    func showContextMenu(_ event: NSEvent) {
        guard currentInput(event) else { return }
        cancelGesture()
        guard !offscreen else { return }
        let menu = NSMenu()
        populate(menu, inMenuBar: false)
        trackMenu(true)
        let origin = engine.epoch
        defer { if engine.matches(origin) { trackMenu(false) } }
        NSMenu.popUpContextMenu(menu, with: event, for: pet)
    }

    @discardableResult
    func populate(_ menu: NSMenu, inMenuBar: Bool) -> NSMenu? {
        var performances: NSMenu?
        menu.removeAllItems()
        menu.autoenablesItems = false
        let state = engine.frame
        func item(_ title: String, _ command: Command, symbol: String? = nil,
                  checked: Bool = false, enabled: Bool = true, key: String = "", parent: NSMenu? = nil) {
            let entry = NSMenuItem(title: title, action: #selector(menuChoice(_:)),
                                   keyEquivalent: inMenuBar ? key : "")
            entry.representedObject = Selection(origin: engine.epoch, command: command)
            entry.target = self
            entry.isEnabled = enabled
            entry.state = checked ? .on : .off
            if let symbol {
                entry.image = NSImage(systemSymbolName: symbol, accessibilityDescription: nil)
            }
            (parent ?? menu).addItem(entry)
        }
        if !state.hasPet && engine.mode != PV_OPEN_SINGLE {
            item("领养" + art.pack.text(PV_TEXT_DISPLAY_NAME) + "…", .adopt, symbol: "moon.stars")
        } else if state.hasPet {
            if inMenuBar { item("找回桌宠", .event(.recover), symbol: "location") }
            item("本地互动", .chat, symbol: "bubble.left.and.bubble.right", enabled: !dormant)
            if echo.available {
                item("学节奏…", .echo, symbol: "hand.tap", enabled: echo.canOpen)
            }
            if state.awaitingHighFive || art.pack.supports(PV_EVT_TOUCH_PAT) {
                let enabled = state.awaitingHighFive || state.has(PV_FLAG_CAN_PAT)
                item(state.awaitingHighFive ? engine.speech.accept : engine.speech.pat, .touch(pet.displayed),
                     symbol: state.awaitingHighFive ? "hand.raised" : "heart", enabled: enabled && !dormant)
            }
            if !engine.menuLabels.isEmpty {
                let show = NSMenuItem(title: "表演", action: nil, keyEquivalent: "")
                show.image = NSImage(systemSymbolName: "sparkles", accessibilityDescription: nil)
                show.isEnabled = state.has(PV_FLAG_CAN_PERFORM)
                let acts = NSMenu(title: "表演")
                acts.autoenablesItems = false
                for (index, title) in engine.menuLabels.enumerated() {
                    item(title, .perform(UInt32(index)), enabled: show.isEnabled, parent: acts)
                }
                show.submenu = acts
                menu.addItem(show)
                performances = acts
            }
            if art.pack.supports(PV_EVT_TRAVEL_WALK) {
                item("走几步", .event(.walk), symbol: "pawprint", enabled: state.has(PV_FLAG_CAN_WALK))
            }
            if art.pack.supports(PV_EVT_TRAVEL_RUN) {
                item("小跑几步", .event(.run), symbol: "figure.run", enabled: state.has(PV_FLAG_CAN_RUN))
            }
            if state.idle && !state.has(PV_FLAG_STANDING) && art.pack.supports(PV_EVT_POSE_STAND) {
                item("站起来", .event(.stand), symbol: "arrow.up", enabled: state.has(PV_FLAG_CAN_STAND))
            } else if state.has(PV_FLAG_CAN_SIT) && state.event != PV_EVT_POSE_BASE {
                // Rest is also idle. A pack without a standing pose still needs
                // a way back from pose.rest to its base pose.
                item("坐下", .event(.sit), symbol: "arrow.down", enabled: !dormant)
            }
            menu.addItem(.separator())
            if state.paused == 0 {
                item("暂停自主活动", .event(.pause), symbol: "pause.circle")
            } else {
                item("恢复自主活动", .event(.resume), symbol: "play.circle")
            }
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
            item("标准大小（96 点）", .event(.size96), checked: state.size == 96, parent: settings)
            item("大一些（104 点）", .event(.size104), checked: state.size == 104, parent: settings)
            settings.addItem(.separator())
            item("减弱动效", .event(state.reduced == 0 ? .reduceMotion : .normalMotion),
                 checked: state.reduced == 1, parent: settings)
            let talk = engine.proactive
            if talk.available || talk.hasExamples {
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
                    hint("开启后，输入短暂停顿时也可能开口")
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
            branch.submenu = settings
            menu.addItem(branch)
            item("手势帮助", .help, symbol: "questionmark.circle", enabled: !dormant)
            if !inMenuBar { item("找回桌宠", .event(.recover), symbol: "location") }
        }
        menu.addItem(.separator())
        item("退出 PetVerse", .quit, symbol: "power", key: "q")
        return performances
    }

    @objc private func menuChoice(_ sender: NSMenuItem) {
        guard sender.isEnabled, let selected = sender.representedObject as? Selection,
              accepts(selected.origin) else { return }
        switch selected.command {
        case .adoptAgain, .select: guard engine.allowsMultiple else { return }
        case .adopt: guard engine.mode != PV_OPEN_SINGLE else { return }
        default: break
        }
        let origin = selected.origin
        if case .touch(let displayed) = selected.command {
            // A menu can stay open across frames. Never reinterpret a pat as
            // acceptance (or vice versa), or reuse it after the pose was reset.
            guard displayed.input_stamp == pet.displayed.input_stamp,
                  displayed.awaitingHighFive == pet.displayed.awaitingHighFive else { return }
        }
        cancelGesture()
        switch selected.command {
        case .adopt: showProfile(.adopt)
        case .adoptAgain: showProfile(.adoptAgain)
        case .identity: showIdentity()
        case .select(let id):
            afterMenu { [weak self] in self?.changeCompanion(.select(id), origin: origin) }
        case .chat: showInteraction()
        case .echo: afterMenu { [weak self] in self?.echo.open(origin: origin) }
        case .help: showProfile(.help)
        case .rename: showProfile(.rename)
        case .quit: quit()
        case .example: afterMenu { [weak self] in self?.proactive.preview() }
        case .permission(let flag):
            afterMenu { [weak self] in self?.proactive.toggle(flag, origin: origin) }
        case .event(let event): trigger(event, origin: origin)
        case .perform(let index): performMenuItem(index, origin: origin)
        case .touch: activateIntent(pet.displayed, origin: origin)
        }
    }
}
