import AppKit

extension PetButton {
    func buttonShape(in r: CGRect) -> NSBezierPath {
        if case .close = style { return NSBezierPath(ovalIn: r) }
        switch skin {
        case .burst:
            let l = r.minX, t = r.minY, b = r.maxY, h = r.maxX
            return .polygon([(l+7,t), (h-5,t), (h,t+5), (h-2,b-6), (h-8,b),
                             (l+5,b), (l,b-6), (l+1,t+5)])
        case .cloud: return .rounded(r, 14)
        case .ears, .mist: return .rounded(r, r.height/2)
        case .note: return .rounded(r, 5)
        case .night: return .rounded(r, 11)
        }
    }

    private func colors(for kind: ReplyKind, selected: Bool) -> (NSColor, NSColor, NSColor, NSColor) {
        let ink = skin.colors
        let i = Int(kind.rawValue)
        func color(_ values: [Int]) -> NSColor { NSColor(hex: values[i]) }
        if selected {
            switch skin {
            case .cloud: return (NSColor(hex:0xFFD259), NSColor(hex:0xFFAB3F), NSColor(hex:0xB7611B), ink.text)
            case .ears: return (NSColor(hex:0xC93F71), NSColor(hex:0x9C214D), NSColor(hex:0x7C153B), .white)
            case .night: return (NSColor(hex:0xFFF3C4), NSColor(hex:0xFFC973), ink.edge, ink.bottom)
            case .note: return (NSColor(hex:0x357B6A), NSColor(hex:0x24645C), ink.accent, .white)
            case .burst: return (NSColor(hex:0xFFD24C), NSColor(hex:0xFFA934), ink.text, ink.text)
            case .mist: return (NSColor(hex:0x586FBB), NSColor(hex:0x3A5197), ink.accent, .white)
            }
        }
        switch skin {
        case .cloud: return (.white, color([0xFFE49A,0xFFCEBB,0xEFDBFF]), color([0xDA9330,0xDA8867,0xB18AD7]), ink.text)
        case .ears: return (.white, color([0xFFE7EB,0xFFDEEB,0xFFF3E4]), ink.edge, ink.text)
        case .night: return (NSColor(hex:0x444176), NSColor(hex:0x2C2854), ink.edge, ink.text)
        case .note: return (NSColor(hex:0xFFFEF5), NSColor(hex:0xFFF6D9), color([0x488275,0xC17D5B,0xAC7943]), ink.text)
        case .burst: return (.white, color([0xFFF7D8,0xFFE1D9,0xFFFBEA]), ink.edge, ink.text)
        case .mist: return (.white, color([0xD3EEFF,0xE9E3FF,0xD7E6FF]), ink.edge, ink.text)
        }
    }

    func drawInvitation(affirmative: Bool, contrast: Bool) {
        let (top, bottom, edge, label) = colors(for: .greet, selected: affirmative)
        let depth: CGFloat = skin == .note ? 1.5 : 2.5
        let key = bounds.insetBy(dx: 2, dy: 3).offsetBy(dx: 0, dy: isHighlighted ? depth/2 : -depth/2)
        let face = buttonShape(in: key)
        if !isHighlighted {
            buttonShape(in: key.offsetBy(dx: 0, dy: depth)).paint(edge)
        }
        face.wash(top, bottom)
        face.pen(contrast || hovered ? skin.colors.text : edge, hovered ? 2.2 : 1.4)
        if skin == .ears || skin == .night {
            buttonShape(in: key.insetBy(dx: 3, dy: 3)).pen(label.withAlphaComponent(0.55), 0.9,
                                                           dash: skin == .ears ? [2,3] : [])
        }
        let width = (title as NSString).size(withAttributes: [.font: Self.invitationFont]).width
        let decorated = affirmative && width + 40 <= key.width
        if decorated {
            let center = CGPoint(x: key.midX - width / 2 - 5, y: key.midY)
            switch skin {
            case .ears:
                Ink.symbol("heart.fill", size: 13,
                           in: CGRect(x:center.x-8,y:center.y-8,width:16,height:16), color: label)
            case .burst: Ornament.star(center.x, center.y, radius: 7)
            default:
                Ink.sparkle(center, 6, color: label)
                Ink.sparkle(CGPoint(x:center.x-5, y:center.y-5), 2.5, color: label)
            }
        }
        drawLabel(in: key.offsetBy(dx: decorated ? 10 : 0, dy: 0),
                  size: Self.invitationFont.pointSize, color: label)
    }

