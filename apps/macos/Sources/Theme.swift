import AppKit

extension NSColor {
    convenience init(hex: Int, alpha: CGFloat = 1) {
        self.init(srgbRed: CGFloat((hex >> 16) & 255) / 255,
                  green: CGFloat((hex >> 8) & 255) / 255,
                  blue: CGFloat(hex & 255) / 255, alpha: alpha)
    }

    static func pair(_ light: Int, _ dark: Int) -> NSColor {
        NSColor(name: nil) { appearance in
            NSColor(hex: appearance.bestMatch(from: [.aqua, .darkAqua]) == .darkAqua ? dark : light)
        }
    }
}

enum Ink {
    static let primary = NSColor.pair(0x362648, 0xFFF7F1)
    static let secondary = NSColor.pair(0x6D5B7B, 0xD6C7E6)
    static let accent = NSColor.pair(0x62409E, 0xDFCBFF)
    static let cream = NSColor.pair(0xFFFDF7, 0x2F263E)
    static let mist = NSColor.pair(0xEFE7FF, 0x392A57)
    static let paper = NSColor.pair(0xFFFFFF, 0x423456)
    static let edge = NSColor.pair(0xDDD1E9, 0x685579)
    static let gold = NSColor.pair(0xEFAF42, 0xFFD27E)
    static let error = NSColor.pair(0xB32951, 0xFF9FAF)

    static func roundedFont(_ size: CGFloat, _ weight: NSFont.Weight) -> NSFont {
        let base = NSFont.systemFont(ofSize: size, weight: weight)
        return base.fontDescriptor.withDesign(.rounded).flatMap { NSFont(descriptor: $0, size: size) } ?? base
    }

    static func sparkle(_ center: CGPoint, _ radius: CGFloat, color: NSColor) {
        let path = NSBezierPath()
        path.move(to: CGPoint(x: center.x, y: center.y - radius))
        for i in 0..<4 {
            let a = CGFloat(i) * .pi / 2
            let b = a + .pi / 2
            func point(_ angle: CGFloat, _ scale: CGFloat) -> CGPoint {
                CGPoint(x: center.x + sin(angle) * radius * scale,
                        y: center.y - cos(angle) * radius * scale)
            }
            path.curve(to: point(b, 1), controlPoint1: point(a, 0.29), controlPoint2: point(b, 0.29))
        }
        path.close()
        color.setFill()
        path.fill()
    }

    static func oval(_ center: CGPoint, width: CGFloat, height: CGFloat, color: NSColor) {
        color.setFill()
        NSBezierPath(ovalIn: CGRect(x: center.x - width / 2, y: center.y - height / 2,
                                   width: width, height: height)).fill()
    }

    static func symbol(_ name: String, size: CGFloat, weight: NSFont.Weight = .semibold,
                       in rect: CGRect, color: NSColor) {
        let config = NSImage.SymbolConfiguration(pointSize: size, weight: weight)
            .applying(.init(hierarchicalColor: color))
        guard let image = NSImage(systemSymbolName: name, accessibilityDescription: nil)?
            .withSymbolConfiguration(config) else { return }
        let dest = CGRect(x: (rect.midX - image.size.width / 2).rounded(),
                          y: (rect.midY - image.size.height / 2).rounded(),
                          width: image.size.width, height: image.size.height)
        image.draw(in: dest, from: .zero, operation: .sourceOver, fraction: 1, respectFlipped: true, hints: nil)
    }

    static func photo(_ image: NSImage, in rect: CGRect) {
        let ratio = min(rect.width / image.size.width, rect.height / image.size.height)
        let size = CGSize(width: image.size.width * ratio, height: image.size.height * ratio)
        let dest = CGRect(x: rect.midX - size.width / 2, y: rect.midY - size.height / 2,
                          width: size.width, height: size.height)
        image.draw(in: dest, from: .zero, operation: .sourceOver, fraction: 1,
                   respectFlipped: true, hints: [.interpolation: NSImageInterpolation.high.rawValue])
    }
}

extension NSBezierPath {
    static func rounded(_ rect: CGRect, _ radius: CGFloat) -> NSBezierPath {
        NSBezierPath(roundedRect: rect, xRadius: radius, yRadius: radius)
    }

    func outline(_ color: NSColor, width: CGFloat = 1) {
        color.setStroke()
        lineWidth = width
        stroke()
    }

    func paint(_ color: NSColor) {
        color.setFill()
        fill()
    }
}

extension NSView {
    @discardableResult
    func text(_ string: String, frame: CGRect, size: CGFloat, weight: NSFont.Weight = .regular,
              color: NSColor = Ink.primary, alignment: NSTextAlignment = .center) -> NSTextField {
        let label = NSTextField(labelWithString: string)
        label.font = .systemFont(ofSize: size, weight: weight)
        label.textColor = color
        label.alignment = alignment
        label.lineBreakMode = .byTruncatingTail
        label.frame = frame
        addSubview(label)
        return label
    }
}

