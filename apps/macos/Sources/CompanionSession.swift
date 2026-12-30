import AppKit

extension PvCompanionState {
    var offering: Bool {
        phase == PV_COMPANION_PHASE_BUBBLE_OFFER || phase == PV_COMPANION_PHASE_RHYTHM_OFFER
    }
    var listening: Bool { phase == PV_COMPANION_PHASE_RHYTHM_LISTEN }
    var held: Bool { phase == PV_COMPANION_PHASE_BUBBLE_HELD || phase == PV_COMPANION_PHASE_RHYTHM_HELD }
    var active: Bool { phase != PV_COMPANION_PHASE_IDLE }

    func valid(for operation: UInt32) -> Bool {
        guard enabled & ~(PV_COMPANION_CROSS | PV_COMPANION_BUBBLE | PV_COMPANION_RHYTHM) == 0,
              phase <= PV_COMPANION_PHASE_RHYTHM_REPLY, active == (token != 0), count <= 3,
              (operation == PV_COMPANION_PRESS) == (ticket != 0) else { return false }
        if !active { return left_ms == 0 && count == 0 }
        if phase <= PV_COMPANION_PHASE_BUBBLE_POP {
            guard enabled & PV_COMPANION_BUBBLE != 0, count == 0 else { return false }
        } else if enabled & PV_COMPANION_RHYTHM == 0 { return false }
        switch phase {
        case PV_COMPANION_PHASE_BUBBLE_OFFER: return (1...4000).contains(left_ms)
        case PV_COMPANION_PHASE_RHYTHM_OFFER: return (1...4500).contains(left_ms)
        case PV_COMPANION_PHASE_RHYTHM_LISTEN: return (1...3000).contains(left_ms) && count < 3
        default: return true
        }
    }
}

extension Engine {
    /// STATE is a pure read, in particular while the painted stamp is being
    /// probed. Never retry a failed operation with somebody else's token.
    @discardableResult
    func companion(_ op: UInt32 = PV_COMPANION_STATE, token: UInt64 = 0, arg: UInt32 = 0,
                   frame: PvFrameEx? = nil, u: Double = 0, v: Double = 0) -> PvCompanionState? {
        var state = PvCompanionState()
        let code: Int32
        if var displayed = frame {
            code = pv_companion(handle, epoch, token, op, arg, &displayed, u, v, &state)
        } else {
            code = pv_companion(handle, epoch, token, op, arg, nil, 0, 0, &state)
        }
        guard code == PV_PACK_OK, state.valid(for: op), op == PV_COMPANION_STATE || step(0) else { return nil }
        return state
    }
}

/// The stage and the shared ticket pool belong to Rust. The host owns
/// visibility, the real mouse capture and the system double-click interval.
@MainActor
final class CompanionSession {
    struct Press {
        let ticket: TouchTicket
        let token: UInt64
        let listen: Bool
        let down, stamp, interval: TimeInterval
        var released = false

        func matches(_ state: PvCompanionState?) -> Bool {
            guard let state else { return false }
            return token == state.token && (listen ? state.listening : state.held)
        }
    }

    private struct Display {
        let token: UInt64
        let start, interval: TimeInterval
        var end: TimeInterval
    }

    private unowned let app: DesktopController
    private var engine: Engine { app.engine }
    private var pet: PetView { app.pet }
    private var visible: Display?
    private(set) var press: Press?
    private(set) var deadline: TimeInterval?
    var enabled: Bool { engine.companionAbilities & (PV_COMPANION_BUBBLE | PV_COMPANION_RHYTHM) != 0 }
    var state: PvCompanionState? { enabled ? engine.companion() : nil }

    init(app: DesktopController) { self.app = app }

    func bind(ledge: Bool, interval: TimeInterval) {
        let pack = app.art.pack
        var mask: UInt32 = 0
        if ledge && pack.canCross && pack.capability(PV_EVT_CROSS_POINT) == PV_CAP_DIRECT &&
            (pack.supports(PV_EVT_ROAM_FLY_READY) || pack.supports(PV_EVT_ROAM_HOP_READY)) {
            mask |= PV_COMPANION_CROSS
        }
        if app.art.supportedScales == [1, 2], PetGesture.Limits.companionWindow(interval) != nil {
            if CharacterPack.bubbleEvents.allSatisfy({ pack.capability($0) == PV_CAP_DIRECT }) {
                mask |= PV_COMPANION_BUBBLE
            }
            if CharacterPack.echoEvents.allSatisfy({ pack.capability($0) == PV_CAP_DIRECT }) {
                mask |= PV_COMPANION_RHYTHM
            }
        }
        engine.enableCompanion(mask)
        pet.setAccessibilityHelp(engine.speech.help)
    }

    private func hide() {
        visible = nil
        deadline = nil
        if pet.cue != nil {
            pet.cue = nil
            if !app.offscreen && app.panel.isVisible { pet.displayIfNeeded() }
        }
    }

