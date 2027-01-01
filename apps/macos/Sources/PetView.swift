import AppKit

/// Fully clear backing pixels are also clear to the WindowServer. Never add a
/// background, shadow, full-size tracking overlay or a hit-catching decoration.
final class PetPanel: NSPanel {
    override var canBecomeKey: Bool { false }
    override var canBecomeMain: Bool { false }

    // A non-key panel can discard mouseMoved before it reaches its responder.
    // This panel has a single content view, and never forwards through a hole.
    override func sendEvent(_ event: NSEvent) {
        if event.type == .mouseMoved, let pet = contentView as? PetView {
            pet.mouseMoved(with: event)
        } else {
            super.sendEvent(event)
        }
    }

    init(view: NSView, passive: Bool = false) {
        super.init(contentRect: view.bounds, styleMask: [.borderless, .nonactivatingPanel],
                   backing: .buffered, defer: false)
        isReleasedWhenClosed = false
        isRestorable = false
        isOpaque = false
        backgroundColor = .clear
        hasShadow = false
        isMovable = false
        isFloatingPanel = true
        hidesOnDeactivate = false
        becomesKeyOnlyIfNeeded = true
        if view is PetView { acceptsMouseMovedEvents = true }
        // Setting this property even to false overrides automatic per-pixel
        // WindowServer hit testing on some systems. Leave the pet at default.
        if passive { ignoresMouseEvents = true }
        level = .floating
        animationBehavior = .none
        collectionBehavior = [.canJoinAllSpaces, .fullScreenNone, .transient, .ignoresCycle]
        contentView = view
    }
}

@MainActor
protocol PetInput: AnyObject {
    func petMouse(_ event: NSEvent, at screenPoint: CGPoint)
    func cancelGesture()
    func showContextMenu(_ event: NSEvent)
    func activatePet() -> Bool
}

final class PetView: NSView {
    weak var input: PetInput?
    var onDraw: (() -> Void)?
    // Never toggle ignoresMouseEvents back to false on a transparent pet.
    // orderOut removes the native hit surface. Reject in-flight events,
    // accessibility actions and cached draws until a new pose is verified.
    var withdrawn = false {
        didSet {
            guard withdrawn != oldValue else { return }
            setAccessibilityElement(!withdrawn)
            needsDisplay = true
        }
    }
    private(set) var sprite: Sprite?
    private(set) var displayed = PvFrameEx()
    var tile: UInt32 { displayed.tile }
    var offerHint = ""
    private(set) var facingLeft = false
    private(set) var paintedCue: CompanionCue?
    var cue: CompanionCue? {
        didSet {
            if cue != oldValue { paintedCue = nil; needsDisplay = true }
        }
    }
    var activity: String? {
        didSet {
            if oldValue != activity && !awaitingHighFive { setAccessibilityValue(activity) }
        }
    }
    private(set) var awaitingHighFive = false {
        didSet {
            guard oldValue != awaitingHighFive else { return }
            setAccessibilityValue(awaitingHighFive ? offerHint : activity)
        }
    }
    var pressed = false {
        didSet { if pressed != oldValue { needsDisplay = true } }
    }

    init() {
        super.init(frame: CGRect(x: 0, y: 0, width: 96, height: 96))
        wantsLayer = false
        setAccessibilityElement(true)
        setAccessibilityRole(.button)
        // activeAlways 不能与 cursorUpdate 组合。非激活时使用本地进入、移动和离开事件。
        addTrackingArea(NSTrackingArea(rect: .zero, options: [.activeAlways, .inVisibleRect,
                                                            .mouseMoved, .mouseEnteredAndExited],
                                       owner: self, userInfo: nil))
        addTrackingArea(NSTrackingArea(rect: .zero, options: [.activeInActiveApp, .inVisibleRect, .cursorUpdate],
                                       owner: self, userInfo: nil))
    }

    required init?(coder: NSCoder) { fatalError() }
    override var isOpaque: Bool { false }
    override func acceptsFirstMouse(for event: NSEvent?) -> Bool { true }
    override func shouldDelayWindowOrdering(for event: NSEvent) -> Bool { true }
    override func accessibilityPerformPress() -> Bool {
        !withdrawn && (input?.activatePet() ?? false)
    }

    func display(sprite: Sprite, frame: PvFrameEx) {
        // Keys, zones and available gestures can change on identical art.
        displayed = frame
        awaitingHighFive = frame.awaitingHighFive
        let left = frame.facing_left != 0
        guard sprite !== self.sprite || left != facingLeft else { return }
        self.sprite = sprite
        facingLeft = left
        paintedCue = nil
        needsDisplay = true
    }

    override func draw(_ dirtyRect: NSRect) {
        guard let context = NSGraphicsContext.current?.cgContext else { return }
        context.clear(bounds)
        guard !withdrawn, let sprite else { return }
        context.saveGState()
        if facingLeft {
            context.translateBy(x: bounds.width, y: 0)
            context.scaleBy(x: -1, y: 1)
        }
        context.interpolationQuality = .none
        context.draw(sprite.image, in: bounds)
        onDraw?()
        if pressed {
            // Flash only the fur, preserving the exact alpha and the core mood.
            context.setBlendMode(.sourceAtop)
            context.setFillColor(NSColor(srgbRed: 1, green: 0.91, blue: 0.78, alpha: 0.18).cgColor)
            context.fill(bounds)
        }
        context.restoreGState()
        // Draw in screen order even on a mirrored sprite. Source-atop
        // preserves the original alpha, including every transparent hole.
        cue?.draw(in: context, size: bounds.width, left: facingLeft)
        paintedCue = cue
    }

    override func hitTest(_ point: NSPoint) -> NSView? {
        let local = convert(point, from: superview)
        return containsBody(local) ? self : nil
    }

    func containsBody(_ local: CGPoint) -> Bool {
        !withdrawn && sprite?.contains(local, in: bounds, left: facingLeft) == true
    }

    /// Convert the AppKit origin only. Rust unmirrors the displayed press.
    func touch(at local: CGPoint, engine: Engine) -> TouchTicket? {
        guard containsBody(local) else { return nil }
        let (u, v) = normalized(local)
        return engine.probe(displayed, u: u, v: v)
    }

    func normalized(_ local: CGPoint) -> (Double, Double) {
        let u = (local.x - bounds.minX) / bounds.width
        let v = min(CGFloat(1).nextDown, (bounds.maxY - local.y) / bounds.height)
        return (u, v)
    }

    private func track(_ event: NSEvent) {
        guard !withdrawn, let window else { return }
        input?.petMouse(event, at: window.convertPoint(toScreen: event.locationInWindow))
    }

    // Entering the rectangular tracking area can be caused by the pet walking
    // under a stationary pointer. Only mouse movement can initiate a greeting.
    override func mouseEntered(with event: NSEvent) { track(event) }
    override func cursorUpdate(with event: NSEvent) { track(event) }
    override func mouseMoved(with event: NSEvent) { track(event) }
    override func mouseExited(with event: NSEvent) { track(event) }
    override func mouseDown(with event: NSEvent) {
        if event.modifierFlags.contains(.control) {
            input?.showContextMenu(event)
        } else {
            track(event)
        }
    }
    override func mouseDragged(with event: NSEvent) { track(event) }
    override func mouseUp(with event: NSEvent) { track(event) }
    override func rightMouseDown(with event: NSEvent) { input?.showContextMenu(event) }
    override func cancelOperation(_ sender: Any?) { input?.cancelGesture() }
    #if compiler(>=6.2)
    @available(macOS 26.0, *)
    override func mouseCancelled(with event: NSEvent) { input?.cancelGesture() }
    #endif
}
