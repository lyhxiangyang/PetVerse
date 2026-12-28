import AppKit

/// The only editable control in this version is the local nickname field.
final class ProfileCard: NSView, NSTextFieldDelegate {
    enum Mode { case adopt, rename, help }
    private static let gestures = [
        ("hand.point.up.left", "单击触摸", "看到小手时，轻点一下试试。"),
        ("bubble.left.and.bubble.right", "双击互动", "看看相伴天数、性格和近况，聊两句。"),
        ("arrow.up.and.down.and.arrow.left.and.right", "按住拖动", "斜上甩出会滑翔，碰到墙会抓稳爬下。"),
        ("ellipsis.circle", "右键菜单", "暂停、调整大小或切换动效。")
    ]
    let mode: Mode
    let nameField = NSTextField()
    let confirm: PetButton
    let dismissButton: PetButton
    var onSave: ((String) -> Bool)?
    var onClose: (() -> Void)?
    private let portrait: NSImage
    private let fieldFrame: CGRect
    private let heroBottom: CGFloat
    private let helpSpacing: CGFloat
    private var subtitle: NSTextField!
    private var introduction = ""
    private var saving = false
    private var editing = false { didSet { needsDisplay = true } }
    override var isFlipped: Bool { true }
    override var mouseDownCanMoveWindow: Bool { true }

    init(mode: Mode, name: String, art: Artwork, compact: Bool = false) {
        self.mode = mode
        portrait = art.portrait
        let nickname = art.pack.text(PV_TEXT_DEFAULT_NAME)
        let width: CGFloat = 408
        let hero: CGFloat = mode == .adopt ? (compact ? 158 : 230) : 118
        heroBottom = hero
        helpSpacing = compact ? 23 : 28
        let height: CGFloat = mode == .help ? (compact ? 448 : 506) :
            hero + (mode == .adopt ? 294 : 218)
        fieldFrame = CGRect(x: 32, y: hero + 88, width: width - 64, height: 44)
        let action: String
        switch mode {
        case .adopt: action = "领养" + art.pack.text(PV_TEXT_DISPLAY_NAME)
        case .rename: action = "保存新昵称"
        case .help: action = "知道了"
        }
        confirm = PetButton(action, style: .primary, frame: CGRect(
            x: 32, y: mode == .help ? height - 71 : hero + 146, width: width - 64, height: 46))
        dismissButton = PetButton(mode == .adopt ? "暂不领养，退出 PetVerse" : "关闭",
                                  style: .close, frame: CGRect(x: width - 45, y: 14, width: 30, height: 30))
        super.init(frame: CGRect(x: 0, y: 0, width: width, height: height))
        let brand = text("PetVerse", frame: CGRect(x: 45, y: 19, width: 98, height: 21),
                         size: 15, weight: .bold, color: Ink.accent, alignment: .left)
        brand.font = Ink.roundedFont(16, .bold)
        if mode == .help {
            text("和我一起玩", frame: CGRect(x: 32, y: 54, width: 230, height: 36),
                 size: 24, weight: .bold, alignment: .left)
            for (index, info) in Self.gestures.enumerated() {
                let y = 103 + CGFloat(index) * helpSpacing
                text(info.1, frame: CGRect(x: 65, y: y, width: 70, height: 22),
                     size: 14, weight: .semibold, alignment: .left)
                text(info.2, frame: CGRect(x: 136, y: y, width: 256, height: 22),
                     size: 13, color: Ink.secondary, alignment: .left)
            }
            let y = 110 + CGFloat(Self.gestures.count) * helpSpacing
            let details = NSScrollView(frame: CGRect(x: 32, y: y, width: width - 64, height: height - y - 112))
            details.drawsBackground = false
            details.hasVerticalScroller = true
            details.autohidesScrollers = true
            let body = NSTextField(wrappingLabelWithString: art.pack.text(PV_TEXT_HELP))
            body.font = .systemFont(ofSize: 14)
            body.textColor = Ink.secondary
            body.preferredMaxLayoutWidth = details.contentSize.width - 12
            body.frame.size = CGSize(width: body.preferredMaxLayoutWidth, height: body.intrinsicContentSize.height + 4)
            details.documentView = body
            addSubview(details)
            text("找不到我时，点菜单栏的月亮，选择「找回桌宠」。",
                 frame: CGRect(x: 20, y: height - 103, width: width - 40, height: 22),
                 size: 13, weight: .medium, color: Ink.accent)
        } else {
            let adopting = mode == .adopt
            introduction = adopting ? "借我一小块桌面，陪你一起看月亮吧。" : "换个叫法，我还是你熟悉的伙伴。"
            text(adopting ? "你好呀，我是" + nickname : "给我取个新名字",
                 frame: CGRect(x: 22, y: hero + 10, width: width - 44, height: 36),
                 size: adopting ? 25 : 22, weight: .bold)
            subtitle = text(introduction, frame: CGRect(x: 14, y: hero + 51, width: width - 28, height: 23),
                            size: 14, color: Ink.secondary)
            text("昵称", frame: CGRect(x: 47, y: fieldFrame.minY + 12, width: 48, height: 21),
                 size: 14, weight: .medium, color: Ink.secondary, alignment: .left)
            nameField.frame = CGRect(x: 106, y: fieldFrame.minY + 11, width: width - 152, height: 24)
            nameField.stringValue = adopting ? "" : name
            nameField.placeholderAttributedString = NSAttributedString(
                string: adopting ? nickname + "（可留空）" : "输入新昵称",
                attributes: [.foregroundColor: Ink.secondary, .font: NSFont.systemFont(ofSize: 15)])
            nameField.setAccessibilityLabel(adopting ? "昵称，留空使用" + nickname : "新昵称")
            nameField.font = .systemFont(ofSize: 15, weight: .medium)
            nameField.textColor = Ink.primary
            nameField.isBordered = false
            nameField.drawsBackground = false
            nameField.usesSingleLineMode = true
            nameField.lineBreakMode = .byTruncatingTail
            nameField.focusRingType = .none
            nameField.delegate = self
            nameField.target = self
            nameField.action = #selector(submit)
            addSubview(nameField)
            if adopting {
                for (index, info) in Self.gestures.enumerated() {
                    let center = gestureCenter(index)
                    text(info.1, frame: CGRect(x: center - 43, y: hero + 249, width: 86, height: 22),
                         size: 13, weight: .medium, color: Ink.secondary)
                }
            }
        }
        confirm.actionHandler = { [weak self] in self?.submit() }
        confirm.keyEquivalent = "\r"
        dismissButton.actionHandler = { [weak self] in self?.onClose?() }
        addSubview(confirm)
        addSubview(dismissButton)
        nameField.nextKeyView = confirm
        confirm.nextKeyView = dismissButton
        dismissButton.nextKeyView = mode == .help ? confirm : nameField
    }

