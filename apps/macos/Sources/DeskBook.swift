import AppKit

/// Key equivalents and raw keyDown dispatch share the same gate. This
/// panel never routes a delayed shortcut into the next settings page.
final class DeskBookPanel: ActionPanel {
    override func sendEvent(_ event: NSEvent) {
        if event.type == .keyDown && performKeyEquivalent(with: event) { return }
        super.sendEvent(event)
    }

    override func performKeyEquivalent(with event: NSEvent) -> Bool {
        guard let book = contentView as? DeskBook, book.window === self, event.type == .keyDown,
              event.windowNumber == windowNumber, (firstResponder as? NSTextView)?.hasMarkedText() != true else {
            return false
        }
        let flags = event.modifierFlags.intersection([.command, .control, .option, .shift])
        if flags == .command && ["w", "q"].contains(event.charactersIgnoringModifiers) {
            return super.performKeyEquivalent(with: event)
        }
        guard flags.isEmpty || (flags == .shift && event.keyCode == 48) else { return false }
        return book.handle(event, in: self)
    }
}

/// User-opened, local-only settings. The book owns no history or balances.
/// Repaint from the engine's current epoch after every operation.
final class DeskBook: NSView {
    enum Page {
        case collection, memory
        var title: String { self == .collection ? "探索收藏" : "陪伴记忆" }
    }
    enum Command {
        case explore, close, consent(UInt32, Bool), correct(UInt32), forget
    }

    let page: Page
    private let portrait: NSImage
    private let names: [String]
    private let usable: CGRect
    private var details = [NSView]()
    private var expanded = true
    private var shown: [UInt32] = []
    private(set) var counts = [NSTextField]()
    private(set) var labels = [NSTextField]()
    private(set) var controls = [NSButton]()
    private(set) var status = NSTextField(labelWithString: "")
    private weak var closeButton: PetButton?
    private(set) var explore: PetButton?
    private(set) var memory: NSButton?
    private(set) var share: NSButton?
    private(set) var correction = [NSButton]()
    private(set) var forget: NSButton?
    private var confirming = false
    var action: ((Command) -> Void)?
    override var isFlipped: Bool { true }
    override var mouseDownCanMoveWindow: Bool { true }

    init(page: Page, usable: CGRect, names: [String], portrait: NSImage) {
        self.usable = usable
        let width = min(398, floor(usable.width - 8))
        self.page = page
        self.names = names
        self.portrait = portrait
        super.init(frame: CGRect(x: 0, y: 0, width: width, height: 386))
        text(page.title, frame: CGRect(x: 72, y: 25, width: width - 132, height: 30),
             size: 21, weight: .semibold, alignment: .left)
        let close = button("关闭", .close, rect: CGRect(x: width-53, y: 24, width: 30, height: 30), .close)
        switch page {
        case .collection: collection()
        case .memory: memoryPage()
        }
        closeButton = close
        controls.append(close)
        for (i, control) in controls.enumerated() { control.nextKeyView = controls[(i+1) % controls.count] }
        status = text("", frame: CGRect(x: 12, y: 279, width: width-24, height: 23),
                      size: 13, color: Ink.secondary)
    }

    required init?(coder: NSCoder) { fatalError() }

    private func button(_ name: String, _ style: PetButton.Style, rect: CGRect, _ command: Command) -> PetButton {
        let key = PetButton(name, style: style, frame: rect)
        key.skin = .mist
        key.actionHandler = { [weak self] in self?.action?(command) }
        addSubview(key)
        return key
    }

    private func collection() {
        let width = bounds.width
        text("本机模拟外出，带回的礼物会自动收好。", frame: CGRect(x: 8, y: 72, width: width-16, height: 22),
             size: 13, color: Ink.secondary)
        for (i, name) in names.enumerated() {
            let y = CGFloat(122 + i*55)
            labels.append(text(name, frame: CGRect(x: 66, y: y, width: width - 194, height: 22),
                               size: 15, weight: .medium, alignment: .left))
            let count = text("", frame: CGRect(x: width - 126, y: y-1, width: 94, height: 23),
                             size: 15, weight: .semibold, color: Ink.accent, alignment: .right)
            count.font = .monospacedDigitSystemFont(ofSize: 15, weight: .medium)
            counts.append(count)
        }
        let trip = button("出去走走", .invitation(affirmative: true),
                          rect: CGRect(x: width/2-80, y: 316, width: 160, height: 42), .explore)
        controls.append(trip)
        explore = trip
    }

    private final class Setting: NSButton {
        override var acceptsFirstResponder: Bool { true }
    }

    private func setting(_ name: String, type: NSButton.ButtonType, rect: CGRect) -> NSButton {
        let key = Setting(frame: rect)
        key.title = name
        key.setAccessibilityLabel(name)
        key.setButtonType(type)
        key.target = self
        key.action = #selector(edit(_:))
        if type == .momentaryPushIn { key.bezelStyle = .rounded }
        controls.append(key)
        addSubview(key)
        return key
    }

