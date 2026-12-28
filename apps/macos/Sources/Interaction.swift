import AppKit

/// Only explicitly opened surfaces can take keyboard input. Keep the underlying
/// application active and give focus back on dismissal.
final class ActionPanel: NSPanel {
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

    override func performKeyEquivalent(with event: NSEvent) -> Bool {
        guard event.type == .keyDown, (firstResponder as? NSTextView)?.hasMarkedText() != true else {
            return super.performKeyEquivalent(with: event)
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
    var statusLine: String {
        let trait: String
        if activity >= 65 { trait = "爱热闹" }
        else if curiosity >= 60 { trait = "爱观察" }
        else if activity <= 35 { trait = "慢性子" }
        else { trait = "温和" }

        let state: String
        if mind == PV_MIND_RESTING { state = "想打个盹" }
        else if play_habit >= 3 && play_habit > calm_habit { state = "最近爱击掌" }
        else if calm_habit >= 3 && calm_habit > play_habit { state = "喜欢被摸摸" }
        else if mind == PV_MIND_PLAYFUL { state = "玩兴正浓" }
        else if mood >= 75 { state = "心情很好" }
        else { state = "悠闲自在" }
        return "相伴第 \(days) 天 · \(trait) · \(state)"
    }
}

final class InteractionView: NSView {
    static let panelSize = CGSize(width: 350, height: 212)
    static func size(in usable: CGRect) -> CGSize {
        CGSize(width: min(panelSize.width, max(300, floor(usable.width - 12))), height: panelSize.height)
    }
    let dismissButton: PetButton
    let statusLabel = NSTextField(labelWithString: "")
    private(set) var choices: [PetButton] = []
    private let portrait: NSImage
    private let response = NSTextField(wrappingLabelWithString: "")
    private let nameField = NSTextField(labelWithString: "")
    private let local = NSTextField(labelWithString: "本地互动")
    private(set) var above = true
    private(set) var tailX = panelSize.width / 2
    private var topInset: CGFloat { above ? 0 : 14 }
    var onClose: (() -> Void)?
    var onReply: ((ReplyKind) -> String)?
    var message: String { response.stringValue }
    override var isFlipped: Bool { true }

    init(name: String, portrait: NSImage, welcome: String) {
        self.portrait = portrait
        dismissButton = PetButton("关闭本地互动", style: .close, frame: .zero)
        super.init(frame: CGRect(origin: .zero, size: Self.panelSize))
        nameField.stringValue = name
        nameField.font = .systemFont(ofSize: 16, weight: .bold)
        nameField.textColor = Ink.primary
        nameField.usesSingleLineMode = true
        nameField.lineBreakMode = .byTruncatingTail
        nameField.toolTip = name
        addSubview(nameField)
        local.textColor = Ink.accent
        local.font = .systemFont(ofSize: 12, weight: .medium)
        addSubview(local)
        statusLabel.usesSingleLineMode = true
        statusLabel.lineBreakMode = .byTruncatingTail
        statusLabel.textColor = Ink.secondary
        addSubview(statusLabel)
        response.maximumNumberOfLines = 3
        response.lineBreakMode = .byWordWrapping
        response.textColor = Ink.primary
        addSubview(response)
        for kind in ReplyKind.allCases {
            let button = PetButton(kind.title, style: .choice(kind), frame: .zero)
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
        showMessage(welcome)
    }

    required init?(coder: NSCoder) { fatalError() }

    func updateStatus(_ snapshot: PvLifeSnapshot?) {
        statusLabel.isHidden = snapshot == nil
        statusLabel.toolTip = snapshot?.statusLine
        statusLabel.stringValue = snapshot?.statusLine ?? ""
        fitStatus()
    }

    private func fitStatus() {
        // Preserve the complete phrase, including seven-digit day counts,
        // when the available screen is narrower than the regular bubble.
        for size: CGFloat in [13, 12, 11] {
            statusLabel.font = .systemFont(ofSize: size, weight: .medium)
            if statusLabel.intrinsicContentSize.width <= statusLabel.frame.width { break }
        }
    }

    func position(above: Bool, tailX: CGFloat) {
        self.above = above
        self.tailX = tailX
        let t = topInset
        let nameSize = (nameField.stringValue as NSString).size(
            withAttributes: [.font: nameField.font ?? NSFont.systemFont(ofSize: 16)])
        let width = min(bounds.width - 202, ceil(nameSize.width) + 6)
        nameField.frame = CGRect(x: 70, y: t + 14, width: width, height: 23)
        local.frame = CGRect(x: nameField.frame.maxX + 16, y: t + 17, width: 58, height: 20)
        statusLabel.frame = CGRect(x: 70, y: t + 41, width: bounds.width - 86, height: 20)
        fitStatus()
        dismissButton.frame = CGRect(x: bounds.width - 44, y: t + 11, width: 30, height: 30)
        let step = (bounds.width - 29) / 3
        for (index, button) in choices.enumerated() {
            button.frame = CGRect(x: (19 + CGFloat(index) * step).rounded(),
                                  y: t + 142, width: (step - 9).rounded(), height: 37)
        }
        centerMessage()
        needsDisplay = true
    }

    private func choose(_ kind: ReplyKind) {
        guard let text = onReply?(kind), !text.isEmpty else { return }
        for (index, button) in choices.enumerated() {
            button.chosen = index == Int(kind.rawValue)
        }
        showMessage(text)
        NSAccessibility.post(element: response, notification: .valueChanged)
    }

    private func showMessage(_ text: String) {
        response.toolTip = text
        let paragraph = NSMutableParagraphStyle()
        paragraph.lineBreakMode = .byWordWrapping
        paragraph.lineSpacing = 2
        paragraph.alignment = .left
        response.attributedStringValue = NSAttributedString(string: text, attributes: [
            .font: NSFont.systemFont(ofSize: 15, weight: .medium),
            .foregroundColor: Ink.primary, .paragraphStyle: paragraph
        ])
        centerMessage()
    }

    private func centerMessage() {
        let area = CGRect(x: 21, y: 0, width: bounds.width - 42, height: 68)
        let h = min(area.height, ceil(response.cell?.cellSize(forBounds: area).height ?? 45))
        response.frame = CGRect(x: area.minX, y: topInset + 101 - (h / 2).rounded(),
                                width: area.width, height: h)
    }

    /// A continuous curved tail, clamped away from either rounded corner.
    private func outline() -> NSBezierPath {
        let path = NSBezierPath()
        let bottom = bounds.height - 15
        let right = bounds.width - 1
        func p(_ x: CGFloat, _ y: CGFloat) -> CGPoint {
            CGPoint(x: x, y: above ? y : bounds.height - y)
        }
        path.move(to: p(28, 1))
        path.line(to: p(right - 27, 1))
        path.curve(to: p(right, 28), controlPoint1: p(right - 10, 1), controlPoint2: p(right, 11))
        path.line(to: p(right, bottom - 27))
        path.curve(to: p(right - 27, bottom), controlPoint1: p(right, bottom - 10),
                   controlPoint2: p(right - 10, bottom))
        path.line(to: p(tailX + 17, bottom))
        path.curve(to: p(tailX - 2, bottom + 13), controlPoint1: p(tailX + 9, bottom),
                   controlPoint2: p(tailX + 9, bottom + 12))
        path.curve(to: p(tailX - 17, bottom), controlPoint1: p(tailX - 8, bottom + 13),
                   controlPoint2: p(tailX - 5, bottom))
        path.line(to: p(28, bottom))
        path.curve(to: p(1, bottom - 27), controlPoint1: p(11, bottom), controlPoint2: p(1, bottom - 11))
        path.line(to: p(1, 28))
        path.curve(to: p(28, 1), controlPoint1: p(1, 11), controlPoint2: p(11, 1))
        path.close()
        return path
    }

    override func draw(_ dirtyRect: NSRect) {
        let t = topInset
        let shape = outline()
        NSGradient(starting: Ink.cream, ending: .pair(0xFBF5FF, 0x352947))?.draw(in: shape, angle: 90)
        shape.outline(NSWorkspace.shared.accessibilityDisplayShouldIncreaseContrast ? Ink.primary :
                      .pair(0xEBCC94, 0xA98E6D), width: 1.5)
        Ink.oval(CGPoint(x: 40, y: t + 36), width: 46, height: 46, color: Ink.mist)
        Ink.photo(portrait, in: CGRect(x: 18, y: t + 12, width: 44, height: 44))
        Ink.sparkle(CGPoint(x: nameField.frame.maxX + 8, y: t + 25), 4.5, color: Ink.gold)
    }
}
