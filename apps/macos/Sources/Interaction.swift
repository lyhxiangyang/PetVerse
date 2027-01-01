import AppKit

/// Only explicitly opened surfaces can take keyboard input. Keep the underlying
/// application active and give focus back on dismissal.
class ActionPanel: NSPanel {
    var onDismiss: (() -> Void)?
    var onQuit: (() -> Void)?
    var onResign: (() -> Void)?
    override var canBecomeKey: Bool { true }
    override var canBecomeMain: Bool { false }

    init(view: NSView, title: String, movable: Bool) {
        super.init(contentRect: view.bounds, styleMask: [.borderless, .nonactivatingPanel],
                   backing: .buffered, defer: false)
        self.title = title
        isReleasedWhenClosed = false
        isRestorable = false
        isOpaque = false
        backgroundColor = .clear
        hasShadow = true
        isFloatingPanel = true
        hidesOnDeactivate = false
        isMovable = movable
        isMovableByWindowBackground = movable
        level = .floating
        animationBehavior = .none
        collectionBehavior = [.moveToActiveSpace, .fullScreenNone, .transient, .ignoresCycle]
        contentView = view
    }

    override func cancelOperation(_ sender: Any?) { onDismiss?() }
    override func performClose(_ sender: Any?) { onDismiss?() }
    override func resignKey() {
        super.resignKey()
        onResign?()
    }

    override func sendEvent(_ event: NSEvent) {
        if let card = contentView as? ProfileCard, card.handleGuideKey(event, in: self) { return }
        if let book = contentView as? DeskBook, book.handle(event, in: self) { return }
        super.sendEvent(event)
    }

    override func performKeyEquivalent(with event: NSEvent) -> Bool {
        if let card = contentView as? ProfileCard, card.handleGuideKey(event, in: self) { return true }
        guard event.type == .keyDown, (firstResponder as? NSTextView)?.hasMarkedText() != true else {
            return super.performKeyEquivalent(with: event)
        }
        if let book = contentView as? DeskBook, book.handle(event, in: self) { return true }
        if let adoption = contentView as? AdoptionView, adoption.handle(event, in: self) { return true }
        if event.modifierFlags.intersection([.command, .option, .control, .shift]).isEmpty,
           let scroll = (contentView as? ProfileCard)?.guide ?? (contentView as? InteractionView)?.speech,
           scroll.navigate(event.keyCode) { return true }
        if let card = contentView as? IdentityCard, event.modifierFlags.intersection([.command, .option, .control]).isEmpty {
            let buttons = card.copyButtons + [card.closeButton]
            if event.keyCode == 48 {
                let current = buttons.firstIndex { firstResponder === $0 } ?? 0
                let step = event.modifierFlags.contains(.shift) ? -1 : 1
                makeFirstResponder(buttons[(current + step + buttons.count) % buttons.count])
                return true
            }
            if [36, 49, 76].contains(event.keyCode), let button = firstResponder as? NSButton {
                button.performClick(nil)
                return true
            }
        }
        if event.keyCode == 53 {
            cancelOperation(self)
            return true
        }
        if event.modifierFlags.intersection(.deviceIndependentFlagsMask) == .command {
            switch event.charactersIgnoringModifiers {
            case "w": performClose(self); return true
            case "q": onQuit?(); return true
            case "a", "c", "v", "x", "z":
                if let editor = firstResponder as? NSTextView {
                    switch event.charactersIgnoringModifiers {
                    case "a": editor.selectAll(self)
                    case "c": editor.copy(self)
                    case "v": editor.pasteAsPlainText(self)
                    case "x": editor.cut(self)
                    default: editor.undoManager?.undo()
                    }
                    return true
                }
            default: break
            }
        }
        return super.performKeyEquivalent(with: event)
    }
}

extension PvLifeSnapshot {
    var statusLine: String { statusLine(preference: nil) }

    func statusLine(preference: UInt32?) -> String {
        let trait: String
        if activity >= 65 { trait = "爱热闹" }
        else if curiosity >= 60 { trait = "爱观察" }
        else if activity <= 35 { trait = "慢性子" }
        else { trait = "温和" }

        let state: String
        if mind == PV_MIND_RESTING { state = "想打个盹" }
        else if preference == PV_DESK_CALM { state = "喜欢安静陪伴" }
        else if preference == PV_DESK_PLAY { state = "喜欢一起玩耍" }
        else if preference == nil && play_habit >= 3 && play_habit > calm_habit { state = "最近爱击掌" }
        else if preference == nil && calm_habit >= 3 && calm_habit > play_habit { state = "喜欢被摸摸" }
        else if mind == PV_MIND_PLAYFUL { state = "玩兴正浓" }
        else if mood >= 75 { state = "心情很好" }
        else { state = "悠闲自在" }
        return "相伴第 \(days) 天 · \(trait) · \(state)"
    }
}

final class InteractionView: NSView {
    static let panelSize = CGSize(width: 420, height: 254)
    static func size(in usable: CGRect) -> CGSize {
        CGSize(width: min(panelSize.width, max(300, floor(usable.width - 12))), height: panelSize.height)
    }
    let dismissButton = PetButton("关闭本地互动", style: .close, frame: .zero)
    let statusLabel = NSTextField(labelWithString: "")
    let speech = Speech()
    private(set) var choices: [PetButton] = []
    private let portrait: NSImage
    private let nameField = NSTextField(labelWithString: "")
    private let local = NSTextField(labelWithString: "本地互动")
    private(set) var above = true
    private(set) var tailX = panelSize.width / 2
    private var topInset: CGFloat { above ? 0 : 26 }
    private var scale: CGFloat { bounds.width / Self.panelSize.width }
    private var contrast: Bool { NSWorkspace.shared.accessibilityDisplayShouldIncreaseContrast }
    private(set) var line: Dialogue
    var message: String { line.text }
    var onClose: (() -> Void)?
    var onReply: ((ReplyKind) -> Dialogue?)?
    override var isFlipped: Bool { true }

