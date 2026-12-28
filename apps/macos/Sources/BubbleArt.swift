import AppKit

extension NSBezierPath {
    func start(_ x: CGFloat, _ y: CGFloat) { move(to: CGPoint(x: x, y: y)) }
    func to(_ x: CGFloat, _ y: CGFloat) { line(to: CGPoint(x: x, y: y)) }
    func bend(_ x1: CGFloat, _ y1: CGFloat, _ x2: CGFloat, _ y2: CGFloat, _ x: CGFloat, _ y: CGFloat) {
        curve(to: CGPoint(x: x, y: y), controlPoint1: CGPoint(x: x1, y: y1), controlPoint2: CGPoint(x: x2, y: y2))
    }

    static func polygon(_ points: [(CGFloat, CGFloat)]) -> NSBezierPath {
        let path = NSBezierPath()
        guard let first = points.first else { return path }
        path.start(first.0, first.1)
        for (x, y) in points.dropFirst() { path.to(x, y) }
        path.close()
        path.lineJoinStyle = .round
        return path
    }

    func wash(_ top: NSColor, _ bottom: NSColor) {
        NSGradient(starting: top, ending: bottom)?.draw(in: self, angle: 90)
    }

    func pen(_ color: NSColor, _ width: CGFloat, dash: [CGFloat] = []) {
        lineJoinStyle = .round
        lineCapStyle = .round
        setLineDash(dash, count: dash.count, phase: 0)
        outline(color, width: width)
    }
}

/// Artwork uses a 420-point drawing space. The tail is fused with the body
/// before applying the edge and shadow, leaving the ornaments upright.
struct BubbleArt {
    let style: BubbleStyle
    let above: Bool
    let tip: CGFloat
    var ink: BubbleStyle.Colors { style.colors }
    let contrast: Bool

