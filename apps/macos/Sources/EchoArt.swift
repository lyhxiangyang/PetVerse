import AppKit

/// The same paw or boot is embossed in the drum skin and stamped into
/// each seal. A reply reverses the seal and adds a little crown of rays.
struct EchoArt {
    private let role: Builtin?
    private let contrast: Bool
    let ink: NSColor
    private let sky, horizon, edge, barrel, light, deep: NSColor
    private let cream = NSColor(hex: 0xFFFCED)
    private let gold = NSColor(hex: 0xFFD467)
    private let amber = NSColor(hex: 0xC07324)

    init(role: Builtin?, contrast: Bool) {
        self.role = role
        self.contrast = contrast
        switch role {
        case .starmoon:
            ink = .pair(0x39285F, 0xFFF9FF)
            sky = .pair(0xFAF4FF, 0x322D57)
            horizon = .pair(0xC5B8FA, 0x50477F)
            edge = NSColor(hex: 0x543C84)
            barrel = NSColor(hex: 0x8160C7)
            light = NSColor(hex: 0xC4A4FF)
            deep = NSColor(hex: 0x6540A9)
        case .qingya:
            ink = .pair(0x143F4C, 0xF0FFF8)
            sky = .pair(0xEFFFFB, 0x173F4B)
            horizon = .pair(0xA2E3E6, 0x225C63)
            edge = NSColor(hex: 0x1F606B)
            barrel = NSColor(hex: 0x2B9897)
            light = NSColor(hex: 0x89E0CA)
            deep = NSColor(hex: 0x146872)
        case nil:
            ink = .pair(0x343A4F, 0xF5F7FF)
            sky = .pair(0xFFFDF8, 0x343948)
            horizon = .pair(0xD5DFED, 0x515C71)
            edge = NSColor(hex: 0x485373)
            barrel = NSColor(hex: 0x7383B0)
            light = NSColor(hex: 0xBDCFF8)
            deep = NSColor(hex: 0x44547F)
        }
    }

    private func oval(_ x: CGFloat, _ y: CGFloat, _ w: CGFloat, _ h: CGFloat) -> NSBezierPath {
        NSBezierPath(ovalIn: CGRect(x: x-w/2, y: y-h/2, width: w, height: h))
    }