    static var invitationFont: NSFont { .systemFont(ofSize: 14, weight: .semibold) }

    func drawChoice(_ kind: ReplyKind, contrast: Bool) {
        let active = chosen || isHighlighted
        let (top, bottom, edge, label) = colors(for: kind, selected: active)
        let depth: CGFloat = skin == .note || skin == .night ? 1.5 : 3
        let rect = bounds.insetBy(dx: 2, dy: 3).offsetBy(dx: 0, dy: isHighlighted ? depth/2 : -depth/2)
        let border = contrast || hovered ? skin.colors.text : edge
        let weight: CGFloat = skin == .burst ? (hovered ? 3 : 2.1) : (hovered || contrast ? 2 : 1.2)
        let path = buttonShape(in: rect)
        if !isHighlighted {
            let base = buttonShape(in: rect.offsetBy(dx: skin == .burst ? 1 : 0, dy: depth))
            base.paint(edge)
            base.pen(edge, weight)
        }
        path.wash(top, bottom)
        path.pen(border, weight)
        if skin == .ears {
            buttonShape(in: rect.insetBy(dx: 3.5, dy: 3.5))
                .pen(label.withAlphaComponent(0.53), 0.85, dash: [2, 3])
        }
        if skin == .night {
            buttonShape(in: rect.insetBy(dx: 3, dy: 3)).pen(label.withAlphaComponent(0.48), 0.6)
        }
        if skin == .cloud || skin == .mist {
            let glaze = NSBezierPath()
            glaze.start(rect.minX + 8, rect.minY + 9)
            glaze.bend(rect.minX + 12, rect.minY + 3, rect.minX + 18, rect.minY + 3, rect.midX, rect.minY + 3)
            glaze.pen(.white.withAlphaComponent(0.82), 1.6)
        }
        let narrow = bounds.width < 92
        let size: CGFloat = narrow ? 12.5 : 14
        let span: CGFloat = narrow ? 17 : 22
        let icon = CGRect(x: rect.midX - size*1.5 - span/2, y: rect.midY - 10, width: span - 3, height: 20)
        let name: String
        let tint: NSColor
        switch kind {
        case .greet: name = "hand.wave.fill"; tint = NSColor(hex: 0xAD5C19)
        case .cuddle: name = "heart.fill"; tint = NSColor(hex: 0xCD4269)
        case .joke: name = "face.smiling"; tint = NSColor(hex: 0x58448F)
        }
        let symbol = active || skin == .night || skin == .mist ? label : tint
        if kind == .joke {
            let r = CGFloat(narrow ? 6 : 7)
            let x = icon.midX, y = icon.midY
            NSBezierPath(ovalIn: CGRect(x:x-r,y:y-r,width:2*r,height:2*r)).pen(symbol,1.4)
            let smile = NSBezierPath()
            smile.start(x-r*0.5, y+0.5)
            smile.bend(x-r*0.3, y+r*0.64, x+r*0.3, y+r*0.64, x+r*0.5, y+0.5)
            smile.pen(symbol,1.4)
            for sign: CGFloat in [-1, 1] {
                Ink.oval(CGPoint(x:x+sign*r*0.34,y:y-r*0.28),width:1.7,height:2,color:symbol)
            }
        } else {
            Ink.symbol(name, size: narrow ? 12 : 15, in: icon, color: symbol)
        }
        if kind == .greet || active {
            Ink.sparkle(CGPoint(x: icon.minX, y: icon.minY + 3), narrow ? 2.4 : 3.4, color: symbol)
        }
        drawLabel(in: rect.offsetBy(dx: span/2, dy: 0), size: size, color: label)
        if chosen {
            let x = rect.maxX - (narrow ? 8 : 12)
            if skin == .ears {
                Ink.symbol("heart.fill", size: 8, in: CGRect(x:x-5,y:rect.minY-3,width:10,height:10), color:label)
            } else {
                Ink.sparkle(CGPoint(x:x, y:rect.minY+6), 4, color:label)
            }
        }
    }
}
