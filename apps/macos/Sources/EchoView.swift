import AppKit

/// This panel borrows the keyboard only after an explicit menu selection.
/// Space on the pad is consumed before AppKit can synthesize a second click.
final class EchoPanel: ActionPanel {
    private let simulated: Bool
    var acceptsInput: Bool { simulated || (isVisible && isKeyWindow && isOnActiveSpace) }

    init(view: EchoView, simulated: Bool) {
        self.simulated = simulated
        super.init(view: view, title: "学节奏", movable: false)
    }

    private func handle(_ event: NSEvent) -> Bool {
        guard acceptsInput, let view = contentView as? EchoView else { return false }
        if event.type == .keyUp && event.keyCode == 49 && view.drum.spaceDown {
            view.drum.releaseSpace()
            return true
        }
        guard event.type == .keyDown else { return false }
        if (firstResponder as? NSTextInputClient)?.hasMarkedText() == true {
            onDismiss?()
            return true
        }
        let flags = event.modifierFlags.intersection(.deviceIndependentFlagsMask)
        if event.keyCode == 48 && (flags.isEmpty || flags == .shift) {
            return makeFirstResponder(firstResponder === view.drum ? view.close : view.drum)
        }
        guard firstResponder === view.drum, event.keyCode == 49, flags.isEmpty else { return false }
        if !event.isARepeat { view.drum.pressSpace() }
        return true
    }

    override func sendEvent(_ event: NSEvent) {
        if !handle(event) { super.sendEvent(event) }
    }

    override func performKeyEquivalent(with event: NSEvent) -> Bool {
        handle(event) || super.performKeyEquivalent(with: event)
    }
}

final class EchoView: NSView {
    let drum: EchoDrum
    let close = PetButton("关闭学节奏", style: .close, frame: .zero)
    let instruction = NSTextField(labelWithString: "")
    private let heading = NSTextField(labelWithString: "学节奏")
    private(set) var state: PvEchoState
    private let role: Builtin?
    private let contrast: Bool?
    var onTap: (() -> Void)?
    var onClose: (() -> Void)?
    override var isFlipped: Bool { true }
    var colors: EchoArt { EchoArt(role: role, contrast: contrast ?? NSWorkspace.shared.accessibilityDisplayShouldIncreaseContrast) }

    static func placement(pet: CGRect, in area: CGRect) -> CGRect? {
        let size = CGSize(width: min(306, floor(area.width)), height: 208)
        guard size.width >= 248, area.height >= size.height,
              area.insetBy(dx: -0.5, dy: -0.5).contains(pet) else { return nil }
        let rect = Desktop.bubble(size: size, pet: pet, in: area).rect
        if area.contains(rect) && !rect.intersects(pet) { return rect }
        // Short, wide displays may only have room beside a window ledge.
        for right in [true, false] {
            let space = right ? area.maxX - pet.maxX : pet.minX - area.minX
            let width = min(floor(space), size.width)
            guard width >= 248 else { continue }
            let x = right ? pet.maxX : pet.minX - width
            let side = CGRect(x: x, y: (pet.midY - size.height / 2).rounded(), width: width, height: size.height)
            let result = Desktop.clipped(side, to: area)
            if area.contains(result) && !result.intersects(pet) { return result }
        }
        return nil
    }

    init(role: Builtin?, size: CGSize, state: PvEchoState, contrast: Bool?) {
        self.state = state
        self.role = role
        self.contrast = contrast
        drum = EchoDrum(frame: CGRect(x: floor(size.width / 2) - 82, y: 107, width: 164, height: 90))
        super.init(frame: CGRect(origin: .zero, size: size))
        heading.font = Ink.roundedFont(17, .bold)
        instruction.font = .systemFont(ofSize: 13, weight: .medium)
        heading.frame = CGRect(x: 46, y: 13, width: size.width - 92, height: 24)
        instruction.frame = CGRect(x: 10, y: 40, width: size.width - 20, height: 20)
        for label in [heading, instruction] {
            label.alignment = .center
            label.autoresizingMask = .width
            label.textColor = colors.ink
            addSubview(label)
        }
        close.frame = CGRect(x: size.width - 41, y: 10, width: 29, height: 29)
        close.autoresizingMask = .minXMargin
        drum.autoresizingMask = [.minXMargin, .maxXMargin]
        close.highContrast = contrast
        updateCloseSkin()
        close.actionHandler = { [weak self] in self?.onClose?() }
        addSubview(drum)
        addSubview(close)
        drum.nextKeyView = close
        close.nextKeyView = drum
        reflect()
    }

    required init?(coder: NSCoder) { fatalError() }

    override func viewDidChangeEffectiveAppearance() {
        super.viewDidChangeEffectiveAppearance()
        updateCloseSkin()
    }

    private func updateCloseSkin() {
        let dark = effectiveAppearance.bestMatch(from: [.aqua, .darkAqua]) == .darkAqua
        close.skin = dark ? .night : role == .qingya ? .note : .mist
    }

    func update(_ next: PvEchoState) {
        guard next.phase != state.phase || next.input_count != state.input_count ||
                next.replay_count != state.replay_count || next.flags != state.flags else { return }
        state = next
        reflect()
        NSAccessibility.post(element: drum, notification: .valueChanged)
    }