    func drawSky(in bounds: CGRect, state: PvEchoState) {
        let mid = bounds.midX, width = bounds.width
        let card = NSBezierPath.rounded(bounds.insetBy(dx: 1.5, dy: 1.5), 27)
        NSGraphicsContext.saveGraphicsState()
        card.addClip()
        card.wash(sky, horizon)
        if role == .starmoon {
            let moon = NSBezierPath()
            moon.start(36, 16)
            moon.bend(12, 21, 23, 53, 44, 40)
            moon.bend(30, 40, 26, 24, 36, 16)
            moon.wash(cream, gold)
            moon.pen(amber, 1.2)
            Ink.sparkle(CGPoint(x: 42, y: 25), 5, color: amber)
            for (x,y,r) in [(0.08,79,5), (0.93,67,4), (0.18,106,3), (0.9,118,6),
                             (0.12,142,7), (0.85,153,3), (0.22,30,2), (0.78,23,3)] {
                Ink.sparkle(CGPoint(x: width * x, y: CGFloat(y)), CGFloat(r), color: cream)
            }
            for x in [CGFloat(0.16), 0.88] {
                oval(width*x, 122, 4, 4).paint(gold)
                oval(width*x + 9, 133, 3, 3).paint(.white)
            }
        } else if role == .qingya {
            let cloud = NSBezierPath()
            cloud.start(20, 35)
            cloud.bend(12, 34, 14, 22, 23, 23)
            cloud.bend(27, 11, 41, 13, 43, 23)
            cloud.bend(54, 21, 55, 35, 46, 35)
            cloud.close()
            cloud.wash(.white, NSColor(hex: 0xCBEFFA))
            cloud.pen(edge, 1.3)
            for (x,y) in [(23,40),(32,44),(41,40)] {
                let rain = NSBezierPath()
                rain.start(CGFloat(x), CGFloat(y))
                rain.to(CGFloat(x-2), CGFloat(y+5))
                rain.pen(barrel, 2)
            }
            for x in [CGFloat(0.09), 0.91] {
                drop(width*x, 84, 6)
                drop(width*x + 7, 120, 4)
                drop(width*x - 9, 138, 6)
                oval(width*x - 8, 157, 38, 8).pen(cream, 1.6)
                oval(width*x - 8, 157, 20, 4).paint(.white)
            }
        }
        if role != nil {
            for side in [false, true] {
                NSGraphicsContext.saveGraphicsState()
                if side {
                    let flip = NSAffineTransform()
                    flip.translateX(by: width, yBy: 0)
                    flip.scaleX(by: -1, yBy: 1)
                    flip.concat()
                }
                let bank = NSBezierPath()
                bank.start(-4, 160)
                if role == .starmoon {
                    bank.bend(7, 149, 28, 152, 31, 170)
                    bank.bend(49, 155, 70, 167, 68, 183)
                    bank.bend(81, 179, 95, 184, 97, 195)
                } else {
                    bank.bend(12, 181, 41, 163, 68, 182)
                    bank.bend(84, 195, 108, 188, 126, 199)
                }
                bank.bend(mid-25, 201, mid-17, 199, mid+2, 199)
                bank.to(mid+2, 214)
                bank.to(-4, 214)
                bank.close()
                bank.wash(.pair(0xFFFFFF, role == .qingya ? 0x408C8E : 0x7783BC), sky)
                if role == .qingya {
                    for sign: CGFloat in [-1, 1] {
                        let leaf = NSBezierPath()
                        leaf.start(36, 186)
                        leaf.bend(33, 176, 36 + 9*sign, 169, 36 + 19*sign, sign > 0 ? 167 : 172)
                        leaf.bend(36 + 14*sign, 181, 36 + 6*sign, 186, 36, 186)
                        leaf.wash(NSColor(hex: 0xC7EF71), NSColor(hex: 0x42B780))
                        leaf.pen(edge, 1.1)
                    }
                }
                NSGraphicsContext.restoreGraphicsState()
            }
        }
        oval(mid, 186, 158, 22).paint(deep.withAlphaComponent(0.16))
        NSGraphicsContext.restoreGraphicsState()
        let outline = contrast ? ink : NSColor.pair(0xFFFFFF, 0xADAED5)
        card.pen(outline, contrast ? 3 : 2.5)
        NSBezierPath.rounded(bounds.insetBy(dx: 0.8, dy: 0.8), 28).pen(edge, 1.5)
        for side: CGFloat in [-1, 1] {
            Ink.sparkle(CGPoint(x: mid + 42*side, y: 25), 5, color: contrast ? ink : barrel)
            oval(mid + 52*side, 25, 3, 3).paint(ink)
        }

        let returning = state.phase == PV_ECHO_REPLAYING || state.phase == PV_ECHO_READY
        let count = returning ? state.replay_count : state.input_count
        for x in [-26, 26] {
            for step in [-4, 0, 4] {
                oval(mid + CGFloat(x+step), 84, 1.8, 1.8).paint(ink)
            }
        }
        for beat in 0..<3 {
            let x = mid + CGFloat(beat-1)*52
            let filled = UInt32(beat) < count
            let seal = oval(x, 84, 34, 34)
            oval(x, 86, 34, 34).paint(deep.withAlphaComponent(0.18))
            seal.paint(filled ? (returning ? gold : deep) : sky)
            let mark = filled ? (returning ? edge : role == .qingya ? gold : cream) : ink
            if filled {
                seal.pen(returning ? edge : cream, 1.7)
                oval(x, 84, 28, 28).pen(mark.withAlphaComponent(0.48), 0.9)
                glyph(at: CGPoint(x: x, y: 84), scale: 0.83, fill: mark)
                if returning {
                    Ink.sparkle(CGPoint(x: x+14, y: 71), 5.5, color: cream)
                    Ink.sparkle(CGPoint(x: x-15, y: 95), 3.5, color: gold)
                }
            } else {
                seal.pen(ink.withAlphaComponent(contrast ? 1 : 0.65), 1.4, dash: [2.5,3])
                oval(x, 84, 5, 5).paint(ink.withAlphaComponent(contrast ? 1 : 0.55))
            }
        }
    }

