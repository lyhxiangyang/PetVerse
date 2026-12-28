import AppKit

enum Ornament {
    static func moon(_ x: CGFloat, _ y: CGFloat, radius r: CGFloat) {
        let moon = NSBezierPath()
        moon.start(x + 0.26*r, y - r)
        moon.bend(x - 0.9*r, y - 1.12*r, x - 1.4*r, y + 0.37*r, x - 0.46*r, y + 0.87*r)
        moon.bend(x + 0.18*r, y + 1.23*r, x + 0.99*r, y + 0.78*r, x + r, y + 0.03*r)
        moon.bend(x + 0.45*r, y + 0.69*r, x - 0.44*r, y - 0.19*r, x + 0.26*r, y - r)
        moon.wash(NSColor(hex: 0xFFF69F), NSColor(hex: 0xFFAB36))
        moon.pen(NSColor(hex: 0xD8892B), 1.1)
        let glow = NSBezierPath()
        glow.start(x - 0.46*r, y - 0.54*r)
        glow.bend(x - 0.79*r, y - 0.28*r, x - 0.78*r, y + 0.15*r, x - 0.57*r, y + 0.38*r)
        glow.pen(.white, 2)
        star(x + r*0.7, y - r*0.66, radius: r*0.36)
    }

    static func star(_ x: CGFloat, _ y: CGFloat, radius: CGFloat) {
        let points = (0..<10).map { i -> (CGFloat, CGFloat) in
            let a = 0.22 + CGFloat(i) * .pi / 5
            let r = radius * (i.isMultiple(of: 2) ? 1 : 0.55)
            return (x + sin(a)*r, y - cos(a)*r)
        }
        let star = NSBezierPath.polygon(points)
        star.wash(NSColor(hex: 0xFFF69A), NSColor(hex: 0xFFA339))
        star.pen(NSColor(hex: 0xCE7427), radius > 8 ? 1.4 : 0.9)
        Ink.sparkle(CGPoint(x: x - radius*0.24, y: y - radius*0.16), radius*0.23, color: .white)
    }

    static func tape(_ x: CGFloat, _ y: CGFloat, width: CGFloat) {
        NSGraphicsContext.saveGraphicsState()
        let transform = NSAffineTransform()
        transform.translateX(by: x, yBy: y)
        transform.rotate(byDegrees: -7)
        transform.concat()
        let w = width/2
        let tape = NSBezierPath.polygon([(-w,-10), (w,-10), (w-4,-4), (w,0), (w-4,5), (w,10),
                                         (-w,10), (-w+3,4), (-w,0), (-w+3,-5)])
        tape.paint(NSColor(hex: 0x66B5A1, alpha: 0.89))
        tape.addClip()
        for n in stride(from: -w, through: w, by: 12) {
            NSBezierPath.polygon([(n,-10), (n+5,-10), (n-4,10), (n-9,10)]).paint(.white.withAlphaComponent(0.4))
        }
        NSGraphicsContext.restoreGraphicsState()
    }

    static func bow(_ x: CGFloat, _ y: CGFloat) {
        let line = NSColor(hex: 0xAD3462)
        for s: CGFloat in [-1, 1] {
            let loop = NSBezierPath()
            loop.start(x, y)
            loop.bend(x + 24*s, y-22, x + 29*s, y-16, x + 28*s, y+7)
            loop.bend(x + 27*s, y+18, x + 14*s, y+9, x, y+3)
            loop.wash(NSColor(hex: 0xFFB3CB), NSColor(hex: 0xF16E9C))
            loop.pen(line, 1.6)
            let fold = NSBezierPath()
            fold.start(x + 7*s,y)
            fold.to(x + 14*s,y - 2)
            fold.pen(line, 1.3)
        }
        let knot = NSBezierPath(ovalIn: CGRect(x: x-7, y: y-6, width: 14, height: 14))
        knot.wash(NSColor(hex: 0xFFCBDE), NSColor(hex: 0xF87DA6))
        knot.pen(line, 1.6)
        Ink.oval(CGPoint(x: x-2, y: y-2), width: 3, height: 3, color: .white)
    }
}

