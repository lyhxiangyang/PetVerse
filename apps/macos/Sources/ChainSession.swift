import AppKit

extension Engine {
    var chainState: PvChainState? {
        var state = PvChainState()
        guard pv_chain(handle, epoch, 0, PV_CHAIN_STATE, nil, &state) == PV_PACK_OK else { return nil }
        return state
    }

    @discardableResult
    func chain(_ op: UInt32, token: UInt64 = 0, displayed: PvFrameEx? = nil) -> PvChainState? {
        var state = PvChainState()
        let result: Int32
        if var shown = displayed {
            result = pv_chain(handle, epoch, token, op, &shown, &state)
        } else {
            result = pv_chain(handle, epoch, token, op, nil, &state)
        }
        guard step(0), result == PV_PACK_OK else {
            _ = chainState // Never borrow a new token to retry a stale operation.
            return nil
        }
        return state
    }
}

/// A single main-thread presentation. There is no chain timer, event monitor
/// or polling loop. The host deadline joins the existing one-shot wake.
@MainActor
final class ChainSession {
    private unowned let app: DesktopController
    private var engine: Engine { app.engine }
    private var epoch: UInt64 = 0
    private var enabled = false
    private var shown: UInt64 = 0
    private var started: TimeInterval = 0
    private(set) var deadline: TimeInterval?
    private(set) var pressing: TouchTicket?
    private(set) var panel: PetPanel?
    var hint: ChainHint? { panel?.contentView as? ChainHint }
    var visible: Bool { shown != 0 }
    private var current: Bool { enabled && epoch == engine.epoch }

    init(app: DesktopController) { self.app = app }

    func bind() {
        guard engine.epoch != epoch else { return }
        hide()
        pressing = nil
        epoch = engine.epoch
        enabled = engine.enableChain()
        app.pet.setAccessibilityHelp(engine.speech.help)
        // An existing Engine can acquire a new controller without changing epoch.
        if enabled { engine.chain(PV_CHAIN_RESET) }
    }

    private func hide() {
        shown = 0
        deadline = nil
        if panel?.isVisible == true { panel?.orderOut(nil) }
    }

    /// Only called at synchronous boundaries (never by an old ticket callback).
    func reset() {
        hide()
        pressing = nil
        if current { engine.chain(PV_CHAIN_RESET) }
    }

    private func dismiss(_ token: UInt64) {
        hide()
        if current && token != 0 { engine.chain(PV_CHAIN_DISMISS, token: token) }
    }

    private func anchor(_ state: PvChainState) -> CGPoint? {
        let pet = app.pet, frame = pet.displayed
        guard state.token != 0, (1...6000).contains(state.left_ms),
              (PV_CHAIN_MARK_FEATHER...PV_CHAIN_MARK_RING).contains(state.mark),
              state.event == PV_EVT_CHAIN_PAIR || state.event == PV_EVT_CHAIN_REPEAT,
              frame.idle, frame.event == PV_EVT_POSE_BASE, frame.zone_set != 0,
              frame.has(PV_FLAG_TAPPABLE), !frame.has(PV_FLAG_TRANSITION | PV_FLAG_INVITING),
              frame.input_stamp == engine.frame.input_stamp, !frame.poseChanged(since: engine.frame),
              let p = ChainArt.center(CGPoint(x: state.u, y: state.v), in: pet.bounds),
              let sprite = pet.sprite, sprite.alpha(at: p, in: pet.bounds, left: pet.facingLeft) >= 8,
              pet.containsBody(p) else { return nil }
        return p
    }

    /// Before probe, do not step time or re-hit the press against another pose.
    /// A delayed event from before presentation cannot take the new token.
    func beforeDown(timestamp: TimeInterval) {
        guard current, visible else { return }
        let time = engine.uptime()
        guard let state = engine.chainState, state.phase == PV_CHAIN_PHASE_SHOWN, state.token == shown,
              time >= started, timestamp >= started, time < (deadline ?? 0), timestamp < (deadline ?? 0),
              anchor(state) != nil, panel?.frame == app.panel.frame,
              app.offscreen || panel?.isVisible == true else {
            dismiss(shown)
            // DISMISS authorizes this exact painted frame for ordinary
            // input even when the core has just restored hover eligibility.
            return
        }
    }

