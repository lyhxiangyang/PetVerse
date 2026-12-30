import AppKit

/// A regular AppKit push button, including when Full Keyboard Access is off.
final class GuideButton: NSButton {
    override var acceptsFirstResponder: Bool { true }

    override func accessibilityPerformPress() -> Bool {
        guard isEnabled, !isHiddenOrHasHiddenAncestor, window != nil,
              let action, let card = target as? ProfileCard, card.onKeyboard != nil else { return false }
        return sendAction(action, to: card)
    }
}

extension ProfileCard {
    @objc private func openKeyboard(_ source: Any?) {
        guard let sender = source as? NSButton, keyboard === sender, sender.isEnabled else { return }
        onKeyboard?()
    }

    func handleGuideKey(_ event: NSEvent, in panel: NSWindow) -> Bool {
        guard mode == .help, let keyboard, event.type == .keyDown,
              event.modifierFlags.intersection([.command, .option, .control]).isEmpty else { return false }
        let buttons: [NSButton] = [confirm, keyboard, dismissButton]
        if event.keyCode == 48 {
            let index = buttons.firstIndex { panel.firstResponder === $0 } ?? 0
            let step = event.modifierFlags.contains(.shift) ? -1 : 1
            panel.makeFirstResponder(buttons[(index + step + buttons.count) % buttons.count])
            return true
        }
        if event.keyCode == 53 { onClose?(); return true }
        guard !event.modifierFlags.contains(.shift), [36, 49, 76].contains(event.keyCode),
              let button = buttons.first(where: { panel.firstResponder === $0 }) else { return false }
        if !event.isARepeat && button.isEnabled, let action = button.action {
            button.sendAction(action, to: button.target)
        }
        return true
    }

    private var leftWidth: CGFloat { singlePage ? bounds.width : bounds.midX }
    private var guideInk: NSColor { NSColor(hex: 0x3D3146) }
    private var guideMuted: NSColor { NSColor(hex: 0x604E49) }

    var guidePortrait: CGRect {
        if singlePage {
            return CGRect(x: min(bounds.width - 106, 212), y: 46, width: 34, height: 34)
        }
        return CGRect(x: leftWidth - 92, y: 30, width: 68, height: 68)
    }

    func makeGuide(_ speech: FrameworkSpeech) {
        let title = text("手势帮助", frame: CGRect(x: 84, y: 52, width: singlePage ? 106 : 132, height: 33),
                         size: 22, weight: .bold, color: guideInk, alignment: .left)
        title.font = BubbleStyle.cloud.font(for: title.stringValue, size: 23)
        if !singlePage {
            let summary = NSTextField(wrappingLabelWithString: speech.compact.replacingOccurrences(of: "。", with: "。\n"))
            summary.font = .systemFont(ofSize: 15, weight: .medium)
            summary.textColor = guideInk
            summary.frame = CGRect(x: 43, y: 126, width: leftWidth-80, height: 224)
            summary.preferredMaxLayoutWidth = summary.frame.width
            if summary.intrinsicContentSize.height > summary.frame.height {
                summary.stringValue = speech.compact
            }
            if summary.intrinsicContentSize.height > summary.frame.height {
                summary.font = .systemFont(ofSize: 14, weight: .medium)
            }
            addSubview(summary)
        }
        let rescue = "菜单栏  ›  找回桌宠"
        if !singlePage {
            text(rescue, frame: CGRect(x: 23, y: bounds.height-77, width: leftWidth-32, height: 22),
                 size: 12, weight: .medium, color: guideInk)
            let heading = text("使用说明", frame: CGRect(x: leftWidth+32, y: 49, width: 147, height: 33),
                               size: 21, weight: .semibold, color: guideInk, alignment: .left)
            heading.font = BubbleStyle.night.font(for: heading.stringValue, size: 22)
        }
        let button = GuideButton(title: "键盘操作…", target: self, action: #selector(openKeyboard(_:)))
        for control in [confirm, button, dismissButton] {
            control.setAccessibilityElement(true)
            control.setAccessibilityRole(.button)
        }
        button.setAccessibilityLabel(button.title)
        button.setAccessibilityHelp("用键盘聊天、触碰或玩耍")
        button.toolTip = button.accessibilityHelp()
        button.bezelStyle = .rounded
        button.focusRingType = .exterior
        button.frame = CGRect(x: singlePage ? 26 : leftWidth + 23, y: confirm.frame.minY + 2,
                              width: 120, height: 34)
        keyboard = button
        addSubview(button)
        let x: CGFloat = singlePage ? 31 : leftWidth+26
        let y: CGFloat = 92
        let details = NSScrollView(frame: CGRect(x: x, y: y, width: bounds.width-x-28, height: confirm.frame.minY-y-14))
        details.drawsBackground = false
        let paragraph = NSMutableParagraphStyle()
        paragraph.lineSpacing = 2
        paragraph.paragraphSpacing = 5
        paragraph.lineBreakStrategy = [.standard, .pushOut]
        var paragraphs: [String] = []
        var part = ""
        for char in speech.help {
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
        article.frame = CGRect(x: 0, y: 0, width: width, height: ceil(article.intrinsicContentSize.height) + 3)
        let page = GuidePage(frame: CGRect(x:0, y:0, width:width, height:article.frame.maxY))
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
        }
        Ink.photo(portrait, in: guidePortrait)
        let ribbon = NSBezierPath.polygon([(44,7),(68,7),(68,75),(56,65),(44,75)])
        ribbon.wash(NSColor(hex:0xDF6059), NSColor(hex:0xB74551))
        ribbon.pen(NSColor(hex:0xA33541),1)
        Ink.sparkle(CGPoint(x:56,y:41),7,color:NSColor(hex:0xFFECA7))
        if !singlePage {
            for (i, icon) in ["bubble.left.and.bubble.right", "hand.draw", "ellipsis.circle"].enumerated() {
                Ink.symbol(icon, size: 20, in: CGRect(x: 54 + CGFloat(i)*64, y: h-133, width: 36, height: 36),
                           color: guideMuted)
            }
        }
    }
}
