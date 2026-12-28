import AppKit

extension ProfileCard {
    func gestureCenter(_ index: Int) -> CGFloat {
        24 + (bounds.width - 48) * (CGFloat(index) + 0.5) / 4
    }

    func drawTheatre() {
        let c = bounds.midX, w = bounds.width, h = bounds.height
        let gold = NSColor(hex: 0xE7B866)
        let cream = NSColor(hex: 0xFFFAEF)
        func arch(_ d: CGFloat) -> NSBezierPath {
            let p = NSBezierPath()
            p.start(7+d, 103)
            p.bend(7+d, 71, 21+d, 53+d, 58+d, 53+d)
            p.bend(c-92, -9+d, c+92, -9+d, w-58-d, 53+d)
            p.bend(w-21-d, 53+d, w-7-d, 71, w-7-d, 103)
            p.to(w-7-d, h-45)
            p.bend(w-7-d, h-20-d, w-21-d, h-8-d, w-44, h-8-d)
            p.to(44, h-8-d)
            p.bend(21+d, h-8-d, 7+d, h-20-d, 7+d, h-45)
            p.close()
            return p
        }
        let shell = arch(0)
        shell.paint(cream)
        NSGraphicsContext.saveGraphicsState()
        shell.addClip()
        let y = heroBottom
        let sky = CGRect(x: 0, y: 0, width: w, height: y + 14)
        NSGradient(colors: [NSColor(hex: 0x191838), NSColor(hex: 0x3E3972), NSColor(hex: 0x9369AD)])?
            .draw(in: sky, angle: 90)
        NSGradient(starting: NSColor(hex: 0xFFCB8D, alpha: 0.74), ending: .clear)?
            .draw(fromCenter: CGPoint(x:c, y:y*0.83), radius:0, toCenter: CGPoint(x:c, y:y*0.68),
                  radius: y*0.69, options: [])
        let halo = NSBezierPath(ovalIn: CGRect(x:c-y*0.72, y:y*0.62, width:y*1.44, height:y*0.28))
        var tilt = AffineTransform()
        tilt.translate(x:c, y:y*0.76)
        tilt.rotate(byDegrees:-12)
        tilt.translate(x:-c, y:-y*0.76)
        halo.transform(using:tilt)
        halo.pen(gold, 1.2)
        for (u,v,r): (CGFloat,CGFloat,CGFloat) in [
            (0.29,0.35,5),(0.36,0.27,3),(0.72,0.37,3),(0.78,0.48,6),
            (0.24,0.66,8),(0.135,0.72,3),(0.87,0.66,5),(0.7,0.72,4),(0.74,0.83,4)
        ] {
            Ink.sparkle(CGPoint(x:u*w, y:v*y), r, color: cream)
        }
        for (u,v): (CGFloat,CGFloat) in [(0.78,0.62),(0.84,0.81),(0.31,0.43),(0.09,0.57),
                                        (0.28,0.51),(0.7,0.45),(0.22,0.79),(0.62,0.26)] {
            Ink.oval(CGPoint(x:u*w,y:v*y), width:3, height:3, color:gold)
        }
        Ornament.moon(c*0.38, compact ? 85 : 104, radius: compact ? 13 : 20)
        Ornament.star(w*0.815, y*0.693, radius:compact ? 7 : 10)
        for offset: CGFloat in [-11, 0] {
            let cloud = NSBezierPath()
            cloud.start(0,y-47+offset)
            cloud.bend(w*0.05,y-60+offset, w*0.14,y-53+offset, w*0.16,y-32+offset)
            cloud.bend(w*0.22,y-43+offset, w*0.26,y-17+offset, w*0.28,y-13+offset)
            cloud.bend(w*0.46,y-21+offset, w*0.55,y-4+offset, w*0.72,y-14+offset)
            cloud.bend(w*0.76,y-24+offset, w*0.81,y-30+offset, w*0.84,y-24+offset)
            cloud.bend(w*0.87,y-50+offset, w*0.95,y-50+offset, w,y-43+offset)
            cloud.to(w,y+15)
            cloud.to(0,y+15)
            cloud.close()
            cloud.paint(offset == 0 ? cream : NSColor(hex:0xF4D5FF,alpha:0.65))
        }
        NSGraphicsContext.restoreGraphicsState()
        shell.pen(NSColor(hex:0x49305F),2.5)
        arch(5).pen(gold,1.35)
        let side = min(y-38, w*0.5)
        Ink.photo(portrait, in:CGRect(x:c-side/2, y:y-side, width:side, height:side))
        for (i, info) in Self.gestures.enumerated() {
            let box = CGRect(x:gestureCenter(i)-14, y:y+211, width:28, height:28)
            Ink.symbol(info.0, size:17, weight:.medium, in:box, color:NSColor(hex:0x73528A))
            if i > 0 {
                Ink.sparkle(CGPoint(x:(gestureCenter(i-1)+gestureCenter(i))/2, y:y+231),3.7,color:gold)
            }
        }
    }

