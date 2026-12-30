import AppKit

extension Engine {
    var bubbleState: PvBubbleState? {
        var state = PvBubbleState()
        guard pv_bubble(handle, epoch, 0, 0, PV_BUBBLE_STATE, &state) == PV_PACK_OK else { return nil }
        return state
    }

    @discardableResult
    func bubble(_ op: UInt32, origin: UInt64, token: UInt64 = 0, round: UInt32 = 0) -> PvBubbleState? {
        guard matches(origin) else { return nil }
        var state = PvBubbleState()
        let result = pv_bubble(handle, origin, token, round, op, &state)
        guard step(0), result == PV_PACK_OK else {
            _ = bubbleState  // A zeroed error output is neither CLOSED nor permission to retry.
            return nil
        }
        return state
    }
}

/// Only the desktop's existing awake clock advances the panel. Neither the
/// event timestamp nor AppKit's animation clock can extend a core deadline.
@MainActor
final class BlowSession {
    private unowned let app: DesktopController
    private var engine: Engine { app.engine }
    private(set) var panel: BlowPanel?
    private var changing = false

    init(app: DesktopController) { self.app = app }

    var available: Bool {
        engine.frame.hasPet && engine.art.pack.bubbleArt != nil &&
            (engine.bubbleState?.flags ?? 0) & PV_BUBBLE_AVAILABLE != 0
    }

    var canOpen: Bool { !app.busy && ready }

    // The independent keyboard menu owns BUSY only while listing choices.
    // Opening a real panel always goes through canOpen again.
    var ready: Bool {
        placement != nil && (engine.bubbleState?.flags ?? 0) & PV_BUBBLE_CAN_OPEN != 0
    }

    private var placement: CGRect? {
        guard let display = app.display else { return nil }
        var pet = app.desktop.flip(engine.frame.rect)
        pet.origin.x.round()
        pet.origin.y.round()
        return Desktop.playPanel(pet: pet, in: display.usable)
    }

    func open(origin: UInt64) {
        guard !changing, app.accepts(origin), !app.busy, available else { return }
        app.beginInput()
        defer { app.endInput() }
        app.proactive.dismiss()
        guard let time = app.settlePlayInput(opening: true) else { return }
        defer { app.render(advancedAt: time) }
        guard canOpen, let frame = placement, let state = engine.bubble(PV_BUBBLE_OPEN, origin: origin),
              state.token != 0, state.phase == PV_BUBBLE_IDLE, state.round == 0 else { return }
        let view = BlowView(size: frame.size, state: state, portrait: engine.art.portrait,
                            contrast: app.offscreen ? false : nil)
        let window = BlowPanel(view: view, origin: origin, simulated: app.offscreen, uptime: engine.uptime)
        window.setFrame(frame, display: false)
        panel = window
        window.onCommand = { [weak self, weak window] op, turn in
            guard let self, let window, self.owns(window), window.acceptsInput else { return false }
            return self.apply(op, from: window, turn: turn)
        }
        window.onDismiss = { [weak self, weak window] in
            guard let self, let window, self.owns(window) else { return }
            self.close()
        }
        window.onResign = { [weak self, weak window] in
            guard let self, let window, self.owns(window) else { return }
            self.cancel()
            self.app.finishBubbleDismissal()
        }
        window.onQuit = { [weak self, weak window] in
            guard let self, let window, self.owns(window) else { return }
            self.app.quit()
        }
        window.initialFirstResponder = view.blow
        if !app.offscreen { window.makeKeyAndOrderFront(nil) }
        guard owns(window) else { return }
        guard window.makeFirstResponder(view.blow), window.firstResponder === view.blow else { close(); return }
        if !app.offscreen {
            // One check after AppKit commits the nonactivating panel's Space.
            // Never issue a second request for keyboard focus.
            DispatchQueue.main.async { [weak self, weak window] in
                guard let self, let window, self.owns(window), !window.acceptsInput else { return }
                self.close()
            }
        }
    }

    private func owns(_ window: BlowPanel) -> Bool {
        panel === window && app.accepts(window.origin)
    }

    private func apply(_ op: UInt32, from window: BlowPanel, turn: BlowPanel.Turn) -> Bool {
        guard !changing, window.turn == turn, (PV_BUBBLE_BEGIN...PV_BUBBLE_RESET).contains(op) else { return false }
        changing = true
        defer { changing = false }
        guard let time = app.settlePlayInput() else { return false }
        defer { app.render(advancedAt: time) }
        guard owns(window), window.turn == turn, window.acceptsInput,
              let settled = engine.bubbleState, settled.token == turn.token,
              settled.round == turn.round, settled.phase == turn.phase else { return false }
        return engine.bubble(op, origin: window.origin, token: turn.token, round: turn.round) != nil
    }

    func close() {
        guard let window = panel else { return }
        window.clearInput()
        let time = app.settlePlayInput()
        if panel === window { cancel() }
        if let time { app.render(advancedAt: time) }
    }

    /// Synchronous, session-wide interruptions. Never convert a rejected
    /// RESET into CLOSE, and never release a held control on the way out.
    func cancel() {
        guard let window = panel else { return }
        detach()
        engine.bubble(PV_BUBBLE_CLOSE, origin: window.origin, token: window.turn.token)
    }

    func reconcile() {
        guard let window = panel else { return }
        guard owns(window), let state = engine.bubbleState,
              state.token == window.turn.token, state.phase != PV_BUBBLE_CLOSED else {
            detach()
            return
        }
        guard let frame = placement else { cancel(); return }
        if frame != window.frame { window.setFrame(frame, display: false) }
        window.reflect(state)
    }

    func detach() {
        guard let window = panel else { return }
        panel = nil
        window.clearInput()
        window.onCommand = nil
        window.onResign = nil
        window.onDismiss = nil
        window.onQuit = nil
        window.orderOut(nil)
        window.contentView = nil
    }
}
