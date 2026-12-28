import AppKit
import QuartzCore

/// An automatic panel cannot acquire keyboard focus, even while tracking a
/// button. Only the user-requested example participates in the key loop.
final class ProactivePanel: ActionPanel {
    let manual: Bool
    override var canBecomeKey: Bool { manual }
    var onHidden: (() -> Void)?

    init(manual: Bool, view: ProactiveView) {
        self.manual = manual
        super.init(view: view, title: manual ? "主动交流示例" : "主动交流", movable: false)
        becomesKeyOnlyIfNeeded = !manual
        NotificationCenter.default.addObserver(self, selector: #selector(checkVisibility),
                                               name: NSWindow.didChangeOcclusionStateNotification, object: self)
    }

    func present() {
        display()
        if manual { makeKeyAndOrderFront(nil) }
        else { orderFrontRegardless() }
        displayIfNeeded()
        CATransaction.flush()
    }

    @objc private func checkVisibility() {
        if !isVisible || !occlusionState.contains(.visible) { onHidden?() }
    }

    override func sendEvent(_ event: NSEvent) {
        // NSButton tracks in a nested run loop. Bind both edges to this view,
        // even if the press replaces it with an answer.
        let pressed = event.type == .leftMouseDown ? contentView as? ProactiveView : nil
        pressed?.beginPress(event)
        defer { pressed?.hold(PV_PRO_PRESS, false) }
        super.sendEvent(event)
    }

    override func performKeyEquivalent(with event: NSEvent) -> Bool {
        guard manual else { return false }
        if event.type == .keyDown, event.modifierFlags.intersection([.command, .control, .option]).isEmpty,
           let button = firstResponder as? PetButton {
            if event.keyCode == 48 { // Tab, including when full keyboard access is disabled.
                let next = event.modifierFlags.contains(.shift) ? button.previousKeyView : button.nextKeyView
                if let next { return makeFirstResponder(next) }
            }
            if event.keyCode == 36 || event.keyCode == 76 {
                button.performClick(nil)
                return true
            }
        }
        return super.performKeyEquivalent(with: event)
    }
}

final class ProactiveView: NSView {
    enum Action { case yes, later, close, next }
    let line: ProactiveLine
    let manual: Bool
    let placement: Desktop.BubblePlacement
    let speech = Speech()
    let closeButton: PetButton
    private(set) var choices: [PetButton] = []
    private(set) var nextButton: PetButton?
    private let contrast: Bool
    private var focused = Set<ObjectIdentifier>()
    private var hoverLocation: CGPoint?
    private var tracking: NSTrackingArea?
    private(set) var drawn = false
    private(set) var holds: UInt32 = 0
    var onAction: ((Action) -> Void)?
    var onRead: ((UInt32) -> Void)?
    override var isFlipped: Bool { true }
    private var sx: CGFloat { bounds.width / 420 }
    private var sy: CGFloat { bounds.height / 256 }
    private var top: CGFloat { placement.above ? 0 : 26 * sy }
    var buttons: [PetButton] { choices + [nextButton, closeButton].compactMap { $0 } }

    static func layout(invitation: Bool, pet: CGRect, in area: CGRect) -> Desktop.BubblePlacement? {
        let width = floor(min(area.width - 12, 320))
        let size = CGSize(width: width, height: invitation ? 190 : 140)
        guard width >= 280, area.insetBy(dx: -0.5, dy: -0.5).contains(pet) else { return nil }
        let result = Desktop.bubble(size: size, pet: pet, in: area)
        guard area.contains(result.rect), !result.rect.intersects(pet),
              abs(result.tailX + result.rect.minX - pet.midX) <= 1 else { return nil }
        return result
    }

