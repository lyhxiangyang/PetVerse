import AppKit

/// Drawn in its own passive, non-key panel. The pet bitmap, alpha mask and
/// responder chain are deliberately untouched. AppKit coordinates point up.
final class ChainHint: NSView {
    private(set) var centerPoint = CGPoint.zero
    private(set) var mark: UInt32 = 0
    private(set) var drawn = false

    init() {
        super.init(frame: CGRect(x: 0, y: 0, width: 96, height: 96))
        setAccessibilityElement(false)
    }

    required init?(coder: NSCoder) { fatalError() }
    override func hitTest(_ point: NSPoint) -> NSView? { nil }
    override var acceptsFirstResponder: Bool { false }

    func configure(center: CGPoint, mark: UInt32) {
        centerPoint = center
        self.mark = mark
        drawn = false
        needsDisplay = true
    }

    override func draw(_ dirtyRect: NSRect) {
        guard let context = NSGraphicsContext.current?.cgContext else { return }
        context.clear(bounds)
        context.saveGState()
        defer { context.restoreGState() }
        context.translateBy(x: centerPoint.x, y: centerPoint.y)
        context.clip(to: CGRect(x: -10, y: -10, width: 20, height: 20))
        context.setLineCap(.round)
        context.setLineJoin(.round)
        let ink = NSColor(hex: 0x422D54).cgColor
        let white = NSColor(hex: 0xFFFEF4).cgColor
        let sky = NSColor(hex: 0x65E7FF).cgColor
        let gold = NSColor(hex: 0xFFD451).cgColor

        func line(_ path: CGPath, _ color: CGColor, _ width: CGFloat) {
            context.addPath(path)
            context.setStrokeColor(color)
            context.setLineWidth(width)
            context.strokePath()
        }
        func inlay(_ path: CGPath, _ color: CGColor) {
            line(path, white, 3.3)
            line(path, ink, 1.8)
            context.addPath(path)
            context.setFillColor(color)
            context.fillPath()
        }
        func oval(_ x: CGFloat, _ y: CGFloat, _ w: CGFloat, _ h: CGFloat) -> CGPath {
            CGPath(ellipseIn: CGRect(x: x, y: y, width: w, height: h), transform: nil)
        }
        let glyph = CGMutablePath()
        switch mark {
        case PV_CHAIN_MARK_FEATHER:
            glyph.move(to: CGPoint(x: -4.4, y: -4))
            glyph.addCurve(to: CGPoint(x: 5.4, y: 6.1), control1: CGPoint(x: -6.7, y: 2.3),
                           control2: CGPoint(x: 0.9, y: 6.2))
            glyph.addCurve(to: CGPoint(x: 3.2, y: -0.1), control1: CGPoint(x: 5.5, y: 3.6),
                           control2: CGPoint(x: 5.1, y: 1.9))
            glyph.addLine(to: CGPoint(x: 0.4, y: -0.6))
            glyph.addLine(to: CGPoint(x: 1.8, y: -1.5))
            glyph.addQuadCurve(to: CGPoint(x: -4.4, y: -4), control: CGPoint(x: -0.4, y: -4.6))
            glyph.closeSubpath()
            inlay(glyph, NSColor(hex: 0xFFDC93).cgColor)
            let vein = CGMutablePath()
            vein.move(to: CGPoint(x: -6, y: -6))
            vein.addLine(to: CGPoint(x: 2.4, y: 3.4))
            line(vein, ink, 1.2)
        case PV_CHAIN_MARK_STAR:
            for i in 0..<10 {
                let theta = CGFloat.pi * (0.5 + CGFloat(i) / 5)
                let r: CGFloat = i.isMultiple(of: 2) ? 6.8 : 3.35
                let p = CGPoint(x: r * cos(theta), y: r * sin(theta))
                if i == 0 { glyph.move(to: p) } else { glyph.addLine(to: p) }
            }
            glyph.closeSubpath()
            inlay(glyph, gold)
            line(oval(-2.2, 0, 1.4, 1.4), white, 1.1)
        case PV_CHAIN_MARK_DROP:
            glyph.move(to: CGPoint(x: 0, y: 6.7))
            glyph.addCurve(to: CGPoint(x: 0, y: -5.9), control1: CGPoint(x: -3, y: 2),
                           control2: CGPoint(x: -8.6, y: -5.9))
            glyph.addCurve(to: CGPoint(x: 0, y: 6.7), control1: CGPoint(x: 8.6, y: -5.9),
                           control2: CGPoint(x: 3, y: 2))
            inlay(glyph, sky)
            line(oval(-2.6, -2.4, 1.5, 2.4), white, 1.1)
        case PV_CHAIN_MARK_RIPPLE:
            let wave = oval(-6.6, -4.6, 13.2, 6.8)
            line(wave, white, 4.2)
            line(wave, ink, 2.9)
            line(wave, sky, 1.5)
            inlay(oval(-1.6, 2.8, 3.2, 3.5), sky)
        case PV_CHAIN_MARK_RING:
            let ring = oval(-6, -6, 12, 12)
            line(ring, white, 4.8)
            line(ring, ink, 3.3)
            line(ring, gold, 1.6)
        default: return
        }
        drawn = true
    }
}
