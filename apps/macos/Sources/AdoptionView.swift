import AppKit

/// Product choices are closed over fixed bundle locations, never a user-supplied path.
enum Builtin: String, CaseIterable {
    case starmoon = "fb6c7cf4-b606-4283-8bf0-b0661dcdba05"
    case qingya = "75e07656-3743-44e9-9d76-f0a1153be1d3"

    var directory: String { self == .starmoon ? "starmoon" : "qingya" }
}

struct AdoptionPortrait {
    let role: Builtin
    let name: String
    let nickname: String
    let image: NSImage
}

final class AdoptionView: NSView, NSTextFieldDelegate {
    let cards: [AdoptionButton]
    let nameField = NSTextField()
    let confirm = AdoptionButton(.confirm)
    let dismiss = AdoptionButton(.dismiss)
    let compact: Bool
    private let field: CGRect
    private let note = NSTextField(labelWithString: "领养后暂时不能更换伙伴")
    private let error = NSTextField(labelWithString: "")
    private(set) var selected: AdoptionPortrait?
    private var saving = false
    var onAdopt: ((Builtin, String) throws -> Void)?
    var onCancel: (() -> Void)?

    override var isFlipped: Bool { true }
    override var mouseDownCanMoveWindow: Bool { true }
    var problem: String { error.stringValue }
    var controls: [NSView] { cards + [nameField, confirm, dismiss] }

    init(choices: [AdoptionPortrait], available: CGSize) {
        let small = available.width < 500 || available.height < 488
        compact = small
        let width: CGFloat = small ? min(350, max(296, available.width)) : 500
        let height: CGFloat = small ? 406 : 488
        let margin: CGFloat = small ? 14 : 24
        let gap: CGFloat = small ? 6 : 10
        let cardWidth = floor((width - margin * 2 - gap) / 2)
        let inputX: CGFloat = small ? 99 : 126
        field = CGRect(x: inputX, y: small ? 252 : 326, width: width - inputX - margin - 2,
                       height: small ? 36 : 40)
        cards = choices.map { AdoptionButton(.portrait($0)) }
        super.init(frame: CGRect(x: 0, y: 0, width: width, height: height))
        let brand = text("PetVerse", frame: CGRect(x: width/2-35, y: small ? 11 : 16, width: 90, height: 19),
                         size: 14, weight: .bold, color: Ink.accent)
        brand.font = Ink.roundedFont(14, .bold)
        let heading = text("选一位桌面伙伴", frame: CGRect(x: 0, y: small ? 33 : 40, width: width, height: 33),
                           size: small ? 22 : 25, weight: .bold)
        heading.font = Ink.roundedFont(small ? 22 : 25, .bold)

        for (i, button) in cards.enumerated() {
            button.frame = CGRect(x: margin + CGFloat(i) * (cardWidth + gap), y: small ? 70 : 84,
                                  width: cardWidth, height: small ? 172 : 226)
            button.compact = small
            button.target = self
            button.action = #selector(pick(_:))
            button.setAccessibilityLabel(choices[i].name + "，" + button.caption)
            addSubview(button)
        }
        let label = CGRect(x: margin, y: field.midY - 10, width: field.minX - margin - 2, height: 20)
        text("昵称（选填）", frame: label, size: small ? 13 : 15, weight: .medium,
             alignment: .left)
        nameField.frame = field.insetBy(dx: 11, dy: (field.height - 22) / 2)
        nameField.font = .systemFont(ofSize: small ? 14 : 15)
        nameField.textColor = Ink.primary
        nameField.isBordered = false
        nameField.drawsBackground = false
        nameField.focusRingType = .none
        nameField.usesSingleLineMode = true
        nameField.cell?.sendsActionOnEndEditing = false
        nameField.lineBreakMode = .byTruncatingTail
        nameField.delegate = self
        nameField.target = self
        nameField.action = #selector(submit)
        addSubview(nameField)
        for label in [note, error] {
            label.alignment = .center
            label.font = .systemFont(ofSize: 13, weight: .medium)
            label.textColor = label === note ? Ink.secondary : Ink.error
            addSubview(label)
        }
        confirm.frame = CGRect(x: margin + 2, y: small ? 340 : 414, width: width - 2 * margin - 4,
                               height: small ? 46 : 50)
        confirm.target = self
        confirm.action = #selector(submit)
        dismiss.frame = CGRect(x: width - (small ? 43 : 51), y: small ? 9 : 13, width: 30, height: 30)
        dismiss.target = self
        dismiss.action = #selector(cancel)
        for button in [confirm, dismiss] { addSubview(button) }
        for (i, view) in controls.enumerated() { view.nextKeyView = controls[(i+1) % controls.count] }
        updateSelection()
    }

    required init?(coder: NSCoder) { fatalError() }

