import AppKit

/// A card is a single control. The illustration, label and check have the same hit target.
final class AdoptionButton: NSButton {
    enum Kind { case portrait(AdoptionPortrait), confirm, dismiss }
    let kind: Kind
    var compact = false
    var selection: Builtin? { didSet { needsDisplay = true } }
    private var hover: NSTrackingArea?
    private var hot = false { didSet { needsDisplay = true } }
    var chosen: Bool {
        if case .portrait(let p) = kind { return selection == p.role }
        return false
    }
    var caption: String {
        guard case .portrait(let p) = kind else { return "" }
        if p.role == .starmoon { return compact ? "窗边探头" : "展翅滑翔，窗边探头" }
        return compact ? "撑伞滑翔" : "撑伞滑翔，踩小水花"
    }
    override var isFlipped: Bool { true }
    override var acceptsFirstResponder: Bool { isEnabled }
    override func acceptsFirstMouse(for event: NSEvent?) -> Bool { true }

    init(_ kind: Kind) {
        self.kind = kind
        super.init(frame: .zero)
        isBordered = false
        setButtonType(.momentaryChange)
        focusRingType = .exterior
        switch kind {
        case .portrait(let p): title = p.name
        case .dismiss: title = "暂不领养，退出 PetVerse"
        case .confirm: title = "确认领养"
        }
        setAccessibilityLabel(title)
    }

    required init?(coder: NSCoder) { fatalError() }

    override func updateTrackingAreas() {
        super.updateTrackingAreas()
        if let hover { removeTrackingArea(hover) }
        let area = NSTrackingArea(rect: .zero, options: [.inVisibleRect, .mouseEnteredAndExited, .activeAlways],
                                  owner: self, userInfo: nil)
        addTrackingArea(area)
        hover = area
    }
    override func mouseEntered(with event: NSEvent) { hot = true }
    override func mouseExited(with event: NSEvent) { hot = false }
    override var focusRingMaskBounds: NSRect { bounds }
    override func drawFocusRingMask() { NSBezierPath.rounded(bounds.insetBy(dx: 1, dy: 1), 17).fill() }

    private func accent(_ role: Builtin?) -> NSColor {
        role == .qingya ? NSColor.pair(0x11695F, 0x84DDD0) : NSColor.pair(0x6545AB, 0xC0B1FF)
    }

    private func centered(_ text: String, at y: CGFloat, size: CGFloat, ink: NSColor,
                          weight: NSFont.Weight, paw: Bool = false) {
        let attrs: [NSAttributedString.Key: Any] = [.font: Ink.roundedFont(size, weight), .foregroundColor: ink]
        let dimensions = (text as NSString).size(withAttributes: attrs)
        let x = (bounds.midX - dimensions.width / 2 + (paw ? 13 : 0)).rounded()
        if paw {
            Ink.symbol("pawprint.fill", size: 16, in: CGRect(x: x-27, y: y-10, width: 20, height: 20), color: ink)
        }
        (text as NSString).draw(at: CGPoint(x: x, y: (y - dimensions.height / 2).rounded()), withAttributes: attrs)
    }

    override func draw(_ dirtyRect: NSRect) {
        let contrast = NSWorkspace.shared.accessibilityDisplayShouldIncreaseContrast
        switch kind {
        case .dismiss:
            let path = NSBezierPath(ovalIn: bounds.insetBy(dx: 1, dy: 1))
            path.paint(Ink.primary.withAlphaComponent(hot || isHighlighted ? 0.16 : 0.06))
            if contrast { path.pen(Ink.secondary, 1.5) }
            Ink.symbol("xmark", size: isHighlighted ? 10 : 12, weight: .bold, in: bounds, color: Ink.secondary)
        case .confirm:
            let tint = accent(selection)
            let face = NSBezierPath.rounded(bounds.insetBy(dx: 0, dy: 2), 15)
            let base = isEnabled ? tint : NSColor.pair(0xE9E3E7, 0x484257)
            face.paint(base)
            if isEnabled && (hot || isHighlighted) {
                face.paint(NSColor.black.withAlphaComponent(isHighlighted ? 0.18 : 0.08))
            }
            if contrast { face.pen(Ink.primary, 1.5) }
            let ink = isEnabled ? NSColor.pair(0xFFFFFF, 0x251E35) : NSColor.pair(0x71677A, 0xD6D0DB)
            centered(title, at: bounds.midY, size: 17, ink: ink, weight: .bold, paw: true)
        case .portrait(let p):
            drawPortrait(p, contrast: contrast)
        }
    }