    func drawTag() {
        let w = bounds.width, h = bounds.height
        let green = NSColor(hex:0x347868), edge = NSColor(hex:0x936443)
        func tag(_ d: CGFloat) -> NSBezierPath {
            .polygon([(20+d,83+d), (78+d,20+d), (w-10-d,20+d), (w-10-d,h-31-d),
                      (w-33-d,h-9-d), (78+d,h-9-d), (20+d,h-73-d)])
        }
        let paper = tag(0)
        paper.wash(NSColor(hex:0xFFFCF0),NSColor(hex:0xFFEBC7))
        paper.pen(edge,1.7)
        tag(7).pen(NSColor(hex:0xC89F73),1.1,dash:[4,4])
        let folded = NSBezierPath.polygon([(w-33,h-9),(w-33,h-31),(w-10,h-31)])
        folded.paint(NSColor(hex:0xFFD187))
        folded.pen(edge,1.2)
        Ornament.tape(w*0.48,21,width:87)
        let ring = NSBezierPath(ovalIn: CGRect(x:30, y:128, width:18, height:18))
        ring.wash(NSColor(hex:0xAC7954),NSColor(hex:0xEBB87D))
        ring.pen(edge,1)
        Ink.oval(CGPoint(x:39,y:137),width:11,height:11,color:NSColor(hex:0x72462F))
        let tie = NSBezierPath()
        tie.start(37,136)
        tie.bend(2,130,-3,106,13,104)
        tie.bend(30,102,22,159,10,166)
        tie.bend(-2,166,2,139,37,136)
        tie.pen(edge,4)
        tie.pen(NSColor(hex:0xE8B879),1.6)
        let seal = CGRect(x:w < 360 ? 55 : 63, y:w < 360 ? 54 : 40, width:w < 360 ? 49 : 68, height:w < 360 ? 49 : 68)
        let stamp = NSBezierPath(ovalIn: seal)
        stamp.paint(NSColor(hex:0xE0EFE2))
        stamp.pen(green,1.6,dash:[2,2])
        Ink.photo(portrait,in:seal.insetBy(dx:4,dy:4))
        let track = NSBezierPath()
        track.start(w-203,217)
        track.bend(0.35*w,202,0.34*w,246,0.25*w,218)
        track.pen(edge,1.2,dash:[2,4])
        Ornament.star(w*0.24,216,radius:10)
        Ink.sparkle(CGPoint(x:w*0.28,y:207),4,color:green)
    }
}

extension PetButton {
    func drawAction(_ mode: ProfileCard.Mode, contrast: Bool) {
        let hot = hovered || isHighlighted
        let r = bounds.insetBy(dx:2,dy:3).offsetBy(dx:0,dy:isHighlighted ? 2 : -1)
        switch mode {
        case .adopt:
            let border = NSColor(hex:0xB66A23), ink = NSColor(hex:0x513018)
            if !isHighlighted {
                NSBezierPath.rounded(r.offsetBy(dx:0,dy:3), r.height/2).paint(border)
            }
            let path = NSBezierPath.rounded(r,r.height/2)
            path.wash(NSColor(hex:hot ? 0xFFDE72 : 0xFFEBA2), NSColor(hex:hot ? 0xF8A143 : 0xFFC25F))
            path.pen(contrast ? ink : border,hot ? 2 : 1.2)
            NSBezierPath.rounded(r.insetBy(dx:3,dy:3),r.height/2).pen(.white.withAlphaComponent(0.65),1)
            Ink.symbol("moon.stars.fill",size:18,in:CGRect(x:r.minX+17, y:r.midY-11, width:22,height:22),color:ink)
            Ink.sparkle(CGPoint(x:r.maxX-28,y:r.midY),7,color:ink)
            drawLabel(in:r.insetBy(dx:43,dy:0),size:17,color:ink)
        case .rename:
            let path = NSBezierPath.rounded(r,6)
            path.paint(NSColor(hex:hot ? 0x164D45 : 0x286E60))
            path.pen(NSColor(hex:0x134C43),contrast ? 2 : 1)
            NSBezierPath.rounded(r.insetBy(dx:3,dy:3),4).pen(NSColor(hex:0xB8E7C7),1,dash:[4,2])
            Ink.symbol("pawprint.fill",size:14,in:CGRect(x:17,y:r.midY-9,width:18,height:18),color:.white)
            drawLabel(in:r.offsetBy(dx:9,dy:0),size:15,color:.white)
        case .help:
            let path = NSBezierPath.polygon([(r.minX,r.minY),(r.maxX,r.minY),(r.maxX-8,r.midY),
                                              (r.maxX,r.maxY),(r.minX,r.maxY),(r.minX+8,r.midY)])
            path.paint(NSColor(hex:hot ? 0x453567 : 0x65518F))
            path.pen(NSColor(hex:0x493660),contrast ? 2 : 1)
            for x in [r.minX+23,r.maxX-23] { Ink.sparkle(CGPoint(x:x,y:r.midY),4,color:NSColor(hex:0xFFE194)) }
            drawLabel(in:r,size:14,color:.white)
        }
    }
}