final class PetButton: NSButton {
    enum Style {
        case primary(ProfileCard.Mode), close, choice(ReplyKind)
        case invitation(affirmative: Bool), nextExample
    }

    let style: Style
    var actionHandler: (() -> Void)?
    var onReaderFocus: ((Bool) -> Void)?
    var highContrast: Bool?
    var chosen = false {
        didSet { needsDisplay = true; setAccessibilityValue(chosen ? "已选择" : nil) }
    }
    private var hoverArea: NSTrackingArea?
    var skin: BubbleStyle = .cloud { didSet { needsDisplay = true } }
    override var isFlipped: Bool { true }
    private(set) var drawn = false
    private(set) var hovered = false {
        didSet { needsDisplay = true }
    }

    init(_ label: String, style: Style, frame: CGRect) {
        self.style = style
        super.init(frame: frame)
        isBordered = false
        setButtonType(.momentaryChange)
        setAccessibilityLabel(label)
        title = label
        target = self
        action = #selector(invoke)
        focusRingType = .exterior
    }
    required init?(coder: NSCoder) { fatalError() }
    override var acceptsFirstResponder: Bool { true }
    override func acceptsFirstMouse(for event: NSEvent?) -> Bool { true }
    @objc private func invoke() { actionHandler?() }

    // An automatic invitation never becomes the key panel. Dispatch the
    // same action as a click, guarded by the current view and its ticket.
    override func accessibilityPerformPress() -> Bool {
        guard case .invitation = style else { return super.accessibilityPerformPress() }
        guard isEnabled, !isHiddenOrHasHiddenAncestor, window != nil, actionHandler != nil,
              let action else { return false }
        return sendAction(action, to: target)
    }

    override func setAccessibilityFocused(_ focused: Bool) {
        super.setAccessibilityFocused(focused)
        onReaderFocus?(focused)
    }

    override func updateTrackingAreas() {
        super.updateTrackingAreas()
        if let hoverArea { removeTrackingArea(hoverArea) }
        let area = NSTrackingArea(rect: .zero,
                                  options: [.inVisibleRect, .mouseEnteredAndExited, .activeAlways],
                                  owner: self, userInfo: nil)
        addTrackingArea(area)
        hoverArea = area
    }
    override func mouseEntered(with event: NSEvent) { hovered = true }
    override func mouseExited(with event: NSEvent) { hovered = false }
    override var focusRingMaskBounds: NSRect { bounds }
    override func drawFocusRingMask() { buttonShape(in: bounds.insetBy(dx: 1, dy: 2)).fill() }

    override func draw(_ dirtyRect: NSRect) {
        defer { drawn = true }
        let contrast = highContrast ?? NSWorkspace.shared.accessibilityDisplayShouldIncreaseContrast
        switch style {
        case .close:
            let ink = skin.colors
            let path = NSBezierPath(ovalIn: bounds.insetBy(dx: 1, dy: 1))
            let hot = isHighlighted || hovered
            path.paint(hot ? ink.text : ink.text.withAlphaComponent(0.07))
            if contrast || hot { path.pen(ink.text, 1.2) }
            Ink.symbol("xmark", size: isHighlighted ? 10 : 12, weight: .bold,
                       in: bounds, color: hot ? ink.top : ink.text)
        case .primary(let mode): drawAction(mode, contrast: contrast)
        case .choice(let kind): drawChoice(kind, contrast: contrast)
        case .invitation(let yes): drawInvitation(affirmative: yes, contrast: contrast)
        case .nextExample:
            let ink = skin.colors
            let hot = hovered || isHighlighted
            let box = NSBezierPath.rounded(bounds.insetBy(dx: 1, dy: 1), 10)
            box.paint(hot ? ink.accent : ink.top)
            box.pen(ink.accent, 1)
            drawLabel(in: bounds, size: 12, color: hot ? ink.bottom : ink.accent)
        }
    }

    func drawLabel(in rect: CGRect, size: CGFloat, color: NSColor) {
        let attributes: [NSAttributedString.Key: Any] = [
            .font: NSFont.systemFont(ofSize: size, weight: .semibold), .foregroundColor: color
        ]
        let labelSize = (title as NSString).size(withAttributes: attributes)
        let origin = CGPoint(x: (rect.midX - labelSize.width / 2).rounded(),
                             y: (rect.midY - labelSize.height / 2).rounded())
        if labelSize.width > rect.width {
            // A pack's display name can be wider than the adoption button.
            let paragraph = NSMutableParagraphStyle()
            paragraph.alignment = .center
            paragraph.lineBreakMode = .byTruncatingTail
            var fitted = attributes
            fitted[.paragraphStyle] = paragraph
            let box = CGRect(x: rect.minX, y: origin.y, width: rect.width, height: ceil(labelSize.height))
            (title as NSString).draw(in: box, withAttributes: fitted)
            return
        }
        (title as NSString).draw(at: origin, withAttributes: attributes)
    }
}
