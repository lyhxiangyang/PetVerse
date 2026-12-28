import AppKit

/// The only editable control in this version is the local nickname field.
final class ProfileCard: NSView, NSTextFieldDelegate {
    enum Mode { case adopt, rename, help }
    static let gestures = [
        ("hand.point.up.left", "单击触摸", "看到小手时，轻点一下试试。"),
        ("bubble.left.and.bubble.right", "双击互动", "看看相伴天数、性格和近况，聊两句。"),
        ("arrow.up.and.down.and.arrow.left.and.right", "按住拖动", "斜上甩出会滑翔，碰到墙会抓稳爬下。"),
        ("ellipsis.circle", "右键菜单", "暂停、调整大小或切换动效。")
    ]
    let mode: Mode
    let nameField = NSTextField()
    var guide: NSScrollView?
    let confirm: PetButton
    let dismissButton: PetButton
    var onSave: ((String) -> Bool)?
    var onClose: (() -> Void)?
    let portrait: NSImage
    let fieldFrame: CGRect
    let heroBottom: CGFloat
    let compact: Bool
    var singlePage: Bool { bounds.width < 628 }
    private var subtitle: NSTextField!
    private var introduction = ""
    private var saving = false
    private var editing = false { didSet { needsDisplay = true } }
    private var captionColor: NSColor { mode == .adopt ? NSColor(hex: 0x695067) : NSColor(hex: 0x72503C) }
    override var isFlipped: Bool { true }
    override var mouseDownCanMoveWindow: Bool { true }

