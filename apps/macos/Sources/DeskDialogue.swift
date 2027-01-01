import AppKit

extension Engine {
    func deskText(_ field: UInt32, token: UInt64 = 0, item: UInt32 = 0) -> String {
        readString { pv_desktop_text(handle, epoch, token, field, item, $0, $1) }
    }

    func deskLine(_ state: PvDesktopState) -> ProactiveLine? {
        guard state.token != 0, let style = BubbleStyle(code: state.bubble) else { return nil }
        let text = deskText(PV_DESK_LINE, token: state.token)
        let options = state.has(PV_DESK_CHOICES) ? [PV_DESK_LABEL_A, PV_DESK_LABEL_B].map {
            deskText($0, token: state.token)
        } : []
        guard !text.isEmpty, !options.contains("") else { return nil }
        return ProactiveLine(id: state.scene, style: style, text: text, options: options, reply: nil)
    }
}

/// Contextual dialogue reuses the six native skins and controls. A mouse
/// double-click cannot take keyboard focus. Explicit keyboard and accessibility
/// requests can navigate this panel without activating the application.
@MainActor
final class DeskDialogue {
    private unowned let app: DesktopController
    private var engine: Engine { app.engine }
    private var requested: UInt64?
    private var keyboard = false
    private var shown: UInt64?
    private(set) var panel: ProactivePanel?
    var view: ProactiveView? { panel?.contentView as? ProactiveView }

    init(_ app: DesktopController) { self.app = app }

    func talk(keyboard: Bool) -> Bool {
        guard let current = app.desk.state, !current.has(PV_DESK_HIDE) else { return false }
        if current.token == 0 {
            guard current.has(PV_DESK_CONTEXT), engine.desk(PV_DESK_TALK) == PV_PACK_OK else { return false }
        }
        guard let ticket = app.desk.state?.token, ticket != 0 else { return false }
        requested = ticket
        self.keyboard = keyboard
        return true
    }

    private func detach() {
        guard let window = panel else { return }
        view?.revoke()
        panel = nil
        shown = nil
        window.onHidden = nil
        window.onResign = nil
        window.onDismiss = nil
        window.onQuit = nil
        window.orderOut(nil)
        window.contentView = nil
    }

    func dismiss(reset: Bool = false) {
        let old = shown ?? requested
        detach()
        requested = nil
        keyboard = false
        if !reset, let old, app.desk.state?.token == old { engine.desk(PV_DESK_DISMISS, token: old) }
    }

    private func consume(_ op: UInt32, _ ticket: UInt64) {
        guard ticket == shown, !app.dormant else { return }
        let explicit = requested == ticket
        guard app.settleProactive(sync: false), app.desk.state?.token == ticket else {
            app.render()
            return
        }
        let code = engine.desk(op, token: ticket)
        if code == PV_LIFE_STORAGE && shown == ticket { dismiss() }
        if code == PV_PACK_OK, explicit, let reply = app.desk.state?.token, reply != 0 { requested = reply }
        app.render()
    }

    func reconcile(contrast: () -> Bool) {
        guard let state = app.desk.state, state.token != 0 else {
            if panel != nil || requested != nil { dismiss(reset: true) }
            return
        }
        let ticket = state.token, epoch = engine.epoch
        let manual = requested == ticket
        guard !app.dormant, !app.pet.withdrawn, app.proactive.panel == nil,
              manual || engine.proactive.enabled, let area = app.display?.usable else {
            reject(ticket)
            return
        }
        if shown == ticket, let panel, panel.manual == (manual && keyboard),
           let view, let placement = ProactiveView.layout(invitation: !view.choices.isEmpty,
                                                          pet: app.panel.frame, in: area),
           placement.rect == panel.frame && placement.tailX == view.placement.tailX &&
           placement.above == view.placement.above { return }
        guard let line = engine.deskLine(state),
              let next = ProactiveView(line: line, manual: false, pet: app.panel.frame, in: area, contrast: contrast()),
              manual || app.desk.observation?.clear(app.desktop.flip(next.placement.rect)) == true else {
            reject(ticket)
            return
        }
        detach()
        let window = ProactivePanel(manual: manual && keyboard, view: next)
        window.title = "情境互动"
        panel = window
        shown = ticket
        window.setFrame(next.placement.rect, display: false)
        let close: () -> Void = { [weak self, weak next] in
            guard let self, let next, self.view === next, self.app.accepts(epoch) else { return }
            self.consume(PV_DESK_DISMISS, ticket)
        }
        window.onDismiss = close
        window.onHidden = close
        if window.manual {
            window.onResign = close
            window.onQuit = { [weak app] in app?.quit() }
            let controls = next.buttons
            for (i, button) in controls.enumerated() { button.nextKeyView = controls[(i + 1) % controls.count] }
            window.initialFirstResponder = controls.first
        }
        next.onAction = { [weak self, weak next] action in
            guard let self, let next, self.view === next, self.app.accepts(epoch) else { return }
            switch action {
            case .yes: self.consume(PV_DESK_FIRST, ticket)
            case .later: self.consume(PV_DESK_SECOND, ticket)
            case .close: close()
            case .next: break
            }
        }
        app.presentProactive(window)
        if window.manual && panel === window { window.makeFirstResponder(next.buttons.first) }
    }

    private func reject(_ ticket: UInt64) {
        dismiss(reset: true)
        if app.desk.state?.token == ticket { engine.desk(PV_DESK_DISMISS, token: ticket) }
    }
}
