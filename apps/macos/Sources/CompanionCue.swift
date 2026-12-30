import AppKit

extension CharacterPack {
    /// Resolve every possible base tile from the same bytes Rust accepted.
    /// An unavailable anchor disables just the two optional body invitations.
    static func baseCells(in data: Data, layout: PvPackInfo) -> Set<UInt32> {
        typealias Object = [String: Any]
        guard let manifest = try? JSONSerialization.jsonObject(with: data) as? Object,
              let events = manifest["events"] as? Object, let id = events["pose.base"] as? String,
              let clips = manifest["actions"] as? [Object], let base = clips.first(where: { $0["id"] as? String == id }),
              let frames = base["frames"] as? [UInt32], !frames.isEmpty else { return [] }
        let map = manifest["cellMap"] as? [UInt32]
        if manifest["cellMap"] != nil && map?.count != Int(layout.logical_count) { return [] }
        var cells = Set<UInt32>()
        for tile in frames {
            guard tile < layout.logical_count else { return [] }
            let physical = map?[Int(tile)] ?? tile
            guard physical < layout.physical_count else { return [] }
            cells.insert(physical)
        }
        return cells
    }
}

extension Sprite {
    func supportsCue(size: CGFloat, left: Bool) -> Bool {
        let scale = CGFloat(side) / size
        let point = CompanionCue.center(size: size, left: left)
        let x = point.x * scale, y = (size - point.y) * scale
        let radius = CompanionCue.radius * scale
        for row in Int(y-radius)...Int(y+radius) {
            for col in Int(x-radius)...Int(x+radius) {
                if hypot(CGFloat(col)+0.5-x, CGFloat(row)+0.5-y) <= radius ||
                    (abs(col-Int(x)) <= 1 && abs(row-Int(y)) <= 1) {
                    if alpha(column: left ? side-1-col : col, row: row) < 8 { return false }
                }
            }
        }
        return true
    }
}

/// Ink on the existing non-key body, with no window, responder, tracking
/// area or accessibility element of its own. The sprite remains the hit mask.
enum CompanionCue: Equatable {
    case bubble(UInt32), invitation(UInt32), listen(UInt32)

    static let radius: CGFloat = 10

    static func center(size: CGFloat, left: Bool) -> CGPoint {
        CGPoint(x: size * (left ? 0.45 : 0.55), y: size * (1 - 0.72))
    }

    static func contains(_ point: CGPoint, size: CGFloat, left: Bool) -> Bool {
        let p = center(size: size, left: left)
        return hypot(point.x-p.x, point.y-p.y) <= radius
    }

    func draw(in context: CGContext, size: CGFloat, left: Bool) {
        context.saveGState()
        defer { context.restoreGState() }
        let center = Self.center(size: size, left: left)
        context.translateBy(x: center.x, y: center.y)
        context.setBlendMode(.sourceAtop)
        context.setLineCap(.round)
        let dark = NSColor(hex: 0x392F55).cgColor
        let light = NSColor(hex: 0xFFFDEB).cgColor
        let gold = NSColor(hex: 0xFFB931).cgColor

        func arc(_ radius: CGFloat, _ color: CGColor, _ width: CGFloat,
                 from: CGFloat = 0, to: CGFloat = 2 * .pi) {
            context.setStrokeColor(color)
            context.setLineWidth(width)
            context.addArc(center: .zero, radius: radius, startAngle: from, endAngle: to, clockwise: false)
            context.strokePath()
        }
        func dot(_ x: CGFloat, _ y: CGFloat, _ radius: CGFloat, _ fill: CGColor) {
            context.setFillColor(fill)
            context.fillEllipse(in: CGRect(x: x-radius, y: y-radius, width: 2*radius, height: 2*radius))
        }
        switch self {
        case .bubble(let elapsed):
            let t = min(1, CGFloat(elapsed)/360)
            let r = 3.2 + (1 - (1-t)*(1-t)) * 4.35
            let end = 3.8 + t * (2 * .pi + 0.6 - 3.8)
            context.translateBy(x: 0, y: -2.8 * (1-t) + 0.27 * sin(CGFloat(elapsed)/310))
            dot(0, 0, r, NSColor(hex: 0x99EFFF, alpha: 0.21).cgColor)
            arc(r, dark, 2.4, from: 0.6, to: end)
            arc(r, NSColor(hex: 0x8BFAFF).cgColor, 1.2, from: 0.6, to: end)
            if t > 0.7 { arc(r, NSColor(hex: 0xE8BCFF).cgColor, 1.35, from: 3.83, to: 5.5) }
            arc(0.62*r, CGColor(gray: 1, alpha: 1), 1.55, from: 1.79, to: 2.48)
            dot(0.46*r, -0.43*r, 0.82, light)
        case .invitation(let elapsed):
            context.setAlpha(min(1, CGFloat(4500-elapsed)/320 + 0.18))
            for i in 0..<3 {
                let x = CGFloat(i-1)*5.75
                let rise = max(0, sin(CGFloat(elapsed)/185 - CGFloat(i)*1.93))
                let y = rise * 2.1 - 0.7
                let r = 2.52 + 0.43*rise
                dot(x, y, r, dark)
                dot(x, y, r-0.83, rise > 0.65 ? light : gold)
                dot(x-0.45, y+0.55, 0.69, light)
            }
        case .listen(let count):
            arc(7.86, dark, 2.72)
            arc(7.86, light, 1.32)
            for i in 0..<3 {
                let x = CGFloat(i-1)*4.6
                dot(x, 0, 2.21, dark)
                dot(x, 0, 1.64, light)
                if i < count { dot(x, 0, 1.41, gold) }
                else { dot(x, 0, 1.03, dark) }
            }
        }
    }
}