extension BubbleArt {
    /// Bounds are also checked against the real close button in the narrow
    /// and full-size panels. The drawing coordinates stay in artwork space.
    static func lightning(_ side: CGFloat) -> NSBezierPath {
        func x(_ u: CGFloat) -> CGFloat { 210 + u * side }
        return .polygon([(x(189),6),(x(151),29),(x(166),33),(x(158),49),(x(199),25),(x(180),26)])
    }

    func decorate() {
        let stars = NSColor(hex: 0xFFD578)
        let light = NSColor.white.withAlphaComponent(0.86)
        func glint(_ x: CGFloat, _ y: CGFloat, _ r: CGFloat, _ c: NSColor) {
            Ink.sparkle(CGPoint(x: x, y: y), r, color: c)
        }
        func dot(_ x: CGFloat, _ y: CGFloat, _ r: CGFloat, _ c: NSColor) {
            Ink.oval(CGPoint(x: x, y: y), width: r*2, height: r*2, color: c)
        }
        let arc = NSBezierPath()
        switch style {
        case .cloud:
            arc.start(21, 125)
            arc.bend(13, 100, 30, 74, 57, 75)
            arc.bend(48, 55, 65, 33, 87, 33)
            arc.start(288, 27)
            arc.bend(314, 13, 347, 28, 350, 50)
            arc.bend(369, 46, 392, 61, 386, 78)
            arc.pen(light, 4.5)
            Ornament.moon(!above && abs(tip - 92) < 48 ? 167 : 92, 20, radius: 15.5)
            glint(47, 86, 6, ink.edge)
            glint(369, 67, 7, ink.edge)
            glint(387, 115, 4, ink.edge)
            dot(383, 126, 2, ink.edge)
            dot(336, 31, 2.4, stars)
            let trail = NSBezierPath()
            trail.start(352, 147)
            trail.bend(377, 158, 401, 151, 396, 136)
            trail.bend(393, 126, 375, 130, 374, 142)
            trail.start(23, 133)
            trail.bend(36, 116, 47, 141, 54, 146)
            trail.pen(NSColor(hex: 0xF7BB58), 1.3)
            Ornament.star(375, 145, radius: 12)
            glint(43, 138, 4.5, ink.edge)
        case .ears:
            for s: CGFloat in [-1,1] {
                func x(_ u: CGFloat) -> CGFloat { 210 + u*s }
                let ear = NSBezierPath()
                ear.start(x(160), 50)
                ear.bend(x(170), 9, x(159), 14, x(126), 34)
                ear.bend(x(144), 36, x(150), 42, x(160), 50)
                ear.wash(NSColor(hex: 0xFF87AB), NSColor(hex: 0xFFC7D9))
                Ink.oval(CGPoint(x:x(176),y:137), width: 28, height: 10, color: NSColor(hex:0xFBA8BA))
                let whiskers = NSBezierPath()
                whiskers.start(x(185), 142)
                whiskers.to(x(207), 138)
                whiskers.start(x(185), 148)
                whiskers.to(x(203), 152)
                whiskers.pen(ink.edge, 1.6)
                glint(x(173), 95, 4, ink.edge)
                glint(x(167), 89, 3, .white)
            }
            Ornament.bow(!above && tip > 290 ? 104 : 316, 24)
            Ink.symbol("heart.fill", size: 17, in: CGRect(x:392,y:83,width:23,height:22),color:NSColor(hex: 0xFA6697))
            Ink.symbol("heart.fill", size: 10, in: CGRect(x:8,y:96,width:14,height:15),color:NSColor(hex: 0xFF8BAE))
        case .night:
            let moonX: CGFloat = !above && abs(tip-210) < 32 ? 156 : 210
            Ornament.moon(moonX, 18, radius: 15)
            for (x,y,r) in [(123,36,3),(159,26,4),(183,21,2),(231,22,2),(262,25,4),(289,31,2),(353,86,4)] {
                if abs(CGFloat(x)-moonX) > 17 { glint(CGFloat(x),CGFloat(y),CGFloat(r),stars) }
            }
            for points: [(CGFloat, CGFloat)] in [[(24,110),(42,94),(36,71),(50,75)],
                                                  [(384,93),(397,110),(381,135),(395,148),(384,161)]] {
                let thread = NSBezierPath()
                thread.start(points[0].0, points[0].1)
                for (i,p) in points.enumerated() {
                    thread.to(p.0,p.1)
                    if i == 1 { glint(p.0,p.1,7,ink.text) }
                    else { dot(p.0,p.1,2,stars) }
                }
                thread.pen(stars.withAlphaComponent(0.7),0.85)
            }
            arc.start(38,47)
            arc.bend(5,78,76,129,34,148)
            arc.pen(stars, 0.9, dash:[2,4])
            Ornament.star(34,149,radius:7)
            glint(370, 103, 2, light)
        case .note:
            let rule = NSBezierPath()
            for y in stride(from: CGFloat(90), through: 205, by: 23) {
                rule.start(20,y)
                if y > 90 && y < 158 {
                    rule.to(48, y)
                    rule.start(372, y-3)
                }
                rule.to(y > 188 ? 368 : 401,y-3)
            }
            rule.pen(NSColor(hex:0x78A99A, alpha:0.21),0.8)
            arc.start(46,26)
            arc.to(43,222)
            arc.pen(NSColor(hex:0xDD876C, alpha:0.55),0.9)
            for y in stride(from: CGFloat(47), through: 208, by: 26) {
                dot(32,y,4.5,NSColor(hex:0xC99770))
                dot(32,y-1,3.9,NSColor(hex:0xA37552))
            }
            Ornament.tape(!above && tip < 195 ? 269 : 118, 22, width: 98)
            let corner = NSBezierPath.polygon([(372,218),(377,188),(405,188)])
            corner.wash(NSColor(hex:0xFFE5A9), NSColor(hex:0xF4BA72))
            corner.pen(ink.edge, 1.3)
            let heart = NSBezierPath()
            heart.start(385,148)
            heart.bend(361,123,387,124,385,140)
            heart.bend(396,114,410,134,385,148)
            heart.pen(NSColor(hex:0xD76243),1.7)
            glint(389,102,5,ink.accent)
        case .burst:
            for s: CGFloat in [-1,1] {
                func x(_ u: CGFloat) -> CGFloat { 210 + u*s }
                let bolt = Self.lightning(s)
                bolt.wash(NSColor(hex:s > 0 ? 0xFF5472 : 0xFFCA40), NSColor(hex:0xFF7034))
                bolt.pen(ink.edge, 2.6)
                for i in 0..<4 {
                    for j in 0..<5 {
                        dot(x(169 + CGFloat(i)*5), 104 + CGFloat(j)*6 + CGFloat(i%2)*3,
                            0.8 + CGFloat(i)*0.33, NSColor(hex:0xFFA755))
                    }
                }
                let lines = NSBezierPath()
                lines.start(x(164),145)
                lines.to(x(176),152)
                lines.start(x(168),139)
                lines.to(x(181),143)
                lines.pen(ink.edge, 2)
            }
            Ornament.star(34,190,radius:12)
        case .mist:
            let wave = NSBezierPath()
            wave.start(24,131)
            wave.bend(13,35,88,21,151,29)
            wave.start(293,208)
            wave.bend(387,210,403,157,394,99)
            wave.pen(light,3)
            for (x,y,r) in [(34,103,6),(41,90,3),(391,131,7),(383,146,3),(362,30,5),(389,40,3),(63,28,7)] {
                let dot = NSBezierPath(ovalIn:CGRect(x:x-r,y:y-r,width:2*r,height:2*r))
                dot.wash(.white,NSColor(hex:0xB1CDFA))
                dot.pen(.white,1)
                glint(CGFloat(x)-1,CGFloat(y)-1,CGFloat(r)*0.55,.white)
            }
            glint(210,19,9,ink.edge)
            glint(195,20,4,ink.edge)
            glint(225,18,5,ink.edge)
            glint(380,86,7,ink.edge)
            glint(46,138,5,ink.edge)
        }
    }
}