    func silhouette() -> NSBezierPath {
        let body = NSBezierPath()
        switch style {
        case .cloud:
            body.start(48, 67)
            body.bend(38, 36, 83, 11, 113, 28)
            body.bend(127, 6, 165, 4, 186, 16)
            body.bend(210, 1, 261, 3, 278, 23)
            body.bend(306, 4, 351, 14, 358, 41)
            body.bend(387, 38, 405, 66, 394, 86)
            body.bend(419, 94, 424, 133, 404, 150)
            body.bend(420, 182, 399, 205, 374, 201)
            body.bend(362, 226, 310, 231, 287, 213)
            body.bend(250, 231, 193, 222, 181, 216)
            body.bend(159, 228, 121, 228, 104, 214)
            body.bend(80, 231, 45, 216, 44, 198)
            body.bend(15, 206, 0, 170, 16, 148)
            body.bend(-5, 124, 8, 75, 48, 67)
        case .ears:
            body.start(38, 67)
            body.bend(27, 31, 25, -1, 47, 5)
            body.bend(73, 10, 94, 22, 111, 32)
            body.bend(174, 19, 249, 20, 307, 32)
            body.bend(329, 20, 349, 9, 372, 5)
            body.bend(395, 0, 392, 31, 382, 67)
            body.bend(410, 89, 415, 132, 401, 173)
            body.bend(392, 201, 369, 220, 327, 220)
            body.to(93, 220)
            body.bend(48, 220, 29, 203, 19, 173)
            body.bend(4, 129, 12, 95, 38, 67)
        case .night:
            body.start(51, 34)
            body.to(103, 34)
            body.bend(138, -5, 280, -5, 317, 34)
            body.to(369, 34)
            body.bend(396, 34, 409, 51, 409, 78)
            body.to(409, 177)
            body.bend(409, 205, 391, 220, 366, 220)
            body.to(54, 220)
            body.bend(29, 220, 11, 204, 11, 177)
            body.to(11, 78)
            body.bend(11, 51, 24, 34, 51, 34)
        case .note:
            body.append(.polygon([(19, 26), (409, 16), (405, 188), (371, 218), (15, 224)]))
        case .burst:
            body.append(.polygon([(13, 48), (64, 53), (58, 17), (117, 32), (151, 7), (180, 27),
                                  (222, 5), (249, 25), (296, 9), (319, 32), (366, 17), (358, 48),
                                  (407, 38), (389, 79), (415, 94), (392, 120), (415, 143), (388, 157),
                                  (403, 193), (371, 188), (377, 219), (329, 207), (304, 224), (264, 207),
                                  (229, 222), (196, 211), (155, 224), (120, 208), (88, 223), (78, 207),
                                  (37, 218), (44, 189), (10, 197), (27, 159), (5, 140), (27, 115),
                                  (5, 92), (35, 84)]))
        case .mist:
            body.start(16, 102)
            body.bend(19, 41, 59, 12, 125, 17)
            body.bend(225, 24, 245, -4, 324, 17)
            body.bend(390, 34, 410, 70, 407, 139)
            body.bend(404, 202, 367, 222, 296, 221)
            body.bend(218, 219, 166, 231, 80, 218)
            body.bend(21, 210, 5, 172, 16, 102)
        }
        body.close()
        let x = min(342, max(78, tip))
        let y: CGFloat = above ? 250 : -22
        let base: CGFloat = above ? 193 : 62
        let tail = NSBezierPath()
        // A pet against the screen edge still owns the tip. Bring the root
        // inside the ear or lightning bolt without rotating the drawing.
        if !above, style == .ears || style == .burst, tip < 140 || tip > 280 {
            func side(_ u: CGFloat) -> CGFloat { tip < 140 ? u : 420-u }
            let apex = side(tip)
            tail.start(side(126), 48)
            if style == .ears {
                tail.bend(side(122), 19, side(apex + 15), 2, tip, y)
                tail.bend(side(apex + 34), y, side(167), 8, side(176), 48)
            } else {
                tail.to(tip, y)
                tail.to(side(194), 48)
            }
            tail.close()
            return NSBezierPath(cgPath: body.cgPath.union(tail.cgPath))
        }
        tail.start(x - 32, base)
        switch style {
        case .cloud, .mist, .ears:
            let s: CGFloat = above ? -1 : 1
            let skew: CGFloat = style == .cloud ? 9 : 0
            tail.bend(x - 19 + skew, y + 22*s, tip - 6, y, tip, y)
            tail.bend(tip + 6, y, x + 30 + skew, y + 32*s, x + 36, base)
        case .night, .burst, .note:
            tail.to(tip, y)
            tail.to(x + (style == .burst ? 54 : 35), base)
        }
        tail.close()
        return NSBezierPath(cgPath: body.cgPath.union(tail.cgPath))
    }

    func draw() {
        let body = silhouette()
        if style == .note {
            let leaf = NSBezierPath.polygon([(31, 12), (396, 29), (407, 225), (10, 208)])
            leaf.wash(NSColor(hex: 0xFFE7BE), NSColor(hex: 0xF1C88F))
            leaf.pen(ink.edge, 1.5)
        }
        let depth: CGFloat = style == .burst ? 3 : 2
        NSGraphicsContext.saveGraphicsState()
        let shadow = NSAffineTransform()
        shadow.translateX(by: 0, yBy: depth)
        shadow.concat()
        body.paint(ink.edge)
        body.pen(style == .night ? ink.bottom : ink.edge, style == .burst ? 3 : 1.5)
        NSGraphicsContext.restoreGraphicsState()
        body.wash(ink.top, ink.bottom)
        let edge = contrast && style != .night ? ink.text : ink.edge
        body.pen(edge, style == .burst ? 3.5 : (style == .note ? 1.5 : 2.25))
        if [.night, .ears, .mist].contains(style) {
            NSGraphicsContext.saveGraphicsState()
            body.addClip()
            if style == .mist || style == .ears { body.pen(.white.withAlphaComponent(0.83), 10) }
            body.pen(ink.edge.withAlphaComponent(style == .night ? 0.8 : 0.65), 16,
                     dash: style == .ears ? [2.7, 5.2] : [])
            body.pen(style == .mist ? ink.top : ink.bottom, 13)
            NSGraphicsContext.restoreGraphicsState()
            body.pen(edge, 1.7)
        }
        decorate()
    }
}