    required init?(coder: NSCoder) { fatalError() }

    @objc private func submit() {
        guard mode != .help else { onClose?(); return }
        guard !saving, (nameField.currentEditor() as? NSTextView)?.hasMarkedText() != true else { return }
        let name = nameField.stringValue.trimmingCharacters(in: .whitespacesAndNewlines)
        if mode == .rename && name.isEmpty {
            showProblem("请先输入一个新昵称。")
            return
        }
        guard name.unicodeScalars.count <= 24,
              name.rangeOfCharacter(from: .controlCharacters) == nil else {
            showProblem("昵称最多 24 个字符，请去掉换行或特殊控制符。")
            return
        }
        saving = true
        if onSave?(name) != true {
            saving = false
            showProblem("没能保存昵称，请检查磁盘空间后重试。")
        }
    }

    private func showProblem(_ text: String) {
        subtitle.stringValue = text
        subtitle.textColor = Ink.error
        window?.makeFirstResponder(nameField)
        if let subtitle { NSAccessibility.post(element: subtitle, notification: .valueChanged) }
    }

    func controlTextDidBeginEditing(_ obj: Notification) { editing = true }
    func controlTextDidEndEditing(_ obj: Notification) { editing = false }
    func controlTextDidChange(_ obj: Notification) {
        if subtitle.stringValue != introduction {
            subtitle.stringValue = introduction
            subtitle.textColor = Ink.secondary
        }
    }

    private func gestureCenter(_ index: Int) -> CGFloat { 72 + CGFloat(index) * 88 }