    private func memoryPage() {
        let width = bounds.width
        text("本机记录互动次数、偏好更正和纪念进度。", frame: CGRect(x: 6, y: 67, width: width-12, height: 19),
             size: 13, color: Ink.secondary)
        text("停用会清除记忆，保留收藏。", frame: CGRect(x: 6, y: 86, width: width-12, height: 19),
             size: 13, color: Ink.secondary)
        memory = setting("记住我和这位伙伴的互动", type: .switch,
                         rect: CGRect(x: 26, y: 120, width: width-52, height: 23))
        let firstDetail = subviews.count
        share = setting("允许在气泡中提起这些记忆", type: .switch,
                        rect: CGRect(x: 26, y: 149, width: width-52, height: 23))
        counts.append(text("", frame: CGRect(x: 10, y: 182, width: width-20, height: 22),
                           size: 14, weight: .medium, color: Ink.accent))
        text("更正偏好", frame: CGRect(x: 25, y: 212, width: width-50, height: 19),
             size: 12, weight: .semibold, color: Ink.secondary, alignment: .left)
        let w = floor((width-50)/3)
        for (i, name) in ["自动", "安静", "玩耍"].enumerated() {
            correction.append(setting(name, type: .radio, rect: CGRect(x: 25 + CGFloat(i)*w, y: 239, width: w, height: 25)))
        }
        forget = setting("清除记忆…", type: .momentaryPushIn,
                         rect: CGRect(x: width/2 - 82, y: 316, width: 164, height: 36))
        details = Array(subviews.dropFirst(firstDetail))
    }

    // Remove the whole detail group, including static labels, from the
    // view tree and key loop. A disabled control is still visible to AX.
    private func showDetails(_ visible: Bool) {
        guard expanded != visible else { return }
        expanded = visible
        if !visible, let window, details.contains(where: { $0 === window.firstResponder }) {
            window.makeFirstResponder(memory)
        }
        for view in details {
            view.isHidden = !visible
            view.setAccessibilityHidden(!visible)
            if visible { addSubview(view) }
            else {
                view.nextKeyView = nil
                view.removeFromSuperview()
            }
        }
        let keys = controls.filter { $0.superview === self }
        for (i, key) in keys.enumerated() { key.nextKeyView = keys[(i + 1) % keys.count] }
        let height: CGFloat = visible ? 386 : 204
        if let window {
            let previous = window.frame
            let x = max(usable.minX, min(previous.minX, usable.maxX - bounds.width))
            let y = max(usable.minY, min(previous.maxY - height, usable.maxY - height))
            window.setFrame(CGRect(x: x, y: y, width: bounds.width, height: height), display: false)
        } else { setFrameSize(NSSize(width: bounds.width, height: height)) }
        status.setFrameOrigin(CGPoint(x: 12, y: visible ? 279 : 163))
        needsDisplay = true
        if window != nil { NSAccessibility.post(element: self, notification: .layoutChanged) }
    }

    @objc private func edit(_ sender: NSButton) {
        guard sender.isEnabled, sender.superview === self, window != nil else { return }
        if sender === memory { action?(.consent(PV_DESK_MEMORY, sender.state == .on)) }
        else if sender === share { action?(.consent(PV_DESK_SHARE, sender.state == .on)) }
        else if let i = correction.firstIndex(of: sender) { action?(.correct(UInt32(i))) }
        else if sender === forget {
            if confirming { action?(.forget) }
            else {
                confirming = true
                sender.title = "确认清除记忆"
                sender.setAccessibilityLabel(sender.title)
                status.stringValue = "将清除记录和更正，保留当前授权。"
                NSAccessibility.post(element: status, notification: .valueChanged)
            }
        }
    }

    func sync(_ state: PvDesktopState?, privacyPending: Bool) {
        guard let state else {
            // Do not leave a previous preference or consent value onscreen
            // while the post-edit state is unavailable.
            guard page == .memory, !shown.isEmpty else { return }
            shown = []
            confirming = false
            showDetails(false)
            window?.makeFirstResponder(closeButton)
            counts.forEach { $0.stringValue = "" }
            for control in controls where control !== closeButton {
                control.state = .off
                control.isEnabled = false
            }
            status.stringValue = privacyPending ? "尚未确认保存。重开可能恢复。" : "暂时无法读取，请稍后再试。"
            status.textColor = Ink.error
            NSAccessibility.post(element: status, notification: .valueChanged)
            return
        }
        if snapshot(state, privacyPending) != shown { refresh(state, privacyPending: privacyPending) }
    }

    private func snapshot(_ state: PvDesktopState, _ privacyPending: Bool) -> [UInt32] {
        [privacyPending ? 1 : 0, state.options, state.flags & (PV_DESK_PENDING | PV_DESK_DIRTY), state.stars, state.leaves, state.letters,
         state.calm, state.play, state.preference, state.correction]
    }

