import AppKit

extension Engine {
    /// Error outputs are zeroed by the ABI. Only a successful STATE can
    /// establish that a panel timed out while its button was being pressed.
    var echoState: PvEchoState? {
        var state = PvEchoState()
        guard pv_echo(handle, epoch, 0, PV_ECHO_STATE, &state) == PV_PACK_OK else { return nil }
        return state
    }

    @discardableResult
    func echo(_ op: UInt32, origin: UInt64, token: UInt64 = 0) -> PvEchoState? {
        guard matches(origin) else { return nil }
        var state = PvEchoState()
        let status = pv_echo(handle, origin, token, op, &state)
        guard step(0) else { return nil }
        if status == PV_PACK_OK { return state }
        let current = echoState
        // A rejected OPEN must never adopt somebody else's live token.
        return op == PV_ECHO_OPEN ? nil : current
    }

    func resetPlay() {
        guard epoch != 0, pv_play_reset(handle, epoch) == PV_PACK_OK else { return }
        step(0)
    }
}

/// One main-actor session. Scheduled wakes belong to DesktopController, and
/// the same core frame drives both the sprite and the three native seals.
@MainActor
final class EchoSession {
    private unowned let app: DesktopController
    private var engine: Engine { app.engine }
    private(set) var panel: EchoPanel?
    var view: EchoView? { panel?.contentView as? EchoView }
    private var changing = false

    init(app: DesktopController) { self.app = app }

    var available: Bool {
        engine.frame.hasPet && CharacterPack.echoEvents.allSatisfy(engine.art.pack.supports) &&
        (engine.echoState?.flags ?? 0) & PV_ECHO_AVAILABLE != 0
    }

    var canOpen: Bool {
        !app.dormant && panel == nil && app.interaction == nil && app.identityCard == nil &&
        app.profile == nil && engine.frame.paused == 0 && placement != nil &&
        (engine.echoState?.flags ?? 0) & PV_ECHO_CAN_OPEN != 0
    }

    private var placement: CGRect? {
        guard let display = app.display else { return nil }
        var pet = app.desktop.flip(engine.frame.rect)
        pet.origin.x.round()
        pet.origin.y.round()
        return EchoView.placement(pet: pet, in: display.usable)
    }

    func open(origin: UInt64) {
        guard !changing, app.accepts(origin), !app.busy, available else { return }
        app.beginInput()
        defer { app.endInput() }
        app.proactive.dismiss()
        guard let time = app.settlePlayInput(opening: true) else { return }
        defer { app.render(advancedAt: time) }
        guard canOpen, let frame = placement,
              let state = engine.echo(PV_ECHO_OPEN, origin: origin),
              state.phase == PV_ECHO_LISTENING, state.token != 0 else { return }
        let pack = engine.art.pack
        let role = pv_pack_is_bundled(pack.handle) == 1 ? Builtin(rawValue: pack.text(PV_TEXT_ID)) : nil
        let view = EchoView(role: role, size: frame.size, state: state,
                            contrast: app.offscreen ? false : nil)
        let window = EchoPanel(view: view, simulated: app.offscreen)
        panel = window
        window.setFrame(frame, display: false)
        let token = state.token
        let close = { [weak self, weak window] in
            guard let self, let window, self.owns(window, origin, token) else { return }
            self.close()
        }
        window.onDismiss = close
        window.onResign = close
        window.onQuit = { [weak self, weak window] in
            guard let self, let window, self.owns(window, origin, token) else { return }
            self.app.quit()
        }
        view.onClose = close
        view.drum.onCapture = { [weak self, weak window] pressed in
            guard let self, let window, self.owns(window, origin, token) else { return }
            self.app.watchCapture(pressed)
        }
        view.onTap = { [weak self, weak window] in
            guard let self, let window, self.owns(window, origin, token),
                  !self.changing, window.acceptsInput else { return }
            self.tap(origin: origin, token: token)
        }
        window.initialFirstResponder = view.drum
        if !app.offscreen { window.makeKeyAndOrderFront(nil) }
        guard owns(window, origin, token) else { return }
        guard window.makeFirstResponder(view.drum) else { close(); return }
        if !app.offscreen {
            // AppKit can commit a nonactivating panel's Space on the next
            // turn. Until then the input guard rejects both mouse and keys.
            DispatchQueue.main.async { [weak window] in
                if window?.acceptsInput == false { close() }
            }
        }
    }

    private func owns(_ window: EchoPanel, _ origin: UInt64, _ token: UInt64) -> Bool {
        panel === window && app.accepts(origin) && view?.state.token == token
    }

    private func tap(origin: UInt64, token: UInt64) {
        changing = true
        defer { changing = false }
        guard let time = app.settlePlayInput() else { return }
        // Even a late tap may have crossed expiry or a lost support. The
        // command checks the original token, never the new state's token.
        engine.echo(PV_ECHO_TAP, origin: origin, token: token)
        app.render(advancedAt: time)
    }

    func close() {
        guard !changing, let view else { return }
        changing = true
        defer { changing = false }
        guard let time = app.settlePlayInput() else { return }
        engine.echo(PV_ECHO_CLOSE, origin: engine.epoch, token: view.state.token)
        app.render(advancedAt: time)
    }

    /// No input or time accounting here. Loss of support, idle timeout and
    /// host interrupts can close the game without changing the sprite.
    func reconcile() {
        guard let panel, let view, let state = engine.echoState else { return }
        guard state.token == view.state.token, state.phase != PV_ECHO_CLOSED else {
            detach()
            return
        }
        guard let frame = placement else {
            engine.echo(PV_ECHO_CLOSE, origin: engine.epoch, token: state.token)
            detach()
            return
        }
        if frame != panel.frame { panel.setFrame(frame, display: false) }
        view.update(state)
    }

    func detach() {
        guard let window = panel else { return }
        let old = view
        old?.drum.clearPress()
        old?.drum.onCapture = nil
        panel = nil
        old?.onTap = nil
        old?.onClose = nil
        window.onResign = nil
        window.onDismiss = nil
        window.onQuit = nil
        window.orderOut(nil)
        window.contentView = nil
    }
}
