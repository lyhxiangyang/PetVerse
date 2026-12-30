import AppKit

/// Pearl, sky and a small brass wand. The portrait comes from the active
/// pack. The pet and both authored endings are drawn solely by PetView.
struct BlowArt {
    let dark, bold: Bool
    var ink: NSColor { NSColor(hex: dark ? 0xFAFDFF : 0x17364A) }
    private var line: NSColor { NSColor(hex: dark ? 0x95E6F5 : 0x4089A4) }
    private var gold: NSColor { NSColor(hex: dark ? 0xFFDC8F : 0xB46A21) }

    func button(_ shape: NSBezierPath, primary: Bool, disabled: Bool, pressed: Bool) -> NSColor {
        if primary {
            let top = NSColor(hex: pressed ? 0x12506D : 0x177895)
            shape.wash(top, NSColor(hex: pressed ? 0x1C5E83 : 0x165575))
        } else {
            let color = dark ? (disabled ? 0x36495D : 0x425E76) : (disabled ? 0xDEEBF0 : 0xFFFFFF)
            shape.paint(pressed ? line.withAlphaComponent(0.48) : NSColor(hex: color))
        }
        let disabledInk = NSColor(hex: dark ? (bold ? 0xD1DFE8 : 0xBECED8) : (bold ? 0x394F5A : 0x536875))
        let rim = bold ? (disabled ? disabledInk : ink) : line.withAlphaComponent(disabled ? 0.25 : 0.7)
        shape.outline(rim, width: bold ? 2 : 1)
        if primary { return .white }
        return disabled ? disabledInk : ink
    }

    func draw(in bounds: CGRect, shape: NSBezierPath, state: PvBubbleState, portrait: NSImage) {
        let mid = bounds.midX
        NSGraphicsContext.saveGraphicsState()
        shape.addClip()
        shape.wash(NSColor(hex: dark ? 0x1F4057 : 0xDBF6FF), NSColor(hex: dark ? 0x292A47 : 0xFEF7F0))
        let haze = NSBezierPath()
        haze.start(-5, 101)
        haze.bend(mid - 42, 73, mid + 6, 151, bounds.maxX + 4, 81)
        haze.to(bounds.maxX + 4, 210)
        haze.to(-5, 210)
        haze.close()
        haze.paint(NSColor.white.withAlphaComponent(dark ? 0.055 : 0.46))
        let photo = CGRect(x: 13, y: 8, width: 32, height: 32)
        let rim = NSBezierPath(ovalIn: photo)
        rim.paint(NSColor(hex: 0xFFF7DF))
        NSGraphicsContext.saveGraphicsState()
        rim.addClip()
        Ink.photo(portrait, in: photo)
        NSGraphicsContext.restoreGraphicsState()
        rim.outline(gold.withAlphaComponent(0.75))
        for (x, y, r) in [(mid - 82, 62.0, 3.6), (mid + 59, 85.0, 4.0), (bounds.maxX - 31, 24.0, 5.0),
                          (mid - 63, 97.0, 2.0), (bounds.maxX - 43, 30.0, 2.4)] {
            Ink.sparkle(CGPoint(x: x, y: y), r, color: gold)
        }
        let isPop = state.phase == PV_BUBBLE_POPPING
        let lifted = state.phase == PV_BUBBLE_LIFTING
        let active = state.size_permille > 0
        let r = active ? 9 + 27 * CGFloat(state.size_permille) / 1000 : 23
        let y: CGFloat = lifted && state.flags & PV_BUBBLE_REDUCED == 0 ? 67 : 78
        let handle = NSBezierPath()
        handle.start(mid - 52, 115)
        handle.to(mid - 29, 94)
        handle.lineCapStyle = .round
        handle.outline(gold, width: 6)
        handle.outline(NSColor(hex: 0xFFE09C), width: 3)
        let ring = NSBezierPath(ovalIn: CGRect(x: mid - 33, y: 76, width: 22, height: 22))
        ring.outline(gold, width: 4)
        ring.outline(NSColor(hex: 0xFFE09C), width: 1.8)
        if isPop {
            for i in 0..<9 {
                let angle = CGFloat(i) * .pi * 2 / 9
                let p = CGPoint(x: mid + cos(angle) * r, y: y + sin(angle) * r)
                if i % 3 == 0 { Ink.sparkle(p, 5, color: gold) }
                else { Ink.oval(p, width: 4, height: 4, color: line) }
            }
        } else {
            pearl(mid, y, r)
            if !active || lifted {
                pearl(mid + r + 12, y - r * 0.7, 7)
                pearl(mid + r + 27, y - r, 3.5)
            }
        }
        if state.phase == PV_BUBBLE_WAIT_WIND || lifted {
            for i in 0..<3 {
                let sy = 67 + CGFloat(i) * 7
                let wind = NSBezierPath()
                wind.start(mid - 96 + CGFloat(i) * 5, sy)
                wind.bend(mid - 78, sy - 9, mid - 68, sy + 6, mid - 45, sy - 2)
                wind.lineCapStyle = .round
                wind.outline(line, width: 1.7)
            }
        }
        NSGraphicsContext.restoreGraphicsState()
        shape.outline(bold ? ink : line.withAlphaComponent(0.72), width: bold ? 2 : 1.2)
    }

    private func pearl(_ x: CGFloat, _ y: CGFloat, _ r: CGFloat) {
        let circle = NSBezierPath(ovalIn: CGRect(x: x-r, y: y-r, width: r*2, height: r*2))
        let colors = [0xFFB9D7, 0xE6DAFF, 0x9FE0FC, 0x6EE6E0, 0xFAFDFF]
            .map { NSColor(hex: $0, alpha: dark ? 0.83 : 0.89) }
        NSGradient(colors: colors)?.draw(in: circle, angle: -53)
        circle.outline(line, width: r < 10 ? 0.8 : 1.25)
        if r >= 10 {
            let shine = NSBezierPath()
            shine.appendArc(withCenter: CGPoint(x: x, y: y), radius: 0.81 * r, startAngle: 203, endAngle: 247)
            shine.lineCapStyle = .round
            shine.outline(.white, width: r * 0.15)
            Ink.oval(CGPoint(x: x + 0.52*r, y: y + 0.5*r), width: r * 0.26, height: r * 0.17, color: .white)
        }
        Ink.oval(CGPoint(x: x - 0.07*r, y: y - 0.79*r), width: r * 0.14, height: r * 0.14, color: .white)
    }
}
