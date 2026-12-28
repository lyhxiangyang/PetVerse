import AppKit

/// All display coordinates use logical points. Only the drawing cache uses pixels.
/// Flipping around one shared line preserves negative origins and vertical seams.
struct Desktop {
    struct Display {
        let id: UInt32
        let frame: CGRect
        let usable: CGRect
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

    /// Native full-screen Spaces already exclude the pet panel. Supplement that
    /// signal only for an unambiguous borderless window on this display. If both
    /// the Dock and menu bar auto-hide, a maximized window can look identical.
    func covered(_ display: Display, windows: (CGRect) -> [PvWindow]) -> Bool {
        guard display.usable != display.frame else { return false }
        let area = flip(display.frame)
        for window in windows(area) {
            let rect = CGRect(x: window.left, y: window.top, width: window.right - window.left,
                              height: window.bottom - window.top)
            if !rect.intersection(area).isEmpty { return rect == area }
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