    func refresh(_ state: PvDesktopState, privacyPending: Bool, error: String? = nil) {
        shown = snapshot(state, privacyPending)
        let pending = state.has(PV_DESK_PENDING)
        let trips = state.options & PV_DESK_TRIPS != 0
        let message: String
        switch page {
        case .collection:
            for (field, value) in zip(counts, [state.stars, state.leaves, state.letters]) {
                field.stringValue = String(value)
            }
            message = pending ? "正在外面逛逛，回来就把礼物放在这里。" :
                (trips ? "礼物一直保留，随时都能来看。" : "这会儿还不能出门，收藏一直保留。")
            explore?.isEnabled = !pending && trips
        case .memory:
            let allowed = state.options & PV_DESK_MEMORY != 0
            showDetails(allowed)
            memory?.isEnabled = true
            memory?.state = allowed ? .on : .off
            share?.isEnabled = allowed
            share?.state = allowed && state.options & PV_DESK_SHARE != 0 ? .on : .off
            for (i, key) in correction.enumerated() {
                key.isEnabled = allowed
                key.state = allowed && state.correction == UInt32(i) ? .on : .off
            }
            counts.first?.stringValue = allowed ? "安静互动 \(state.calm) 次    玩耍互动 \(state.play) 次" : "未开启长期记忆"
            let preference = ["还在了解你的喜好", "喜欢安静陪伴", "喜欢一起玩耍"][Int(state.preference)]
            message = allowed ? preference : "不开启也能照常陪伴和探索。"
            confirming = false
            forget?.isEnabled = allowed
            forget?.title = "清除记忆…"
            forget?.setAccessibilityLabel("清除记忆…")
        }
        // Revocation is immediate in this process, but a pending write
        // cannot be described as a permanent deletion.
        let failure: String?
        if page == .memory && privacyPending { failure = "仅本次生效，未保存。重开可能恢复。" }
        else if page == .collection && pending && !privacyPending && state.has(PV_DESK_DIRTY) { failure = "礼物还没收好，稍后会再试。" }
        else { failure = error }
        status.stringValue = failure ?? message
        status.textColor = failure == nil ? Ink.secondary : Ink.error
    }

    func revoke() {
        action = nil
        if page == .memory {
            status.stringValue = ""
            counts.forEach { $0.stringValue = "" }
            controls.forEach { $0.state = .off }
            shown = []
        }
        for button in controls { button.isEnabled = false }
        setAccessibilityHidden(true)
    }

    fileprivate func handle(_ event: NSEvent, in panel: NSWindow) -> Bool {
        if event.keyCode == 53 {
            if !event.isARepeat { panel.cancelOperation(self) }
            return true
        }
        let keys = controls.filter { $0.superview === self && $0.isEnabled && !$0.isHidden }
        guard !keys.isEmpty else { return false }
        if event.keyCode == 48 {
            let i = keys.firstIndex { $0 === panel.firstResponder } ?? -1
            let step = event.modifierFlags.contains(.shift) ? -1 : 1
            return panel.makeFirstResponder(keys[(i + step + 2 * keys.count) % keys.count])
        }
        if [36, 49, 76].contains(event.keyCode), let button = keys.first(where: { $0 === panel.firstResponder }) {
            if !event.isARepeat { button.performClick(nil) }
            return true
        }
        return false
    }

    override func viewDidChangeEffectiveAppearance() {
        super.viewDidChangeEffectiveAppearance()
        closeButton?.skin = effectiveAppearance.bestMatch(from: [.aqua, .darkAqua]) == .darkAqua ? .night : .mist
    }

    override func draw(_ dirtyRect: NSRect) {
        let card = NSBezierPath.rounded(bounds.insetBy(dx: 1, dy: 1), 24)
        card.wash(Ink.cream, Ink.mist)
        card.outline(Ink.edge)
        let badge = CGRect(x: 20, y: 17, width: 44, height: 44)
        NSBezierPath(ovalIn: badge).paint(Ink.paper)
        Ink.photo(portrait, in: badge)
        Ink.sparkle(CGPoint(x: 61, y: 19), 5, color: Ink.gold)
        switch page {
        case .memory:
            NSBezierPath.rounded(CGRect(x: 15, y: 112, width: bounds.width-30, height: expanded ? 158 : 41), 14).paint(Ink.paper)
        case .collection:
            let icons = ["star.fill", "leaf.fill", "envelope.fill"]
            let colors = [NSColor.pair(0xBB6908, 0xFFD27E), .pair(0x247766, 0x7DE3AD), Ink.accent]
            for (index, icon) in icons.enumerated() {
                let box = CGRect(x: 16, y: CGFloat(109 + 55*index), width: bounds.width-32, height: 48)
                NSBezierPath.rounded(box, 14).paint(Ink.paper)
                Ink.symbol(icon, size: 18, in: CGRect(x: 26, y: box.minY+8, width: 32, height: 32), color: colors[index])
            }
        }
    }
}