    init(name: String, portrait: NSImage, copy: FrameworkSpeech) {
        self.portrait = portrait
        line = copy.welcome
        super.init(frame: CGRect(origin: .zero, size: Self.panelSize))
        nameField.stringValue = name
        nameField.font = .systemFont(ofSize: 15, weight: .semibold)
        nameField.usesSingleLineMode = true
        nameField.lineBreakMode = .byTruncatingTail
        nameField.toolTip = name
        local.font = .systemFont(ofSize: 12, weight: .medium)
        statusLabel.usesSingleLineMode = true
        for view in [nameField, local, statusLabel, speech] as [NSView] { addSubview(view) }
        for kind in ReplyKind.allCases {
            let button = PetButton(copy.choices[Int(kind.rawValue)], style: .choice(kind), frame: .zero)
            button.actionHandler = { [weak self] in self?.choose(kind) }
            choices.append(button)
            addSubview(button)
        }
        dismissButton.actionHandler = { [weak self] in self?.onClose?() }
        addSubview(dismissButton)
        let controls = choices + [dismissButton]
        for (index, button) in controls.enumerated() {
            button.nextKeyView = controls[(index + 1) % controls.count]
        }
        position(above: true, tailX: tailX)
    }

    required init?(coder: NSCoder) { fatalError() }

    func updateStatus(_ snapshot: PvLifeSnapshot?, preference: UInt32? = nil) {
        statusLabel.isHidden = snapshot == nil
        let text = snapshot?.statusLine(preference: preference)
        statusLabel.toolTip = text
        statusLabel.stringValue = text ?? ""
        fitStatus()
    }

    private func fitStatus() {
        for size: CGFloat in [13, 12, 11, 10.5] {
            statusLabel.font = .systemFont(ofSize: size, weight: .medium)
            if statusLabel.intrinsicContentSize.width <= statusLabel.frame.width { break }
        }
    }

    func position(above: Bool, tailX: CGFloat) {
        self.above = above
        self.tailX = tailX
        let t = topInset
        let left = (100 * scale).rounded()
        let right = (354 * scale).rounded()
        dismissButton.frame = CGRect(x: right - 28, y: t + 39, width: 28, height: 28)
        let nameWidth = min(right-left-106, ceil(nameField.intrinsicContentSize.width) + 8)
        nameField.frame = CGRect(x:left, y:t+44, width:nameWidth, height:21)
        local.frame = CGRect(x:nameField.frame.maxX+17, y:t+46, width:56, height:18)
        statusLabel.frame = CGRect(x:left, y:t+67, width:floor(287 * scale), height:19)
        fitStatus()
        let margin = (48 * scale).rounded()
        let step = (bounds.width - 2*margin+6)/3
        for (index, button) in choices.enumerated() {
            button.frame = CGRect(x: (margin + CGFloat(index)*step).rounded(), y:t+161,
                                  width:(step-6).rounded(), height:42)
        }
        applyStyle()
    }

    private func choose(_ kind: ReplyKind) {
        PackStage.mark(.reply)
        guard let reply = onReply?(kind) else { return }
        for (index, button) in choices.enumerated() { button.chosen = index == Int(kind.rawValue) }
        line = reply
        applyStyle()
        window?.invalidateShadow()
        PackStage.mark(.accessibility)
        NSAccessibility.post(element: speech, notification: .valueChanged)
    }

    private func applyStyle() {
        let ink = line.style.colors
        PackStage.mark(.contrast)
        let contrast = self.contrast
        nameField.textColor = ink.text
        local.textColor = contrast ? ink.text : ink.accent
        statusLabel.textColor = contrast ? ink.text : ink.secondary
        for button in choices + [dismissButton] { button.skin = line.style }
        let margin = (50 * scale).rounded()
        speech.present(line, area: CGRect(x: margin, y: topInset+87, width: bounds.width-2*margin, height:70),
                       contrast: contrast)
        needsDisplay = true
    }

    override func draw(_ dirtyRect: NSRect) {
        let style = line.style
        NSGraphicsContext.saveGraphicsState()
        let transform = NSAffineTransform()
        transform.translateX(by: 0, yBy: topInset)
        transform.scaleX(by: scale, yBy: 1)
        transform.concat()
        BubbleArt(style: style, above: above, tip: tailX / scale, contrast: contrast).draw()
        NSGraphicsContext.restoreGraphicsState()
        let mark = CGRect(x: 52*scale, y: topInset + 61 - 20*scale, width: 40*scale, height: 40*scale)
        let enamel = NSBezierPath(ovalIn: mark)
        enamel.wash(.white, NSColor(hex: 0xEBE4FF))
        enamel.pen(style.colors.edge, 1.2)
        Ink.photo(portrait, in: mark.insetBy(dx: 1, dy: 1))
        Ink.sparkle(CGPoint(x: nameField.frame.maxX+8, y: topInset+54), 4.5, color:style.colors.edge)
    }
}