    override func draw(_ dirtyRect: NSRect) {
        let shape = NSBezierPath.rounded(bounds.insetBy(dx: 1, dy: 1), 30)
        shape.paint(Ink.cream)
        NSGraphicsContext.saveGraphicsState()
        shape.addClip()
        NSGradient(starting: Ink.mist, ending: Ink.cream)?
            .draw(in: CGRect(x: 0, y: 0, width: bounds.width, height: heroBottom + 12), angle: 90)
        if mode == .help {
            Ink.photo(portrait, in: CGRect(x: 264, y: 23, width: 74, height: 74))
            for (index, info) in Self.gestures.enumerated() {
                let rect = CGRect(x: 30, y: 101 + CGFloat(index) * helpSpacing, width: 22, height: 22)
                Ink.symbol(info.0, size: 16, weight: .medium, in: rect, color: Ink.accent)
            }
        } else {
            drawSky()
            let highContrast = NSWorkspace.shared.accessibilityDisplayShouldIncreaseContrast
            let field = NSBezierPath.rounded(fieldFrame, 14)
            field.paint(Ink.paper)
            field.outline(editing || highContrast ? Ink.accent : Ink.edge, width: editing ? 2 : 1)
            Ink.edge.setFill()
            CGRect(x: 92, y: fieldFrame.minY + 12, width: 1, height: 20).fill()
            if mode == .adopt {
                for (index, info) in Self.gestures.enumerated() {
                    let rect = CGRect(x: gestureCenter(index) - 14, y: heroBottom + 213, width: 28, height: 28)
                    Ink.symbol(info.0, size: 18, weight: .medium, in: rect, color: Ink.accent)
                }
            }
        }
        NSGraphicsContext.restoreGraphicsState()
        shape.outline(NSWorkspace.shared.accessibilityDisplayShouldIncreaseContrast ? Ink.primary : Ink.edge)
        NSBezierPath.rounded(bounds.insetBy(dx: 2.5, dy: 2.5), 29).outline(.white.withAlphaComponent(0.37))
        Ink.symbol("moon.stars.fill", size: 16, in: CGRect(x: 18, y: 18, width: 22, height: 22), color: Ink.accent)
    }

    /// A thin orbit joins the glints in the fur to the little gold tail star.
    private func drawSky() {
        let compact = mode == .rename
        let height: CGFloat = heroBottom - (compact ? 25 : 24)
        let cx = bounds.midX
        let ground = heroBottom - 4
        let orbit = NSBezierPath(ovalIn: CGRect(x: cx - height * 0.76, y: ground - height * 0.5,
                                                width: height * 1.52, height: height * 0.4))
        var tilt = AffineTransform()
        tilt.translate(x: cx, y: ground - height * 0.3)
        tilt.rotate(byDegrees: -13)
        tilt.translate(x: -cx, y: -(ground - height * 0.3))
        orbit.transform(using: tilt)
        orbit.outline(Ink.gold.withAlphaComponent(0.62), width: 1.2)
        let stars: [(CGFloat, CGFloat, CGFloat)] = [
            (-0.67, 0.59, 0.052), (-0.55, 0.72, 0.024), (0.54, 0.77, 0.047),
            (0.74, 0.69, 0.025), (0.64, 0.21, 0.036), (-0.54, 0.03, 0.025),
            (0.37, 0.95, 0.019), (-0.81, 0.38, 0.022)
        ]
        for (index, star) in stars.enumerated() {
            let center = CGPoint(x: cx + star.0 * height, y: ground - star.1 * height)
            Ink.sparkle(center, star.2 * height, color: index % 3 == 1 ? Ink.accent.withAlphaComponent(0.42) : Ink.gold)
        }
        for (x, y) in [(-0.51, 0.48), (0.80, 0.52), (0.61, 0.67), (-0.72, 0.27), (0.52, 0.12)] {
            Ink.oval(CGPoint(x: cx + x * height, y: ground - y * height), width: 4, height: 4, color: Ink.gold)
        }
        NSGraphicsContext.saveGraphicsState()
        let shadow = NSShadow()
        shadow.shadowColor = NSColor(hex: 0x5D3A91, alpha: 0.22)
        shadow.shadowOffset = .zero
        shadow.shadowBlurRadius = 11
        shadow.set()
        Ink.oval(CGPoint(x: cx + 3, y: ground - 2), width: height * 0.81, height: 9,
                 color: NSColor(hex: 0x9274BD, alpha: 0.17))
        NSGraphicsContext.restoreGraphicsState()
        Ink.photo(portrait, in: CGRect(x: cx - height / 2, y: ground - height, width: height, height: height))
    }
}