    private func drop(_ x: CGFloat, _ y: CGFloat, _ r: CGFloat) {
        let path = NSBezierPath()
        path.start(x+r/3, y-r*1.4)
        path.bend(x+r*2, y+r*2, x-r*2, y+r, x+r/3, y-r*1.4)
        path.wash(cream, light)
        path.pen(edge, 1)
    }

    private func glyph(at center: CGPoint, scale: CGFloat, fill: NSColor) {
        NSGraphicsContext.saveGraphicsState()
        let form = NSAffineTransform()
        form.translateX(by: center.x, yBy: center.y)
        form.scale(by: scale)
        form.rotate(byDegrees: -9)
        form.concat()
        switch role {
        case .starmoon:
            let paw = NSBezierPath()
            paw.start(0, -2)
            paw.bend(4, -2, 11, 7, 6, 9)
            paw.bend(2, 11, 2, 7, -3, 9)
            paw.bend(-14, 12, -5, -2, 0, -2)
            paw.paint(fill)
            for side: CGFloat in [-1, 1] {
                oval(side*3.4, -6.5, 5.5, 7).paint(fill)
                oval(side*9, -2.5, 4.8, 6).paint(fill)
            }
        case .qingya:
            let boot = NSBezierPath()
            boot.start(-7, -6)
            boot.to(3, -6)
            boot.to(3, 0)
            boot.bend(10, 1, 11, 3, 10, 7)
            boot.to(-7, 7)
            boot.close()
            boot.paint(fill)
            NSBezierPath.rounded(CGRect(x: -8, y: -10, width: 12, height: 3), 1.3).paint(fill)
            NSBezierPath.rounded(CGRect(x: -8, y: 8, width: 18, height: 2.5), 1.2).paint(fill)
        case nil:
            Ink.sparkle(.zero, 12, color: fill)
        }
        NSGraphicsContext.restoreGraphicsState()
    }

    /// Drawing, pointer dispatch and keyboard focus share this contour.
    static var silhouette: NSBezierPath {
        let path = NSBezierPath()
        path.start(5, 35)
        path.bend(5, -5, 159, -5, 159, 35)
        path.to(156, 57)
        path.bend(151, 94, 13, 94, 8, 57)
        path.close()
        return path
    }

    func drawDrum(pressed: Bool, hovered: Bool, state: PvEchoState) {
        let response = state.phase == PV_ECHO_REPLAYING && state.replay_count > 0
        let outline = contrast ? NSColor.black : edge
        let side = Self.silhouette
        side.wash(light, barrel)
        let cord = NSBezierPath()
        cord.start(10, 45)
        for (x,y) in [(21,64),(32,56),(49,76),(63,62),(82,80),(101,62),(115,76),(132,56),(143,64),(154,45)] {
            cord.to(CGFloat(x), CGFloat(y))
        }
        cord.pen(deep, 4)
        cord.pen(cream, 2.2)
        for (x,y) in [(21,64),(49,76),(82,80),(115,76),(143,64)] {
            let stud = oval(CGFloat(x), CGFloat(y), 6, 6)
            stud.paint(gold)
            stud.pen(edge, 1)
        }
        side.pen(outline, 2)
        let down = pressed && state.flags & PV_ECHO_REDUCED == 0
        let y: CGFloat = down ? 39 : 35
        let rim = oval(82, y, 154, 60)
        rim.wash(cream, gold)
        rim.pen(hovered || pressed ? deep : outline, hovered || pressed ? 3 : 2)
        let skin = oval(82, y, 140, 49)
        skin.wash(pressed || response ? gold : .white, pressed ? NSColor(hex: 0xFFBD5A) : NSColor(hex: 0xFFEABE))
        skin.pen(amber, 1.2)
        oval(82, y, 130, 41).pen(amber.withAlphaComponent(0.7), 1, dash: [2,3])
        glyph(at: CGPoint(x: 82, y: y), scale: 1.48, fill: response ? edge : deep)
        for sign: CGFloat in [-1, 1] {
            Ink.sparkle(CGPoint(x: 82 + sign*35, y: y), response || pressed ? 8 : 4, color: amber)
            oval(82 + sign*44, y, 3, 3).paint(amber)
        }
    }
}
