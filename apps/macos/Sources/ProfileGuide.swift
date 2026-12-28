import AppKit

extension ProfileCard {
    private var leftWidth: CGFloat { singlePage ? bounds.width : bounds.midX }
    private var rowStep: CGFloat { compact ? 58 : 64 }
    private var rowsTop: CGFloat { 112 }
    private var guideInk: NSColor { NSColor(hex: 0x3D3146) }
    private var guideMuted: NSColor { NSColor(hex: 0x604E49) }
    private var tones: [NSColor] { [0xA94D59, 0x4B5397, 0x297362, 0x935820].map { NSColor(hex: $0) } }

    func makeGuide(_ copy: String) {
        let title = text("和我一起玩", frame: CGRect(x: 84, y: 52, width: 132, height: 33),
                         size: 22, weight: .bold, color: guideInk, alignment: .left)
        title.font = BubbleStyle.cloud.font(for: title.stringValue, size: 23)
        if !singlePage {
            for (i, gesture) in Self.gestures.enumerated() {
                let y = rowsTop + CGFloat(i)*rowStep
                text(gesture.1, frame: CGRect(x: 89, y: y, width: 128, height: 23),
                     size: 15, weight: .semibold, color: tones[i], alignment: .left)
                text(gesture.2, frame: CGRect(x: 89, y: y+24, width: leftWidth-103, height: 21),
                     size: 12.5, color: guideMuted, alignment: .left)
            }
        }
        let rescue = "找不到我时，点菜单栏的月亮，选择「找回桌宠」。"
        if !singlePage {
            text(rescue, frame: CGRect(x: 23, y: bounds.height-77, width: leftWidth-32, height: 22),
                 size: 12, weight: .medium, color: guideInk)
            let heading = text("手势小记", frame: CGRect(x: leftWidth+32, y: 49, width: 147, height: 33),
                               size: 21, weight: .semibold, color: guideInk, alignment: .left)
            heading.font = BubbleStyle.night.font(for: heading.stringValue, size: 22)
        }
        let x: CGFloat = singlePage ? 31 : leftWidth+26
        let y: CGFloat = 92
        let details = NSScrollView(frame: CGRect(x: x, y: y, width: bounds.width-x-28, height: confirm.frame.minY-y-14))
        details.drawsBackground = false
        let paragraph = NSMutableParagraphStyle()
        paragraph.lineSpacing = 2
        paragraph.paragraphSpacing = 5
        paragraph.lineBreakStrategy = [.standard, .pushOut]
        // Split only after complete sentences. Preserve numbers, punctuation
        // and all text supplied by external character packs.
        var paragraphs: [String] = []
        var part = ""
        for char in copy {
            part.append(char)
            if part.count >= 29 && "。！？".contains(char) {
                paragraphs.append(part)
                part = ""
            }
        }
        if !part.isEmpty { paragraphs.append(part) }
        if singlePage { paragraphs.append(rescue) }
        let article = NSTextField(wrappingLabelWithString: "")
        article.attributedStringValue = NSAttributedString(string: paragraphs.joined(separator: "\n"), attributes: [
            .font: NSFont.systemFont(ofSize: compact ? 12.5 : 13), .foregroundColor: guideInk, .paragraphStyle: paragraph
        ])
        let width = details.contentSize.width-8
        article.preferredMaxLayoutWidth = width
        let intro: CGFloat = singlePage ? 208 : 0
        article.frame = CGRect(x:0, y:intro, width:width, height:ceil(article.intrinsicContentSize.height)+3)
        let page = GuidePage(frame: CGRect(x:0, y:0, width:width, height:article.frame.maxY))
        if singlePage {
            for (i, gesture) in Self.gestures.enumerated() {
                let y = CGFloat(i)*52
                let mark = NSImageView(frame: CGRect(x:1, y:y, width:20, height:20))
                mark.image = NSImage(systemSymbolName: gesture.0, accessibilityDescription: nil)
                mark.contentTintColor = tones[i]
                page.addSubview(mark)
                page.text(gesture.1, frame: CGRect(x:27, y:y, width:width-27, height:21),
                          size:14, weight:.semibold, color:tones[i], alignment:.left)
                page.text(gesture.2, frame: CGRect(x:0, y:y+21, width:width, height:22),
                          size:12.5, color:guideMuted, alignment:.left)
            }
        }
        page.addSubview(article)
        details.documentView = page
        addSubview(details)
        if page.bounds.height > details.contentSize.height {
            addSubview(ReadingMargin(details))
        }
        guide = details
    }

