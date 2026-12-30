import AppKit

final class BlowView: NSView {
    let blow = BlowButton("吹泡泡", help: "按住鼠标或空格吹，松开后送风。回车或辅助按压可直接吹出中泡。")
    let wind = BlowButton("送风", help: "松开后点一下、按空格或回车，给泡泡送风。")
    let close = BlowButton("关闭", help: "关闭吹泡泡，也可以按 Esc。")
    var buttons: [BlowButton] { [blow, wind, close] }
    let instruction = NSTextField(labelWithString: "")
    let heading = NSTextField(labelWithString: "吹泡泡")
    private let portrait: NSImage
    var contrast: Bool? { didSet { restyle() } }
    private(set) var state: PvBubbleState
    override var isFlipped: Bool { true }
    var shape: NSBezierPath { .rounded(bounds.insetBy(dx: 1, dy: 1), 24) }
    var art: BlowArt {
        BlowArt(dark: effectiveAppearance.bestMatch(from: [.aqua, .darkAqua]) == .darkAqua,
                bold: contrast ?? NSWorkspace.shared.accessibilityDisplayShouldIncreaseContrast)
    }

    init(size: CGSize, state: PvBubbleState, portrait: NSImage, contrast: Bool?) {
        self.state = state
        self.portrait = portrait
        self.contrast = contrast
        super.init(frame: CGRect(origin: .zero, size: size))
        heading.font = Ink.roundedFont(17, .bold)
        heading.frame = CGRect(x: 50, y: 12, width: 105, height: 23)
        instruction.font = .systemFont(ofSize: 14, weight: .medium)
        instruction.alignment = .center
        instruction.frame = CGRect(x: 10, y: 123, width: size.width - 20, height: 22)
        addSubview(heading)
        addSubview(instruction)
        for button in buttons { addSubview(button) }
        blow.nextKeyView = wind
        wind.nextKeyView = close
        close.nextKeyView = blow
        arrange()
        reflect()
    }

    required init?(coder: NSCoder) { fatalError() }

    override func setFrameSize(_ size: NSSize) {
        super.setFrameSize(size)
        arrange()
    }

    private func arrange() {
        let portion = floor((bounds.width - 44) / 10)
        instruction.frame.size.width = bounds.width - 20
        blow.frame = CGRect(x: 14, y: 154, width: 4 * portion, height: 38)
        wind.frame = CGRect(x: blow.frame.maxX + 8, y: 154, width: 3 * portion, height: 38)
        close.frame = CGRect(x: wind.frame.maxX + 8, y: 154,
                             width: bounds.width - wind.frame.maxX - 22, height: 38)
    }

    override func viewDidChangeEffectiveAppearance() {
        super.viewDidChangeEffectiveAppearance()
        restyle()
    }

    private func restyle() {
        instruction.textColor = art.ink
        heading.textColor = art.ink
        needsDisplay = true
        for button in buttons { button.needsDisplay = true }
    }

    func update(_ next: PvBubbleState) {
        guard state.phase != next.phase || state.flags != next.flags ||
              state.round != next.round || state.size_permille != next.size_permille else { return }
        let statusChanged = state.phase != next.phase || state.flags != next.flags ||
            (state.size_permille == 1000) != (next.size_permille == 1000)
        state = next
        if statusChanged {
            reflect()
            NSAccessibility.post(element: instruction, notification: .valueChanged)
        } else { needsDisplay = true }
    }

    private func reflect() {
        switch state.phase {
        case PV_BUBBLE_BLOWING:
            instruction.stringValue = state.size_permille == 1000 ? "吹好啦，松开就能送风" : "慢慢吹，松开后送风"
        case PV_BUBBLE_WAIT_WIND: instruction.stringValue = "滚一下，或点送风"
        case PV_BUBBLE_LIFTING: instruction.stringValue = "接住啦！"
        case PV_BUBBLE_POPPING: instruction.stringValue = "噗，泡泡破了"
        default:
            instruction.stringValue = state.flags & PV_BUBBLE_HOLD_EXPIRED != 0
                ? "松开后再试一次" : "按住空格吹，松开后送风"
        }
        blow.isEnabled = state.flags & PV_BUBBLE_CAN_BLOW != 0 || state.phase == PV_BUBBLE_BLOWING
        wind.isEnabled = state.flags & PV_BUBBLE_CAN_WIND != 0
        blow.setAccessibilityValue(instruction.stringValue)
        restyle()
    }