    private func drawPortrait(_ p: AdoptionPortrait, contrast: Bool) {
        let night = p.role == .starmoon
        let edge = night ? NSColor.pair(0xB7A7E0, 0x8A77B7) : NSColor.pair(0x95C9BB, 0x65A29B)
        let tint = accent(p.role)
        let frame = bounds.insetBy(dx: 2, dy: 2)
        let path = NSBezierPath.rounded(frame, compact ? 17 : 21)
        let floor = bounds.height - (compact ? 57 : 67)
        let side = min(frame.width - 12, floor - (compact ? 9 : 11))
        let art = CGRect(x: bounds.midX - side/2, y: floor-side, width: side, height: side)
        NSGraphicsContext.saveGraphicsState()
        path.addClip()
        let paper = night ? NSColor.pair(0xF2EDFF, 0x3C3356) : NSColor.pair(0xE6F8F1, 0x1D403E)
        path.wash(night ? NSColor.pair(0xC9CDFD, 0x343366) : NSColor.pair(0xA2E4E4, 0x215364), paper)
        drawSky(night: night, floor: floor, paper: paper)
        Ink.oval(CGPoint(x: bounds.midX, y: floor-1), width: side * (night ? 0.85 : 0.63), height: 10,
                 color: tint.withAlphaComponent(0.14))
        Ink.photo(p.image, in: art)
        if isHighlighted { path.paint(tint.withAlphaComponent(0.08)) }
        NSGraphicsContext.restoreGraphicsState()

        let strong = chosen || hot || contrast
        path.pen(strong ? tint : edge, chosen ? 3 : (strong ? 1.8 : 1.15))
        if chosen {
            let d: CGFloat = compact ? 21 : 25
            let badge = CGRect(x: bounds.width - d - 10, y: 10, width: d, height: d)
            let circle = NSBezierPath(ovalIn: badge)
            let ink = NSColor.pair(0xFFFFFF, 0x251E35)
            circle.paint(tint)
            circle.pen(ink, 1.5)
            Ink.symbol("checkmark", size: d * 0.51, weight: .heavy, in: badge, color: ink)
        }
        let name = night ? Ink.primary : NSColor.pair(0x134D48, 0xF2FFFA)
        let muted = night ? Ink.secondary : NSColor.pair(0x305A54, 0xBDE9DA)
        centered(p.name, at: floor + (compact ? 16 : 19), size: compact ? 17 : 19, ink: name, weight: .bold)
        centered(caption, at: floor + (compact ? 37 : 44), size: compact ? 13 : 14, ink: muted, weight: .medium)
    }

    private func drawSky(night: Bool, floor: CGFloat, paper: NSColor) {
        let w = bounds.width, h = bounds.height
        let shore = NSBezierPath()
        shore.start(0, floor-18)
        shore.bend(w*0.24, floor-38, w*0.44, floor+8, w, floor-20)
        shore.to(w,h); shore.to(0,h); shore.close()
        shore.paint(paper)
        if night {
            Ornament.moon(w * 0.15, floor * 0.19, radius: compact ? 9 : 14)
            Ink.sparkle(CGPoint(x: w * 0.81, y: floor * 0.35), compact ? 4 : 7, color: .white)
            Ink.sparkle(CGPoint(x: w * 0.11, y: floor * 0.48), compact ? 3 : 5, color: .white)
            Ornament.star(w * 0.89, floor * 0.51, radius: compact ? 4 : 5.5)
        } else {
            let x = w * 0.18, y = floor * 0.17, r: CGFloat = compact ? 8 : 11
            let cloud = NSBezierPath()
            cloud.start(x-r, y+r*0.6)
            cloud.bend(x-2*r, y+r*0.6, x-2*r, y-r*0.68, x-r, y-r*0.58)
            cloud.bend(x-r*0.8, y-r*1.65, x+r*0.65, y-r*1.65, x+r*0.84, y-r*0.46)
            cloud.bend(x+r*1.95, y-r*0.64, x+r*1.9, y+r*0.6, x+r, y+r*0.6)
            cloud.close()
            cloud.paint(NSColor.white.withAlphaComponent(0.88))
            let rain = NSBezierPath()
            for (u, v): (CGFloat, CGFloat) in [(0.12, 0.31), (0.21, 0.35), (0.82, 0.41), (0.89, 0.32)] {
                rain.start(w*u, floor*v)
                rain.to(w*u-3, floor*v+r*0.54)
            }
            rain.pen(NSColor.pair(0x5AB3BA, 0x79D4D3), 2.4)
            NSBezierPath(ovalIn: CGRect(x: w*0.21, y: floor-8, width: w*0.58, height: 13))
                .pen(NSColor.pair(0x8BCDC4, 0x508F89), 1.3)
        }
    }
}