    func drawGuide() {
        let w = bounds.width, h = bounds.height, c = bounds.midX
        let brown = NSColor(hex:0xAE8057)
        let cover = NSBezierPath.rounded(CGRect(x:3,y:38,width:w-6,height:h-42),15)
        cover.wash(NSColor(hex:0x896AAD), NSColor(hex:0x423562))
        cover.pen(NSColor(hex:0x3A2E50),1.5)
        for dy: CGFloat in [10,5,0] {
            let pages = NSBezierPath()
            pages.start(14,32+dy)
            if singlePage {
                pages.to(w-14,32+dy)
            } else {
                pages.bend(68,16+dy,c-45,13+dy,c,39+dy)
                pages.bend(c+57,14+dy,w-77,17+dy,w-14,32+dy)
            }
            pages.to(w-14,h-29+dy)
            if singlePage {
                pages.to(14,h-29+dy)
            } else {
                pages.bend(w-82,h-40+dy,c+66,h-42+dy,c,h-17+dy)
                pages.bend(c-70,h-42+dy,82,h-40+dy,14,h-29+dy)
            }
            pages.close()
            pages.wash(NSColor(hex:0xFFFDF5), NSColor(hex:dy == 0 ? 0xFFF3D8 : 0xF4D39B))
            pages.pen(brown,1.25)
        }
        if !singlePage {
            NSGradient(colors:[.clear, NSColor(hex:0x975A34,alpha:0.17), .clear])?.draw(
                in:CGRect(x:c-18,y:41,width:36,height:h-65), angle:0)
            let seam = NSBezierPath()
            seam.start(c,39)
            seam.to(c,h-17)
            seam.pen(brown,0.9)
            for y in stride(from: CGFloat(74), to: h-28, by:80) {
                let stitch = NSBezierPath()
                stitch.start(c-4,y)
                stitch.to(c+4,y-3)
                stitch.pen(NSColor(hex:0x925342),2.4)
            }
            for x in [c+143,c+153,c+163] { Ink.sparkle(CGPoint(x:x,y:62),x==c+153 ? 5 : 3,color:brown) }
            let top = NSBezierPath()
            top.start(c+33,82)
            top.to(w-37,82)
            top.pen(brown.withAlphaComponent(0.55),1)
            Ink.photo(portrait,in:CGRect(x:c-92,y:30,width:68,height:68))
        }
        let ribbon = NSBezierPath.polygon([(44,7),(68,7),(68,75),(56,65),(44,75)])
        ribbon.wash(NSColor(hex:0xDF6059), NSColor(hex:0xB74551))
        ribbon.pen(NSColor(hex:0xA33541),1)
        Ink.sparkle(CGPoint(x:56,y:41),7,color:NSColor(hex:0xFFECA7))
        guard !singlePage else { return }
        for (i, item) in Self.gestures.enumerated() {
            let center = CGPoint(x:59,y:rowsTop + rowStep*CGFloat(i) + 20)
            let side: CGFloat = 39
            let box = CGRect(x:center.x-side/2,y:center.y-side/2,width:side,height:side)
            Ink.oval(center,width:side,height:side,color:tones[i].withAlphaComponent(0.11))
            Ink.symbol(item.0, size:20, in:box, color:tones[i])
            let rule = NSBezierPath()
            rule.start(42,center.y+rowStep/2)
            rule.to(c-25,center.y+rowStep/2)
            rule.pen(brown.withAlphaComponent(0.5),0.9,dash:[1,4])
        }
    }
}
