import AppKit

/// User-opened, local-only settings. The book owns no history or balances.
/// Repaint from the engine's current epoch after every operation.
final class DeskBook: NSView {
    enum Page {
        case collection
        var title: String { "探索收藏" }
    }
    enum Command {
        case explore, close
    }

    let page: Page
    private let portrait: NSImage
    private let names: [String]
    private var shown: [UInt32] = []
    private(set) var counts = [NSTextField]()
    private(set) var labels = [NSTextField]()
    private(set) var controls = [NSButton]()
    private(set) var status = NSTextField(labelWithString: "")
    private(set) var explore: PetButton?
    var action: ((Command) -> Void)?
    override var isFlipped: Bool { true }
    override var mouseDownCanMoveWindow: Bool { true }

    init(page: Page, width: CGFloat, names: [String], portrait: NSImage) {
        self.page = page
        self.names = names
        self.portrait = portrait
        super.init(frame: CGRect(x: 0, y: 0, width: width, height: 386))
        text(page.title, frame: CGRect(x: 72, y: 25, width: width - 98, height: 30),
             size: 21, weight: .semibold, alignment: .left)
        let close = button("关闭", .close, rect: CGRect(x: width-53, y: 24, width: 30, height: 30), .close)
        switch page {
        case .collection: collection()
        }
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

    func sync(_ state: PvDesktopState) {
        if snapshot(state) != shown { refresh(state) }
    }

    private func snapshot(_ state: PvDesktopState) -> [UInt32] {
        [state.options, state.flags & (PV_DESK_PENDING | PV_DESK_DIRTY), state.stars, state.leaves, state.letters]
    }

    func refresh(_ state: PvDesktopState, error: String? = nil) {
        shown = snapshot(state)
        let pending = state.has(PV_DESK_PENDING)
        let trips = state.options & PV_DESK_TRIPS != 0
        let message: String
        switch page {
        case .collection:
            for (field, value) in zip(counts, [state.stars, state.leaves, state.letters]) {
                field.stringValue = String(value)
            }
            message = pending ? "正在外面逛逛，回来就把礼物放在这里。" :
                (trips ? "礼物一直保留，随时都能来看。" : "在「桌面陪伴」中开启本地探索。")
            explore?.isEnabled = !pending && trips
        }
        let failure = error ?? (state.has(PV_DESK_DIRTY) ? "还没有保存，请稍后再试。" : nil)
        status.stringValue = failure ?? message
        status.textColor = failure == nil ? Ink.secondary : Ink.error
    }

    func revoke() {
        action = nil
        for button in controls { button.isEnabled = false }
        setAccessibilityHidden(true)
    }

    func handle(_ event: NSEvent, in panel: NSWindow) -> Bool {
        guard event.type == .keyDown, event.modifierFlags.intersection([.command, .control, .option]).isEmpty else {
            return false
        }
        let keys = controls.filter { $0.isEnabled && !$0.isHidden }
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

    override func draw(_ dirtyRect: NSRect) {
        let card = NSBezierPath.rounded(bounds.insetBy(dx: 1, dy: 1), 24)
        card.wash(Ink.cream, Ink.mist)
        card.outline(Ink.edge)
        let badge = CGRect(x: 20, y: 17, width: 44, height: 44)
        NSBezierPath(ovalIn: badge).paint(Ink.paper)
        Ink.photo(portrait, in: badge)
        Ink.sparkle(CGPoint(x: 61, y: 19), 5, color: Ink.gold)
        switch page {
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
