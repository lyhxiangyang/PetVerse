import AppKit

/// Explicit inspection only. Neither identifier is reused as a menu title,
/// a tooltip on the pet, an accessibility announcement or a window title.
final class IdentityCard: NSView {
    private let portrait: NSImage
    private let gold = NSColor(hex: 0xFFE5A8)
    private let sky = NSColor(hex: 0xC4DEFF)
    private let hero: CGFloat
    private let rowHeight: CGFloat
    let closeButton = PetButton("关闭身份卡", style: .close, frame: .zero)
    private(set) var values: [NSTextField] = []
    private(set) var copyButtons: [NSButton] = []
    private(set) var nameLabel = NSTextField(labelWithString: "")
    private let receipt = NSTextField(labelWithString: "")
    var onClose: (() -> Void)?
    var onCopy: ((String) -> Bool)?
    override var isFlipped: Bool { true }
    override var mouseDownCanMoveWindow: Bool { true }

    init(name: String, identity: CompanionIdentity, portrait: NSImage, available: CGSize, simulated: Bool) {
        self.portrait = portrait
        let width = min(428, max(292, floor(available.width - 12)))
        hero = available.height < 480 ? 158 : 192
        rowHeight = width < 380 ? 98 : 84
        let height = hero + rowHeight * 2 + 48
        super.init(frame: CGRect(x: 0, y: 0, width: width, height: height))
        setAccessibilityRole(.group)
        setAccessibilityLabel("伙伴身份卡")
        text(simulated ? "伙伴身份卡  ·  模拟身份" : "伙伴身份卡",
             frame: CGRect(x: 26, y: 19, width: width - 86, height: 22), size: 14, weight: .semibold,
             color: gold, alignment: .left)
        closeButton.skin = .night
        closeButton.frame = CGRect(x: width-53, y: 14, width: 32, height: 32)
        closeButton.actionHandler = { [weak self] in self?.onClose?() }
        addSubview(closeButton)

        nameLabel = text(name, frame: CGRect(x: 24, y: hero-44, width: width-48, height: 36),
                         size: 24, weight: .bold, color: .white)
        nameLabel.toolTip = name
        nameLabel.setAccessibilityLabel("昵称")
        nameLabel.setAccessibilityValue(name)

        let rows = [("伙伴编号", "每次领养独有", identity.instanceID),
                    ("角色包编号", "同一角色包共用", identity.packID)]
        for (index, row) in rows.enumerated() {
            let y = hero + CGFloat(index)*rowHeight
            let label = text(row.0 + "  ·  " + row.1, frame: CGRect(x: 28, y: y+13, width: width-126, height: 20),
                             size: width < 340 ? 12 : 13, weight: .medium,
                             color: index == 0 ? gold : sky, alignment: .left)
            label.setAccessibilityLabel(row.0 + "，" + row.1)
            let value = NSTextField(wrappingLabelWithString: row.2)
            value.isEditable = false
            value.isSelectable = true
            let font = NSFont.monospacedSystemFont(ofSize: width < 380 ? 13.5 : 14, weight: .medium)
            value.font = font
            value.textColor = .white
            value.lineBreakMode = .byWordWrapping
            // Keep the final UUID group on a single line without adding a
            // newline to either the selectable string or its accessibility value.
            let prefix = String(row.2.prefix(24)) as NSString
            let lineWidth = width < 380 ? ceil(prefix.size(withAttributes: [.font: font]).width) + 5 : width-56
            value.frame = CGRect(x: 28, y: y+40, width: lineWidth, height: rowHeight-50)
            value.preferredMaxLayoutWidth = value.frame.width
            value.setAccessibilityLabel(row.0)
            value.setAccessibilityValue(row.2)
            values.append(value)
            addSubview(value)

            let button = NSButton(title: "复制", target: self, action: #selector(copyValue(_:)))
            button.frame = CGRect(x: width-89, y: y+7, width: 63, height: 28)
            button.appearance = NSAppearance(named: .darkAqua)
            button.bezelStyle = .rounded
            button.controlSize = .small
            button.tag = index
            button.setAccessibilityLabel("复制" + row.0)
            copyButtons.append(button)
            addSubview(button)
        }
        receipt.frame = CGRect(x: 22, y: height-39, width: width-44, height: 22)
        receipt.alignment = .center
        receipt.textColor = sky
        receipt.font = .systemFont(ofSize: 12, weight: .medium)
        receipt.stringValue = "个人档案仅保存在这台 Mac 上"
        addSubview(receipt)
        let controls: [NSView] = [copyButtons[0], values[0], copyButtons[1], values[1], closeButton]
        for (index, control) in controls.enumerated() { control.nextKeyView = controls[(index+1) % controls.count] }
    }

    required init?(coder: NSCoder) { fatalError() }

    @objc private func copyValue(_ sender: NSButton) {
        let index = sender.tag
        guard copyButtons.indices.contains(index), copyButtons[index] === sender,
              let success = onCopy?(values[index].stringValue) else { return }
        receipt.stringValue = success ? (index == 0 ? "已复制伙伴编号" : "已复制角色包编号") : "未能复制，请重试"
        NSAccessibility.post(element: receipt, notification: .valueChanged)
    }

    override func draw(_ dirtyRect: NSRect) {
        let w = bounds.width, c = bounds.midX
        let shell = NSBezierPath.rounded(bounds.insetBy(dx: 3, dy: 3), 24)
        shell.wash(NSColor(hex: 0x242D59), NSColor(hex: 0x101C39))
        shell.pen(NSColor(hex: 0xEAC98B), 1.6)
        NSBezierPath.rounded(bounds.insetBy(dx: 9, dy: 9), 19).pen(sky.withAlphaComponent(0.29), 0.8)
        let side = hero-88, center = CGPoint(x: c, y: 40+side/2)
        let image = CGRect(x: c-side/2, y: 40, width: side, height: side)
        NSGradient(starting: NSColor(hex: 0x898AFE, alpha: 0.6), ending: .clear)?
            .draw(fromCenter: center, radius: 0, toCenter: center, radius: side*0.86, options: [])
        for right in [false, true] {
            let points: [(CGFloat, CGFloat)] = right
                ? [(0.69,0.39),(0.76,0.56),(0.85,0.45),(0.91,0.57)]
                : [(0.08,0.55),(0.15,0.43),(0.23,0.56),(0.30,0.46)]
            let path = NSBezierPath()
            for (i, point) in points.enumerated() {
                let p = CGPoint(x: point.0*w, y: point.1*hero)
                if i == 0 { path.move(to: p) } else { path.line(to: p) }
                Ink.sparkle(p, i == 1 ? 5.5 : 3.3, color: i == 1 ? gold : sky)
            }
            path.pen(sky.withAlphaComponent(0.52), 0.9)
        }
        Ornament.moon(w*0.80, hero*0.32, radius: 10)
        for inset: CGFloat in [-6, -1] {
            NSBezierPath(ovalIn: image.insetBy(dx: inset, dy: inset)).pen(gold, 1, dash: inset == -6 ? [1,5] : [])
        }
        Ink.photo(portrait, in: image)
        for row in 0...1 {
            let box = NSBezierPath.rounded(CGRect(x: 17, y: hero+CGFloat(row)*rowHeight,
                                                  width: w-34, height: rowHeight-6), 13)
            box.paint(NSColor(hex: 0x0B1533, alpha: 0.68))
            box.pen((row == 0 ? gold : sky).withAlphaComponent(0.35), 0.9)
        }
    }
}
