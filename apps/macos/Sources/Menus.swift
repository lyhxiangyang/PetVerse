import AppKit

extension DesktopController: NSMenuDelegate {
    private enum Command {
        case adopt, chat, rename, help, quit
        case event(PetEvent), perform(UInt32)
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

    func menuWillOpen(_ menu: NSMenu) { trackMenu(true) }
    func menuDidClose(_ menu: NSMenu) { trackMenu(false) }

    func showContextMenu(_ event: NSEvent) {
        cancelGesture()
        guard !offscreen else { return }
        let menu = NSMenu()
        populate(menu, inMenuBar: false)
        trackMenu(true)
        defer { trackMenu(false) }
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
            entry.representedObject = command
            entry.target = self
            entry.isEnabled = enabled
            entry.state = checked ? .on : .off
            if let symbol {
                entry.image = NSImage(systemSymbolName: symbol, accessibilityDescription: nil)
            }
            (parent ?? menu).addItem(entry)
        }
        if !state.hasPet {
            item("领养" + art.pack.text(PV_TEXT_DISPLAY_NAME) + "…", .adopt, symbol: "moon.stars")
        } else {
            if inMenuBar { item("找回桌宠", .event(.recover), symbol: "location") }
            item("本地互动", .chat, symbol: "bubble.left.and.bubble.right", enabled: !dormant)
            let canTap = state.has(PV_FLAG_TAPPABLE) && (!state.has(PV_FLAG_INVITING) || state.awaitingHighFive)
            item(art.pack.text(state.awaitingHighFive ? PV_TEXT_ACCEPT_LABEL : PV_TEXT_PAT_LABEL), .event(.pat),
                 symbol: state.awaitingHighFive ? "hand.raised" : "heart", enabled: canTap)
            if !art.menuLabels.isEmpty {
                let show = NSMenuItem(title: "表演", action: nil, keyEquivalent: "")
                show.image = NSImage(systemSymbolName: "sparkles", accessibilityDescription: nil)
                show.isEnabled = state.has(PV_FLAG_CAN_PERFORM)
                let acts = NSMenu(title: "表演")
                acts.autoenablesItems = false
                for (index, title) in art.menuLabels.enumerated() {
                    item(title, .perform(UInt32(index)), enabled: show.isEnabled, parent: acts)
                }
                show.submenu = acts
                menu.addItem(show)
                performances = acts
            }
            item("走几步", .event(.walk), symbol: "pawprint", enabled: state.has(PV_FLAG_CAN_WALK))
            item("小跑几步", .event(.run), symbol: "figure.run", enabled: state.has(PV_FLAG_CAN_RUN))
            if state.idle && !state.has(PV_FLAG_STANDING) {
                item("站起来", .event(.stand), symbol: "arrow.up", enabled: !dormant)
            } else {
                item("坐下", .event(.sit), symbol: "arrow.down", enabled: !dormant)
            }
            menu.addItem(.separator())
            if state.paused == 0 {
                item("暂停自主活动", .event(.pause), symbol: "pause.circle")
            } else {
                item("恢复自主活动", .event(.resume), symbol: "play.circle")
            }
            item("改名…", .rename, symbol: "pencil", enabled: !dormant)
            let branch = NSMenuItem(title: "设置", action: nil, keyEquivalent: "")
            branch.image = NSImage(systemSymbolName: "gearshape", accessibilityDescription: nil)
            let settings = NSMenu(title: "设置")
            settings.autoenablesItems = false
            item("标准大小（96 点）", .event(.size96), checked: state.size == 96, parent: settings)
            item("大一些（104 点）", .event(.size104), checked: state.size == 104, parent: settings)
            settings.addItem(.separator())
            item("减弱动效", .event(state.reduced == 0 ? .reduceMotion : .normalMotion),
                 checked: state.reduced == 1, parent: settings)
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
        guard sender.isEnabled, let command = sender.representedObject as? Command else { return }
        cancelGesture()
        switch command {
        case .adopt: showProfile(.adopt)
        case .chat: showInteraction()
        case .help: showProfile(.help)
        case .rename: showProfile(.rename)
        case .quit: quit()
        case .event(let event): trigger(event)
        case .perform(let index): performMenuItem(index)
        }
    }
}