    init?(line: ProactiveLine, manual: Bool, pet: CGRect, in area: CGRect, contrast: Bool) {
        guard let layout = Self.layout(invitation: !line.options.isEmpty, pet: pet, in: area) else { return nil }
        self.line = line
        self.manual = manual
        self.contrast = contrast
        placement = layout
        closeButton = PetButton(manual ? "关闭示例" : "收起气泡", style: .close, frame: .zero)
        super.init(frame: CGRect(origin: .zero, size: layout.rect.size))
        let wide = bounds.width
        let invitation = !line.options.isEmpty
        let x = (348 * sx).rounded() - 24
        let y = (top + (invitation ? 32 : 24)).rounded()
        let margin = (55 * sx).rounded(.up)
        closeButton.frame = CGRect(x:x, y:y, width:24, height:24)
        closeButton.actionHandler = { [weak self] in self?.onAction?(.close) }
        if manual {
            let next = PetButton("换一句", style: .nextExample,
                                 frame: CGRect(x:x-68, y:y+1, width:60, height:22))
            next.actionHandler = { [weak self] in self?.onAction?(.next) }
            nextButton = next
            text("示例", frame: CGRect(x: wide/2-56, y:y+2, width:38, height:20),
                 size:13, weight:.semibold, color:line.style.colors.accent)
        }
        let box = CGRect(x: margin, y: y + 24, width: wide - 2*margin, height: invitation ? 56 : 58)
        speech.present(Dialogue(text: line.text, style: line.style), area: box, contrast: contrast)
        guard speech.contentFits else { return nil }
        speech.documentView?.toolTip = nil
        speech.onReaderFocus = focusHandler(speech)
        addSubview(speech)
        let w = (wide / 2 - margin - 7).rounded(.down)
        for (i, title) in line.options.enumerated() {
            guard (title as NSString).size(withAttributes: [.font: PetButton.invitationFont]).width <= w - 18 else {
                return nil
            }
            let key = PetButton(title, style:.invitation(affirmative: i == 0),
                                frame:CGRect(x:i == 0 ? margin : wide-margin-w, y:y+82, width:w, height:38))
            key.actionHandler = { [weak self] in self?.onAction?(i == 0 ? .yes : .later) }
            choices.append(key)
        }
        let keys = buttons
        for (index, button) in keys.enumerated() {
            button.highContrast = contrast
            button.skin = line.style
            button.onReaderFocus = focusHandler(button)
            if manual { button.nextKeyView = keys[(index+1) % keys.count] }
            addSubview(button)
        }
    }

    required init?(coder: NSCoder) { fatalError() }

    private func focusHandler(_ target: NSView) -> (Bool) -> Void {
        let id = ObjectIdentifier(target)
        return { [weak self] acquired in
            guard let self else { return }
            if acquired { self.focused.insert(id) } else { self.focused.remove(id) }
            self.hold(PV_PRO_FOCUS, !self.focused.isEmpty)
        }
    }

    func hold(_ flag: UInt32, _ active: Bool) {
        let next = active ? holds | flag : holds & ~flag
        if next != holds {
            holds = next
            onRead?(next)
        }
    }

    override func updateTrackingAreas() {
        super.updateTrackingAreas()
        if let tracking { removeTrackingArea(tracking) }
        var options: NSTrackingArea.Options = [.inVisibleRect, .mouseEnteredAndExited, .activeAlways]
        if holds & PV_PRO_HOVER != 0 { options.insert(.assumeInside) }
        let area = NSTrackingArea(rect: .zero, options: options, owner: self, userInfo: nil)
        addTrackingArea(area)
        tracking = area
    }

    override func mouseEntered(with event: NSEvent) {
        hoverLocation = event.locationInWindow
        hold(PV_PRO_HOVER, true)
    }

    override func mouseExited(with event: NSEvent) {
        hoverLocation = nil
        hold(PV_PRO_HOVER, false)
    }

    func beginPress(_ event: NSEvent) {
        hoverLocation = event.locationInWindow
        hold(PV_PRO_PRESS, true)
    }

    // Only events already delivered to our own panel are used. In particular,
    // don't query the global pointer after replacing the button under it.
    func inheritHover(from old: ProactiveView) {
        guard old.holds & (PV_PRO_HOVER | PV_PRO_PRESS) != 0 else { return }
        var local = old.hoverLocation
        if old.holds & PV_PRO_PRESS != 0, let window = old.window, let event = window.currentEvent,
           event.window === window && event.type == .leftMouseUp {
            local = event.locationInWindow
        }
        guard let local else { return }
        let offset = CGPoint(x: local.x + old.placement.rect.minX - placement.rect.minX,
                             y: local.y + old.placement.rect.minY - placement.rect.minY)
        if bounds.contains(offset) {
            hoverLocation = offset
            hold(PV_PRO_HOVER, true)
            updateTrackingAreas()
        }
    }

    func revoke() {
        hoverLocation = nil
        onAction = nil
        onRead = nil
        speech.onReaderFocus = nil
        for key in buttons {
            key.isEnabled = false
            key.actionHandler = nil
            key.onReaderFocus = nil
        }
        setAccessibilityHidden(true)
        isHidden = true
    }

    override func draw(_ dirtyRect: NSRect) {
        NSGraphicsContext.saveGraphicsState()
        let transform = NSAffineTransform()
        transform.translateX(by: 0, yBy: top)
        transform.scaleX(by: sx, yBy: sy)
        transform.concat()
        BubbleArt(style: line.style, above: placement.above, tip: placement.tailX / sx, contrast: contrast).draw()
        NSGraphicsContext.restoreGraphicsState()
        drawn = true
    }
}
