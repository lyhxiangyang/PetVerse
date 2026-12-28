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
    func activatePet()
}

final class PetView: NSView {
    weak var input: PetInput?
    var onDraw: (() -> Void)?
    private(set) var sprite: Sprite?
    private(set) var facingLeft = false
    var awaitingHighFive = false {
        didSet {
            guard oldValue != awaitingHighFive else { return }
            setAccessibilityValue(awaitingHighFive ? "举爪等你击掌" : nil)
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
        setAccessibilityHelp("坐着或趴下时，在身旁晃动鼠标会伸爪轻跃。移过身体会抬头，停留片刻可能举爪。举爪时单击或按下按钮回应击掌。平时单击抚摸，双击互动，按住拖动。斜上甩出弧线，从窗口上方松手能落在窗沿。贴顶轻放挂住，贴两侧轻放会探头再爬下。右键或从菜单栏选「表演」可以击掌、洗脸、伸懒腰、打滚、扇翅膀或打星星喷嚏。")
        addTrackingArea(NSTrackingArea(rect: .zero, options: [.activeAlways, .inVisibleRect,
                                                            .mouseMoved, .mouseEnteredAndExited],
                                       owner: self, userInfo: nil))
    }

    required init?(coder: NSCoder) { fatalError() }
    override var isOpaque: Bool { false }
    override func acceptsFirstMouse(for event: NSEvent?) -> Bool { true }
    override func shouldDelayWindowOrdering(for event: NSEvent) -> Bool { true }
    override func accessibilityPerformPress() -> Bool {
        input?.activatePet()
        return true
    }

    func display(sprite: Sprite, left: Bool) {
        guard sprite !== self.sprite || left != facingLeft else { return }
        self.sprite = sprite
        facingLeft = left
        needsDisplay = true
    }

    override func draw(_ dirtyRect: NSRect) {
        guard let context = NSGraphicsContext.current?.cgContext else { return }
        context.clear(bounds)
        guard let sprite else { return }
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
    }

    override func hitTest(_ point: NSPoint) -> NSView? {
        let local = convert(point, from: superview)
        return containsBody(local) ? self : nil
    }

    func containsBody(_ local: CGPoint) -> Bool {
        sprite?.contains(local, in: bounds, left: facingLeft) == true
    }

    private func track(_ event: NSEvent) {
        guard let window else { return }
        input?.petMouse(event, at: window.convertPoint(toScreen: event.locationInWindow))
    }

    // Entering the rectangular tracking area can be caused by the pet walking
    // under a stationary pointer. Only mouse movement can initiate a greeting.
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
