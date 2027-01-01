import AppKit

/// A standard alert only for an explicit attempt to quit with a pending
/// privacy edit. The application's termination delegate never calls this.
@MainActor
final class DeskQuitPrompt: NSObject, NSWindowDelegate {
    // Local to the alert. No keyboard monitor, application shortcut or
    // additional button. Keep Return on the first, non-destructive button.
    private final class CancelKeys: NSView {
        var cancel: (() -> Void)?
        override func performKeyEquivalent(with event: NSEvent) -> Bool {
            guard event.type == .keyDown, event.windowNumber == window?.windowNumber else { return false }
            let flags = event.modifierFlags.intersection([.command, .option, .control, .shift])
            guard (flags.isEmpty && event.keyCode == 53) ||
                    (flags == .command && event.charactersIgnoringModifiers == "w") else { return false }
            cancel?()
            return true
        }
    }

    let alert = NSAlert()
    private var cancelled = false

    override init() {
        super.init()
        alert.alertStyle = .warning
        alert.messageText = "这次更改还没保存。"
        alert.informativeText = "现在退出，重开时可能恢复之前的记忆和授权。"
        let stay = alert.addButton(withTitle: "暂不退出")
        let leave = alert.addButton(withTitle: "仍然退出")
        stay.keyEquivalent = "\r"
        stay.keyEquivalentModifierMask = []
        leave.keyEquivalent = ""
        leave.hasDestructiveAction = true
        let keys = CancelKeys(frame: .zero)
        keys.cancel = { [weak self] in self?.cancel() }
        keys.setAccessibilityElement(false)
        alert.accessoryView = keys
        alert.layout()
        alert.window.styleMask.insert(.closable)
        alert.window.delegate = self
        alert.window.initialFirstResponder = stay
    }

    func confirm(replay: ((NSAlert) -> NSApplication.ModalResponse)?) -> Bool {
        let result = replay?(alert) ?? alert.runModal()
        alert.window.delegate = nil
        return !cancelled && result == .alertSecondButtonReturn
    }

    func cancel() {
        cancelled = true
        if NSApp.modalWindow === alert.window { NSApp.abortModal() }
    }

    func windowShouldClose(_ sender: NSWindow) -> Bool {
        cancel()
        return false
    }
}