    private func reflect() {
        let text: String
        let value: String
        switch state.phase {
        case PV_ECHO_PAUSING, PV_ECHO_REPLAYING:
            text = "轮到我啦"
            value = "已敲三下，伙伴回了 \(state.replay_count) 拍"
        case PV_ECHO_READY:
            text = "再敲三下试试"
            value = "回完三拍，可重新开始"
        default:
            text = "点鼓面或按空格，敲三下"
            value = "已敲 \(state.input_count) 拍，共三拍"
        }
        instruction.stringValue = text
        drum.setAccessibilityValue(value)
        needsDisplay = true
        drum.needsDisplay = true
    }

    override func draw(_ dirtyRect: NSRect) {
        NSGraphicsContext.current?.cgContext.clear(bounds)
        colors.drawSky(in: bounds, state: state)
    }
}

/// All input paths end at one target/action. Mouse down is the beat, even
/// when the user holds the button or the pet moves underneath it.
final class EchoDrum: NSButton, NSTextInputClient {
    private var pad: EchoView? { superview as? EchoView }
    private(set) var spaceDown = false
    private(set) var mouseHeld = false
    private var hover: NSTrackingArea?
    private var hot = false { didSet { needsDisplay = true } }
    var onCapture: ((Bool) -> Void)?
    override var isFlipped: Bool { true }
    override var acceptsFirstResponder: Bool { true }

    override init(frame: NSRect) {
        super.init(frame: frame)
        isBordered = false
        title = "敲鼓"
        setAccessibilityLabel("敲鼓")
        setAccessibilityHelp("点鼓面或按空格，敲三下")
        setButtonType(.momentaryChange)
        focusRingType = .exterior
        target = self
        action = #selector(strike)
    }

    required init?(coder: NSCoder) { fatalError() }

    override func updateTrackingAreas() {
        super.updateTrackingAreas()
        if let hover { removeTrackingArea(hover) }
        let area = NSTrackingArea(rect: .zero, options: [.activeAlways, .inVisibleRect, .mouseEnteredAndExited],
                                  owner: self, userInfo: nil)
        addTrackingArea(area)
        hover = area
    }

    override func mouseEntered(with event: NSEvent) { hot = true }
    override func mouseExited(with event: NSEvent) { hot = false }
    override func drawFocusRingMask() { EchoArt.silhouette.fill() }
    override var focusRingMaskBounds: NSRect { EchoArt.silhouette.bounds }

    override func hitTest(_ point: NSPoint) -> NSView? {
        EchoArt.silhouette.contains(convert(point, from: superview)) ? self : nil
    }

    @objc private func strike() { pad?.onTap?() }
    private func sendBeat() { sendAction(action, to: target) }

    override func accessibilityPerformPress() -> Bool {
        guard (window as? EchoPanel)?.acceptsInput == true, pad?.onTap != nil else { return false }
        sendBeat()
        return true
    }

    override func mouseDown(with event: NSEvent) {
        guard event.type == .leftMouseDown, !mouseHeld, let panel = window as? EchoPanel,
              panel.acceptsInput, EchoArt.silhouette.contains(convert(event.locationInWindow, from: nil)),
              panel.makeFirstResponder(self) else { return }
        mouseHeld = true
        needsDisplay = true
        onCapture?(true)
        sendBeat()
    }

    override func mouseUp(with event: NSEvent) {
        guard mouseHeld else { return }
        mouseHeld = false
        needsDisplay = true
        onCapture?(false)
    }

    override func cancelOperation(_ sender: Any?) { pad?.onClose?() }
    #if compiler(>=6.2)
    @available(macOS 26.0, *)
    override func mouseCancelled(with event: NSEvent) { lostCapture() }
    #endif

    func lostCapture() {
        guard mouseHeld else { return }
        clearPress()
        pad?.onClose?()
    }

    func pressSpace() {
        guard !spaceDown else { return }
        spaceDown = true
        needsDisplay = true
        sendBeat()
    }

    func releaseSpace() {
        spaceDown = false
        needsDisplay = true
    }

    func clearPress() {
        releaseSpace()
        if mouseHeld { onCapture?(false) }
        mouseHeld = false
    }

    override func resignFirstResponder() -> Bool {
        releaseSpace()
        return super.resignFirstResponder()
    }

    override func keyDown(with event: NSEvent) {
        // Space is consumed by the panel. Preserve system shortcuts and
        // navigation, but let a local input method announce composition.
        if event.keyCode == 49 { nextResponder?.keyDown(with: event) }
        else if event.modifierFlags.intersection([.command, .control, .function]).isEmpty,
                let scalar = event.characters?.unicodeScalars.first,
                !CharacterSet.controlCharacters.contains(scalar) {
            interpretKeyEvents([event])
        } else { super.keyDown(with: event) }
    }

    // This non-editable control has no document or selection. Discard all
    // supplied text; starting composition immediately returns the keyboard.
    func setMarkedText(_ string: Any, selectedRange: NSRange, replacementRange: NSRange) { pad?.onClose?() }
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
        guard let pad else { return }
        pad.colors.drawDrum(pressed: mouseHeld || spaceDown || isHighlighted,
                            hovered: hot, state: pad.state)
    }
}
