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
    private(set) var tile: UInt32 = 0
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
        setAccessibilityHelp("小手出现时，点头耳可抚摸，点鼻脸会打星星喷嚏，点翅膀会扑翅，点爪子会轻拨。正坐或抬头时，点肚子会打滚。趴下时下巴底下是前爪。坐着或趴下时在身旁来回晃动鼠标，近处伸爪轻拨，低处拉远会追跑，往斜上挑会伏低甩尾再远扑。落稳后换个方向接着逗。朝窗外扑空时会展翼滑到下层窗沿或底边。悬停片刻可能举爪，此时单击或按下按钮回应击掌。双击互动，按住拖动，斜上甩出后会滑翔，遇到侧边会抓墙爬下。窗沿能接住我，贴顶轻放能挂住，贴两侧轻放会探头再爬下。右键或从菜单栏选「表演」可以点播动作。")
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
        input?.activatePet()
        return true
    }

    func display(sprite: Sprite, tile: UInt32, left: Bool) {
        self.tile = tile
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

    /// 按下时锁定正在显示的逻辑帧。AppKit 原点在左下，左右镜像只在共享函数内做一次。
    func touch(at local: CGPoint) -> PetEvent? {
        guard containsBody(local) else { return nil }
        let u = (local.x - bounds.minX) / bounds.width
        let v = min(CGFloat(1).nextDown, (bounds.maxY - local.y) / bounds.height)
        return PetEvent(rawValue: pv_touch_event(tile, facingLeft ? 1 : 0, u, v))
    }

    private func track(_ event: NSEvent) {
        guard let window else { return }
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