    func afterDown(_ ticket: TouchTicket?) {
        guard current, visible else { return }
        let token = shown
        hide()
        pressing = ticket
        if engine.chainState?.token == token { dismiss(token) }
        else { engine.step(0) }
    }

    func release(_ ticket: TouchTicket) {
        if pressing == ticket { pressing = nil }
    }

    // A zero-time mutation may change hover eligibility and next_ms on
    // identical pixels. Never use it to disguise a stale frame or stamp.
    private func refreshFlags() {
        let pet = app.pet, old = pet.displayed, frame = engine.frame
        if let sprite = pet.sprite, old.input_stamp == frame.input_stamp, old.event == frame.event,
           old.clip == frame.clip, old.tile == frame.tile, old.physical == frame.physical,
           old.zone_set == frame.zone_set, old.facing_left == frame.facing_left,
           old.rect == frame.rect, old.paused == frame.paused, old.reduced == frame.reduced {
            pet.display(sprite: sprite, frame: frame)
        }
    }

    /// Called after the pet has been positioned and its real bitmap installed.
    func reconcile(available: Bool) {
        guard current else { return }
        guard let state = engine.chainState, state.phase != PV_CHAIN_PHASE_IDLE else { hide(); return }
        defer { refreshFlags() }
        guard available, let point = anchor(state) else { dismiss(state.token); return }
        if state.phase == PV_CHAIN_PHASE_SHOWN {
            let time = engine.uptime()
            guard state.token == shown, time >= started, time < (deadline ?? 0),
                  hint?.centerPoint == point, hint?.mark == state.mark, panel?.frame == app.panel.frame,
                  app.offscreen || panel?.isVisible == true else { dismiss(state.token); return }
            // Repaint a changed base pose without re-presenting or extending the mark.
            return
        }
        let ready = engine.uptime()
        guard state.phase == PV_CHAIN_PHASE_READY, !visible,
              paint(point, mark: state.mark) else { dismiss(state.token); return }
        let time = engine.uptime()
        guard time >= ready, time - ready < Double(state.left_ms) / 1000,
              current, !app.dormant, anchor(state) == point,
              let confirmed = engine.chain(PV_CHAIN_PRESENT, token: state.token, displayed: app.pet.displayed),
              confirmed.phase == PV_CHAIN_PHASE_SHOWN, confirmed.token == state.token,
              confirmed.mark == state.mark, confirmed.event == state.event,
              confirmed.u == state.u, confirmed.v == state.v, (1...6000).contains(confirmed.left_ms) else {
            dismiss(state.token)
            return
        }
        shown = confirmed.token
        started = time
        deadline = time + Double(confirmed.left_ms) / 1000
    }

    private func paint(_ point: CGPoint, mark: UInt32) -> Bool {
        if panel == nil { panel = PetPanel(view: ChainHint(), passive: true) }
        guard let panel, let hint, panel.ignoresMouseEvents, !panel.canBecomeKey, !panel.canBecomeMain else {
            return false
        }
        panel.setFrame(app.panel.frame, display: false)
        hint.configure(center: point, mark: mark)
        if app.offscreen {
            // Explicit simulation: render both owned views, never order either
            // window, never consult the WindowServer or the actual pointer.
            for view: NSView in [app.pet, hint] {
                guard let bitmap = view.bitmapImageRepForCachingDisplay(in: view.bounds) else { return false }
                view.cacheDisplay(in: view.bounds, to: bitmap)
            }
        } else {
            guard app.panel.isVisible, app.panel.occlusionState.contains(.visible) else { return false }
            app.panel.displayIfNeeded()
            panel.display()
            panel.order(.above, relativeTo: app.panel.windowNumber)
            guard panel.isVisible, !panel.isKeyWindow else { return false }
        }
        return hint.drawn && panel.frame == app.panel.frame
    }
}