    override func draw(_ dirtyRect: NSRect) {
        NSGraphicsContext.current?.cgContext.clear(bounds)
        art.draw(in: bounds, shape: shape, state: state, portrait: portrait)
    }
}

/// Native controls retain their labels, focus ring and accessibility actions.
/// Only the panel pairs mouse/key edges. Never re-activate via performClick.
final class BlowButton: NSButton, NSTextInputClient {
    var shape: NSBezierPath { .rounded(bounds.insetBy(dx: 1, dy: 1), 13) }
    override var acceptsFirstResponder: Bool { true }
    override var isFlipped: Bool { true }
    private var panel: BlowPanel? { window as? BlowPanel }

    init(_ label: String, help: String) {
        super.init(frame: .zero)
        isBordered = false
        setButtonType(.momentaryChange)
        title = label
        font = .systemFont(ofSize: 14, weight: .semibold)
        setAccessibilityLabel(label)
        setAccessibilityHelp(help)
        toolTip = help
        focusRingType = .exterior
    }

    required init?(coder: NSCoder) { fatalError() }
    override func drawFocusRingMask() { shape.fill() }
    override var focusRingMaskBounds: NSRect { shape.bounds }
    override func accessibilityPerformPress() -> Bool { panel?.accessible(self) == true }
    override func cancelOperation(_ sender: Any?) { panel?.onDismiss?() }
    override func performClick(_ sender: Any?) {}
    override func mouseDown(with event: NSEvent) {}
    #if compiler(>=6.2)
    @available(macOS 26.0, *)
    override func mouseCancelled(with event: NSEvent) { panel?.lostCapture(at: event.timestamp) }
    #endif

    override func keyDown(with event: NSEvent) {
        if [36, 49, 76].contains(event.keyCode) { return }
        if event.modifierFlags.intersection([.command, .control, .function]).isEmpty,
           let scalar = event.characters?.unicodeScalars.first, !CharacterSet.controlCharacters.contains(scalar) {
            interpretKeyEvents([event])
        } else { super.keyDown(with: event) }
    }

    // No text store, no selection and no forwarding of composed text.
    func setMarkedText(_ string: Any, selectedRange: NSRange, replacementRange: NSRange) { panel?.onDismiss?() }
    func insertText(_ string: Any, replacementRange: NSRange) {}
    func hasMarkedText() -> Bool { false }
    func unmarkText() {}
    func markedRange() -> NSRange { NSRange(location: NSNotFound, length: 0) }
    func selectedRange() -> NSRange { markedRange() }
    func validAttributesForMarkedText() -> [NSAttributedString.Key] { [] }
    func attributedSubstring(forProposedRange range: NSRange, actualRange: NSRangePointer?) -> NSAttributedString? { nil }
    func characterIndex(for point: NSPoint) -> Int { NSNotFound }
    func firstRect(forCharacterRange range: NSRange, actualRange: NSRangePointer?) -> NSRect { .zero }

    override func draw(_ dirtyRect: NSRect) {
        guard let board = superview as? BlowView, let font else { return }
        let primary = self !== board.close && isEnabled
        let art = board.art
        let rim = art.button(shape, primary: primary, disabled: !isEnabled, pressed: isHighlighted)
        let title = title as NSString
        let attributes: [NSAttributedString.Key: Any] = [.font: font, .foregroundColor: rim]
        let size = title.size(withAttributes: attributes)
        title.draw(at: CGPoint(x: ((bounds.width - size.width) / 2).rounded(),
                               y: ((bounds.height - size.height) / 2).rounded() + (isHighlighted ? 1 : 0)),
                   withAttributes: attributes)
    }
}
