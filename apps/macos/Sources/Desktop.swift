import AppKit

/// All display coordinates use logical points. Only the drawing cache uses pixels.
/// Flipping around one shared line preserves negative origins and vertical seams.
struct Desktop {
    struct Display {
        let id: UInt32
        let frame: CGRect
        let usable: CGRect
        // An ordered-out fixture may cross virtual displays without the
        // WindowServer changing its backing. Live panels own their scale.
        var fixtureScale: CGFloat? = nil
    }

    let top: CGFloat
    let displays: [Display]

    @MainActor static func current() -> Desktop {
        let screens = NSScreen.screens
        let top = screens.first?.frame.maxY ?? 0
        return Desktop(top: top, displays: screens.compactMap { screen in
            let id = (screen.deviceDescription[NSDeviceDescriptionKey("NSScreenNumber")] as? NSNumber)?.uint32Value
            guard let id, screen.visibleFrame.width >= 104, screen.visibleFrame.height >= 104 else { return nil }
            return Display(id: id, frame: screen.frame, usable: screen.visibleFrame)
        })
    }

    func flip(_ point: CGPoint) -> CGPoint { CGPoint(x: point.x, y: top - point.y) }

    func flip(_ rect: CGRect) -> CGRect {
        CGRect(x: rect.minX, y: top - rect.maxY, width: rect.width, height: rect.height)
    }

    /// Native full-screen Spaces already exclude the pet panel. Compare all
    /// four edges here so a window spanning screens cannot pass as borderless.
    func covered(_ display: Display, windows: (CGRect) -> [PvWindow]) -> Bool {
        func matches(_ a: CGRect, _ b: CGRect) -> Bool {
            abs(a.minX - b.minX) <= 1 && abs(a.maxX - b.maxX) <= 1 &&
                abs(a.minY - b.minY) <= 1 && abs(a.maxY - b.maxY) <= 1
        }
        let area = flip(display.frame), usable = flip(display.usable)
        // Auto-hiding both bars can make the two rectangles indistinguishable.
        guard !matches(area, usable) else { return false }
        for window in windows(area) {
            let rect = CGRect(x: window.left, y: window.top, width: window.right - window.left,
                              height: window.bottom - window.top)
            guard !rect.intersection(area).isEmpty else { continue }
            if matches(rect, usable) { return false }
            if matches(rect, area) { return true }
            // Skip only a small, wholly local overlay. Stop at the first
            // working window instead of hiding behind a background player.
            guard area.contains(rect), rect.width <= min(420, area.width / 3),
                  rect.height <= min(300, area.height / 3) else { return false }
        }
        return false
    }

    func display(at point: CGPoint, preferred id: UInt32? = nil) -> Display? {
        displays.first { $0.frame.contains(point) }
            ?? displays.first { $0.id == id }
            ?? displays.first
    }

    /// Use the foot as anchor. At an irregular seam the pointer can enter the
    /// next display before the foot finds a usable point on it.
    func target(for rect: CGRect, cursor: CGPoint, current: UInt32?) -> Display? {
        let foot = CGPoint(x: rect.midX, y: rect.maxY - 0.5)
        return displays.first { $0.frame.contains(flip(foot)) }
            ?? display(at: flip(cursor), preferred: current)
    }

    static func clipped(_ rect: CGRect, to area: CGRect) -> CGRect {
        CGRect(x: max(area.minX, min(area.maxX - rect.width, rect.minX)),
               y: max(area.minY, min(area.maxY - rect.height, rect.minY)),
               width: rect.width, height: rect.height)
    }

    static func playPanel(pet: CGRect, in area: CGRect) -> CGRect? {
        let size = CGSize(width: min(306, floor(area.width)), height: 208)
        guard size.width >= 248, area.height >= size.height,
              area.insetBy(dx: -0.5, dy: -0.5).contains(pet) else { return nil }
        let rect = Desktop.bubble(size: size, pet: pet, in: area).rect
        if area.contains(rect) && !rect.intersects(pet) { return rect }
        // On a compact display the ornamental six-point margin is optional.
        let tight = Desktop.clipped(rect, to: area)
        if area.contains(tight) && !tight.intersects(pet) { return tight }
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

    struct BubblePlacement {
        let rect: CGRect
        let tailX: CGFloat
        let above: Bool
    }

    static func bubble(size: CGSize, pet: CGRect, in usable: CGRect) -> BubblePlacement {
        let area = usable.insetBy(dx: 6, dy: 6)
        let spaceAbove = area.maxY - pet.maxY
        let spaceBelow = pet.minY - area.minY
        let above = spaceAbove >= size.height || spaceAbove >= spaceBelow
        let proposed = CGRect(x: (pet.midX - size.width / 2).rounded(),
                              y: above ? pet.maxY : pet.minY - size.height,
                              width: size.width, height: size.height)
        let frame = clipped(proposed, to: area)
        return BubblePlacement(rect: frame, tailX: max(40, min(size.width - 40, pet.midX - frame.minX)),
                               above: above)
    }
}