    func discardPress() {
        guard let press else { return }
        self.press = nil
        app.withdraw(press.ticket)
        engine.cancel(press.ticket)
        engine.step(0)
    }

    func interrupt() {
        let token = state?.token ?? 0
        hide()
        discardPress()
        if token != 0 && state?.token == token { engine.companion(PV_COMPANION_CANCEL, token: token) }
    }

    /// The cursor may stay on the pet for the whole performance. It only
    /// matters for LISTEN whether a particular press remained inside.
    func inside(_ local: CGPoint) -> Bool {
        pet.containsBody(local) && CompanionCue.contains(local, size: pet.bounds.width, left: pet.facingLeft)
    }

    func begin(at local: CGPoint, event: NSEvent, now: TimeInterval, lastStep: TimeInterval,
               interval: TimeInterval) -> TouchTicket? {
        guard let display = visible, press == nil, display.interval == interval,
              let window = PetGesture.Limits.companionWindow(interval),
              now >= lastStep, Engine.elapsed(from: lastStep, to: now) <= 100,
              now.nextUp < display.end, event.timestamp >= display.start, event.timestamp <= now,
              pet.cue != nil, pet.paintedCue == pet.cue, let state, state.token == display.token,
              state.offering || (state.listening && inside(local)) else { return nil }
        let (u, v) = pet.normalized(local)
        guard let reply = engine.companion(PV_COMPANION_PRESS, token: display.token,
                                            arg: state.listening ? 0 : window, frame: pet.displayed, u: u, v: v) else {
            return nil
        }
        let ticket = TouchTicket(epoch: engine.epoch, token: reply.ticket, accepting: false)
        press = Press(ticket: ticket, token: reply.token, listen: state.listening,
                      down: now, stamp: event.timestamp, interval: interval)
        return ticket
    }

    /// Called after the host has debited the complete awake interval through
    /// the mouse-up callback, including coalesced events and long holds.
    func release(at local: CGPoint, event: NSEvent, now: TimeInterval) {
        guard let press else { return }
        guard press.matches(state), app.accepts(press.ticket.epoch), now >= press.down,
              event.timestamp >= press.stamp, event.timestamp <= now, app.doubleClick == press.interval else {
            interrupt()
            return
        }
        if press.listen {
            if !inside(local) || pet.paintedCue != pet.cue || pet.cue == nil { discardPress() }
        } else if Engine.elapsed(from: press.down, to: now) > 600 {
            interrupt()
        } else {
            self.press?.released = true
        }
    }

    func commit(_ ticket: TouchTicket) {
        guard let press, press.ticket == ticket else { return }
        guard press.matches(state), app.accepts(ticket.epoch), app.doubleClick == press.interval,
              press.listen || press.released else { interrupt(); return }
        self.press = nil
        _ = engine.commit(ticket)
    }

    /// The interval anchor belongs to the step, never to the end of a slow
    /// draw. A repaint is allowed to shorten, but not renew, a visible offer.
    func reconcile(at time: TimeInterval) {
        guard let state, state.active else { hide(); discardPress(); return }
        if let press {
            guard press.matches(state) else { hide(); discardPress(); return }
            if !press.listen && !press.released && Engine.elapsed(from: press.down, to: time) > 600 {
                interrupt()
                return
            }
        }
        guard state.offering || state.listening || state.held else { hide(); return }
        let frame = pet.displayed
        let interval = app.doubleClick
        guard frame.event == PV_EVT_POSE_BASE, !frame.has(PV_FLAG_TRANSITION | PV_FLAG_INVITING),
              !app.chain.visible, app.proactive.panel == nil, app.art.pack.baseCells.contains(frame.physical),
              let sprite = pet.sprite, app.art.supportedScales.contains(CGFloat(sprite.side)/frame.size),
              PetGesture.Limits.companionWindow(interval) != nil else { interrupt(); return }

        if state.held {
            visible = nil
            deadline = press.flatMap { $0.released ? nil : $0.down + 0.601 }
            return
        }
        let end = time + Double(state.left_ms)/1000
        let cue: CompanionCue
        if state.listening { cue = .listen(state.count) }
        else if state.phase == PV_COMPANION_PHASE_BUBBLE_OFFER { cue = .bubble(4000 - state.left_ms) }
        else { cue = .invitation(4500 - state.left_ms) }
        pet.cue = cue
        if app.offscreen {
            if pet.paintedCue != cue, let rep = pet.bitmapImageRepForCachingDisplay(in: pet.bounds) {
                pet.cacheDisplay(in: pet.bounds, to: rep)
            }
        } else {
            pet.displayIfNeeded()
        }
        guard pet.paintedCue == cue else { interrupt(); return }
        if visible?.token != state.token {
            visible = Display(token: state.token, start: engine.uptime(), interval: interval, end: end)
        } else if let prior = visible {
            visible?.end = min(prior.end, end)
        }
        deadline = min(visible?.end ?? end, time + 0.050)
    }
}