    private func updateSelection() {
        let choice = selected?.role
        for button in cards {
            button.selection = choice
            button.setAccessibilityValue(button.chosen ? "已选择" : "未选择")
        }
        let hint = selected.map { "留空就叫「\($0.nickname)」" } ?? "可留空，使用伙伴原名"
        nameField.placeholderAttributedString = NSAttributedString(string: hint, attributes: [
            .foregroundColor: Ink.secondary, .font: NSFont.systemFont(ofSize: compact ? 13 : 14)
        ])
        nameField.setAccessibilityLabel("昵称，选填，" + hint)
        confirm.title = selected.map { "领养" + $0.nickname } ?? "确认领养"
        confirm.setAccessibilityLabel(confirm.title)
        confirm.selection = choice
        confirm.isEnabled = choice != nil && !saving
        showProblem("")
    }

    private func showProblem(_ message: String) {
        error.stringValue = message
        error.isHidden = message.isEmpty
        let center = (field.maxY + confirm.frame.minY) / 2
        let row = CGRect(x: 6, y: center - 9, width: bounds.width - 12, height: 19)
        note.frame = row.offsetBy(dx: 0, dy: message.isEmpty ? 0 : 10)
        error.frame = row.offsetBy(dx: 0, dy: -10)
        error.toolTip = message
        needsDisplay = true
        if !message.isEmpty { NSAccessibility.post(element: error, notification: .valueChanged) }
    }

    @objc private func pick(_ sender: AdoptionButton) {
        guard !saving, case .portrait(let portrait) = sender.kind else { return }
        selected = portrait
        updateSelection()
    }

    func restore(from old: AdoptionView) {
        selected = old.selected
        nameField.stringValue = old.nameField.stringValue
        updateSelection()
        if !old.problem.isEmpty { showProblem(old.problem) }
    }

    @objc private func cancel() { if !saving { onCancel?() } }

    @objc private func submit() {
        guard !saving, let selected, let onAdopt, confirm.isEnabled,
              (nameField.currentEditor() as? NSTextView)?.hasMarkedText() != true else { return }
        let input = nameField.currentEditor()?.string ?? nameField.stringValue
        let name = input.trimmingCharacters(in: .whitespacesAndNewlines)
        guard name.unicodeScalars.count <= 24, name.rangeOfCharacter(from: .controlCharacters) == nil else {
            showProblem("限 24 个字符，请移除换行和控制符。")
            window?.makeFirstResponder(nameField)
            return
        }
        saving = true
        confirm.isEnabled = false
        do {
            try onAdopt(selected.role, name)
        } catch {
            saving = false
            confirm.isEnabled = true
            showProblem(error.localizedDescription)
        }
    }

    // Keep text editing, including arrow keys and marked text, in AppKit's field editor.
    func handle(_ event: NSEvent, in panel: NSWindow) -> Bool {
        guard event.modifierFlags.intersection([.command, .option, .control]).isEmpty else { return false }
        switch event.keyCode {
        case 48:
            let order = controls.filter { ($0 as? NSControl)?.isEnabled != false }
            let from = order.firstIndex { panel.firstResponder === $0 ||
                ($0 === nameField && nameField.currentEditor() != nil) }
            let back = event.modifierFlags.contains(.shift)
            let index = (from ?? (back ? 0 : -1)) + (back ? -1 : 1)
            panel.makeFirstResponder(order[(index + order.count) % order.count])
        case 36, 49, 76:
            // Tab moves focus independently of selection. Return on a card must
            // only pick that card, even if the same card is already selected.
            if let button = panel.firstResponder as? AdoptionButton {
                if !event.isARepeat { button.performClick(nil) }
            } else if event.keyCode == 49 {
                return false // A space in the nickname belongs to the field editor.
            } else if !event.isARepeat, let focus = panel.firstResponder,
                      focus === nameField || focus === nameField.currentEditor() {
                submit()
            }
        default: return false
        }
        return true
    }

    func controlTextDidBeginEditing(_ obj: Notification) { needsDisplay = true }
    func controlTextDidEndEditing(_ obj: Notification) { needsDisplay = true }
    func controlTextDidChange(_ obj: Notification) { if !problem.isEmpty { showProblem("") } }

    override func draw(_ dirtyRect: NSRect) {
        let paper = NSBezierPath.rounded(bounds.insetBy(dx: 1, dy: 1), compact ? 21 : 26)
        paper.paint(NSColor.pair(0xFFF9EF, 0x29233A))
        paper.pen(NSColor.pair(0xDBCCBA, 0x695C7D), 1.25)
        Ink.symbol("pawprint.fill", size: 14, in: CGRect(x: bounds.midX - 45, y: compact ? 11 : 16,
                                                       width: 18, height: 19), color: Ink.accent)
        let box = NSBezierPath.rounded(field, 11)
        box.paint(Ink.paper)
        let editing = nameField.currentEditor() != nil
        let contrast = NSWorkspace.shared.accessibilityDisplayShouldIncreaseContrast
        box.pen(editing || contrast ? Ink.accent : NSColor.pair(0xC9BFD0, 0x9C8FB2), editing ? 2.2 : 1.2)
    }
}
