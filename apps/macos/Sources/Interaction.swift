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

final class InteractionView: NSView {
    static let panelSize = CGSize(width: 350, height: 194)
    static let welcome = "你来啦！我刚好攒了一尾巴的故事。"
    let dismissButton: PetButton
    private(set) var choices: [PetButton] = []
    private let portrait: NSImage
    private let response = NSTextField(wrappingLabelWithString: "")
    private let nameField = NSTextField(labelWithString: "")
    private let local = NSTextField(labelWithString: "本地互动")
    private var above = true
    private var tailX = panelSize.width / 2
    private var topInset: CGFloat { above ? 0 : 14 }
    var onClose: (() -> Void)?
    var onReply: ((ReplyKind) -> String)?
    var message: String { response.stringValue }
    override var isFlipped: Bool { true }

    init(name: String, portrait: NSImage) {
        self.portrait = portrait
        dismissButton = PetButton("关闭本地互动", style: .close, frame: .zero)
        super.init(frame: CGRect(origin: .zero, size: Self.panelSize))
        nameField.stringValue = name
        nameField.font = .systemFont(ofSize: 16, weight: .bold)
        nameField.textColor = Ink.primary
        nameField.lineBreakMode = .byTruncatingTail
        nameField.toolTip = name
        addSubview(nameField)
        local.textColor = Ink.accent
        local.font = .systemFont(ofSize: 12, weight: .medium)
        addSubview(local)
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
        showMessage(Self.welcome)
    }

    required init?(coder: NSCoder) { fatalError() }

    func position(above: Bool, tailX: CGFloat) {
        self.above = above
        self.tailX = tailX
        let t = topInset
        let nameSize = (nameField.stringValue as NSString).size(
            withAttributes: [.font: nameField.font ?? NSFont.systemFont(ofSize: 16)])
        let width = min(145, ceil(nameSize.width) + 8)
        nameField.frame = CGRect(x: 65, y: t + 22, width: width, height: 24)
        local.frame = CGRect(x: nameField.frame.maxX + 15, y: t + 25, width: 70, height: 20)
        dismissButton.frame = CGRect(x: bounds.width - 44, y: t + 14, width: 30, height: 30)
        for (index, button) in choices.enumerated() {
            button.frame = CGRect(x: 19 + CGFloat(index) * 107, y: t + 124, width: 98, height: 37)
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
        response.frame = CGRect(x: area.minX, y: topInset + 85 - (h / 2).rounded(),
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
        Ink.oval(CGPoint(x: 39, y: t + 33), width: 43, height: 43, color: Ink.mist)
        Ink.photo(portrait, in: CGRect(x: 19, y: t + 11, width: 40, height: 40))
        Ink.sparkle(CGPoint(x: nameField.frame.maxX + 7, y: t + 33), 4.5, color: Ink.gold)
        Ink.sparkle(CGPoint(x: 289, y: t + 23), 6, color: Ink.gold.withAlphaComponent(0.85))
        Ink.sparkle(CGPoint(x: 299, y: t + 35), 3, color: Ink.gold)
    }
}