    init(mode: Mode, name: String, art: Artwork, compact: Bool = false, availableWidth: CGFloat = 636) {
        self.mode = mode
        self.compact = compact
        portrait = art.portrait
        let nickname = art.pack.text(PV_TEXT_DEFAULT_NAME)
        let width = min(max(300, availableWidth), mode == .help ? 636 : 408)
        let hero: CGFloat = compact ? 156 : 225
        heroBottom = hero
        let height: CGFloat
        let action: String
        let actionRect: CGRect
        let closeRect: CGRect
        let skin: BubbleStyle
        switch mode {
        case .adopt:
            height = hero + 294
            action = "领养" + art.pack.text(PV_TEXT_DISPLAY_NAME)
            actionRect = CGRect(x: 36, y: hero + 145, width: width - 72, height: 49)
            closeRect = CGRect(x: width - 54, y: 69, width: 28, height: 28)
            fieldFrame = CGRect(x: 36, y: hero + 86, width: width - 72, height: 44)
            skin = .night
        case .rename:
            height = 274
            action = "保存新昵称"
            actionRect = CGRect(x: width - 182, y: 196, width: 148, height: 44)
            closeRect = CGRect(x: width - 55, y: 32, width: 28, height: 28)
            fieldFrame = CGRect(x: 58, y: 114, width: width - 94, height: 44)
            skin = .note
        case .help:
            height = compact ? 446 : 478
            action = "知道了"
            actionRect = CGRect(x: (width * (width < 628 ? 0.5 : 0.75)).rounded() - 66, y: height - 83,
                                width: 132, height: 38)
            closeRect = CGRect(x: width - 58, y: 46, width: 28, height: 28)
            fieldFrame = .zero
            skin = .mist
        }
        confirm = PetButton(action, style: .primary(mode), frame: actionRect)
        confirm.skin = skin
        dismissButton = PetButton(mode == .adopt ? "暂不领养，退出 PetVerse" : "关闭", style: .close, frame: closeRect)
        dismissButton.skin = skin
        super.init(frame: CGRect(x: 0, y: 0, width: width, height: height))
        switch mode {
        case .adopt, .rename:
            let adopting = mode == .adopt
            let title: NSTextField
            if adopting {
                let brand = text("PetVerse", frame: CGRect(x: 0, y: 24, width: width, height: 21),
                                 size: 14, weight: .bold, color: NSColor(hex: 0xFFE8AE))
                brand.font = Ink.roundedFont(15, .bold)
                let greeting = "你好呀，我是" + nickname
                title = text(greeting, frame: CGRect(x: 24, y: hero + 9, width: width - 48, height: 36),
                             size: 24, weight: .bold, color: NSColor(hex: 0x422D5D))
                title.font = BubbleStyle.cloud.font(for: greeting, size: 25)
                introduction = "借我一小块桌面，陪你一起看月亮吧。"
                for (i, info) in Self.gestures.enumerated() {
                    text(info.1, frame: CGRect(x: gestureCenter(i)-34, y: hero + 243, width: 68, height: 21),
                         size: 13, weight: .medium, color: captionColor)
                }
            } else {
                let left: CGFloat = width < 360 ? 110 : 144
                title = text("给我取个新名字", frame: CGRect(x: left, y: 60, width: width-left-30, height: 36),
                             size: 22, weight: .semibold, color: NSColor(hex: 0x225D58), alignment: .left)
                title.font = BubbleStyle.note.font(for: title.stringValue, size: width < 360 ? 20 : 25)
                introduction = "换个叫法，我还是你熟悉的伙伴。"
            }
            title.toolTip = title.stringValue
            let subtitleRect = CGRect(x: 14, y: adopting ? hero + 49 : 165, width: width - 28, height: 23)
            subtitle = text(introduction, frame: subtitleRect, size: 14, color: captionColor)
            text("昵称", frame: CGRect(x: fieldFrame.minX+13, y: fieldFrame.minY+12, width: 38, height: 21),
                 size: 14, weight: .medium, color: captionColor, alignment: .left)
            nameField.frame = CGRect(x: fieldFrame.minX+74, y: fieldFrame.minY+11, width: fieldFrame.width-88, height: 24)
            nameField.stringValue = adopting ? "" : name
            nameField.placeholderAttributedString = NSAttributedString(
                string: adopting ? nickname + "（可留空）" : "输入新昵称",
                attributes: [.foregroundColor: captionColor, .font: NSFont.systemFont(ofSize: 15)])
            nameField.setAccessibilityLabel(adopting ? "昵称，留空使用" + nickname : "新昵称")
            nameField.font = .systemFont(ofSize: 15, weight: .medium)
            nameField.textColor = NSColor(hex: 0x322B40)
            nameField.isBordered = false
            nameField.drawsBackground = false
            nameField.usesSingleLineMode = true
            nameField.lineBreakMode = .byTruncatingTail
            nameField.focusRingType = .none
            nameField.delegate = self
            nameField.target = self
            nameField.action = #selector(submit)
            addSubview(nameField)
        case .help:
            makeGuide(art.pack.text(PV_TEXT_HELP))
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

    override func draw(_ dirtyRect: NSRect) {
        switch mode {
        case .adopt: drawTheatre()
        case .rename: drawTag()
        case .help: drawGuide(); return
        }
        let accent = NSColor(hex: mode == .adopt ? 0x694082 : 0x33756B)
        let border = NSColor(hex: mode == .adopt ? 0xD7B280 : 0xBA9367)
        let field = NSBezierPath.rounded(fieldFrame, mode == .adopt ? 14 : 4)
        field.paint(NSColor(hex: 0xFFFEFA))
        field.pen(editing || NSWorkspace.shared.accessibilityDisplayShouldIncreaseContrast ? accent : border,
                  editing ? 2.2 : 1.2)
        let divider = NSBezierPath()
        divider.start(fieldFrame.minX+58, fieldFrame.minY+10)
        divider.to(fieldFrame.minX+58, fieldFrame.maxY-10)
        divider.pen(border, 1)
    }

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
        subtitle.textColor = NSColor(hex: 0xAD2645)
        window?.makeFirstResponder(nameField)
        if let subtitle { NSAccessibility.post(element: subtitle, notification: .valueChanged) }
    }

    func controlTextDidBeginEditing(_ obj: Notification) { editing = true }
    func controlTextDidEndEditing(_ obj: Notification) { editing = false }
    func controlTextDidChange(_ obj: Notification) {
        if subtitle.stringValue != introduction {
            subtitle.stringValue = introduction
            subtitle.textColor = captionColor
        }
    }

}
