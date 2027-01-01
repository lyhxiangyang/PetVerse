import AppKit

/// The live endpoint has no source for editing information. Only ordered-out
/// PREVIEW replays may supply synthetic protected rectangles.
@MainActor
final class DeskSession {
    private unowned let app: DesktopController
    private var engine: Engine { app.engine }
    private var binding: UInt32?
    private var epoch: UInt64?
    private var fixture: (() -> PvDesktopInput)?
    private(set) var pending: RoamScene.Sample?
    private(set) var awaitingReady = false
    private var submitted: TimeInterval?
    private(set) var deadline: TimeInterval?
    private var rejectedWrite = false
    private var pendingPrivacy = false
    var privacyNeedsSave: Bool {
        guard pendingPrivacy else { return false }
        if let state, !state.has(PV_DESK_DIRTY) { pendingPrivacy = false }
        return pendingPrivacy
    }
    // Restrictive edits can be retried by life_sync. Read DIRTY back so
    // the warning clears only once the pending write really commits.
    var saveFailed: Bool { rejectedWrite || state?.has(PV_DESK_DIRTY) == true }
    private(set) var observation: DeskObservation?
    var enabled: Bool { epoch == engine.epoch }
    var state: PvDesktopState? { enabled ? engine.deskState : nil }

    // nil keeps the legacy LOCAL/preview presentation. In SINGLE, even
    // when the state read fails, never reveal older habit counters instead.
    var displayPreference: UInt32? {
        guard engine.mode == PV_OPEN_SINGLE else { return nil }
        guard let state, !engine.savePending, !state.has(PV_DESK_DIRTY),
              state.options & PV_DESK_SHARE != 0 else { return PV_DESK_AUTO }
        return state.preference
    }

    init(_ app: DesktopController) { self.app = app }

    func prepare(replay: (() -> PvDesktopInput)?) {
        guard !enabled, !app.offscreen || replay != nil else { return }
        if engine.mode == PV_OPEN_SINGLE {
            binding = PV_DESK_ENABLE
        } else if app.offscreen, engine.preview, let replay {
            binding = PV_DESK_FIXTURE
            fixture = replay
        }
    }

    /// The initial coverage read precedes bounds and may already provide a
    /// complete first sample. Opt in once the first life sync and bounds exist.
    func bind() {
        guard let op = binding, engine.epoch != 0, engine.hostFlags == 0 else { return }
        binding = nil
        guard engine.desk(op) == PV_PACK_OK, engine.deskState?.has(PV_DESK_ENABLED) == true else { return }
        epoch = engine.epoch
    }

    func reset() {
        guard enabled else { return }
        pending = nil
        awaitingReady = false
        submitted = nil
        observation = nil
        deadline = nil
        app.dialogue.dismiss(reset: true)
        engine.desk(PV_DESK_RESET)
        applyVisibility()
    }

    /// Keep an observation only until the current pose is settled. A second
    /// ordinary window path in the same wake need not query the OS again.
    func offer(_ sample: RoamScene.Sample) {
        guard enabled || binding != nil else { return }
        pending = sample
    }

    func due(_ instant: TimeInterval) -> Bool {
        instant + 0.0005 >= (deadline ?? .infinity)
    }

    func sample(on display: Desktop.Display, ready: Bool, session: () -> UInt32) {
        guard enabled, let value = pending else { return }
        deadline = nil
        pending = nil
        let gate = session()
        let signal = fixture?() ?? PvDesktopInput()
        let now = engine.uptime()
        guard let capture = DeskObservation(value, at: now, desktop: app.desktop, display: display, session: gate)
        else { reset(); return }

        var input = signal
        input.front = capture.windows.first?.id ?? 0
        input.gate = gate
        input.flags |= PV_DESK_FRESH
        if ready { input.flags |= PV_DESK_READY }
        input.age_ms = UInt32(((now - capture.sampled) * 1000).rounded())
        submitted = now
        observation = capture
        guard engine.desk(PV_DESK_SAMPLE, sample: input, windows: capture.windows) == PV_PACK_OK
        else { reset(); return }
        // A pending single click or another control can return next_ms=0.
        // Reacquire once when the UI is released, without a polling timer.
        awaitingReady = (!ready || !engine.frame.idle) && state?.next_ms == 0
        applyVisibility()
    }

    func applyVisibility() {
        guard enabled else { return }
        let hidden = state?.has(PV_DESK_HIDE) ?? true
        let changed = app.pet.withdrawn != hidden
        app.withdrawPet(hidden)
        if changed && hidden {
            app.dialogue.dismiss()
            app.proactive.dismiss()
            app.chain.reset()
            app.companion.interrupt()
        }
    }

    @discardableResult
    func change(_ op: UInt32, arg: UInt32 = 0, origin: UInt64) -> Bool {
        guard enabled, engine.mode == PV_OPEN_SINGLE, app.accepts(origin) else { return false }
        let previous = state
        let result = engine.desk(op, arg: arg)
        let current = state
        if let previous, let current {
            // DIRTY alone can have unrelated causes. Record only actual
            // restrictions that took effect despite a failed write.
            let removed = previous.options & ~current.options & (PV_DESK_MEMORY | PV_DESK_SHARE)
            if !current.has(PV_DESK_DIRTY) { pendingPrivacy = false }
            else if (op == PV_DESK_SET && removed != 0) ||
                    (op == PV_DESK_FORGET && current.calm == 0 && current.play == 0 && current.correction == 0) {
                pendingPrivacy = true
            }
        }
        rejectedWrite = result == PV_LIFE_STORAGE && current?.has(PV_DESK_DIRTY) != true
        app.render()
        return result == PV_PACK_OK && state != nil && !saveFailed
    }

    func toggle(_ flag: UInt32, origin: UInt64) {
        guard let state, app.accepts(origin), !app.dormant else { return }
        app.beginInput()
        defer { app.endInput() }
        app.settleProactive(sync: false)
        change(PV_DESK_SET, arg: state.options ^ flag, origin: origin)
    }

    func schedule(from anchor: TimeInterval) {
        guard let state, !app.dormant, state.next_ms > 0 else { deadline = nil; return }
        let target = max(anchor, submitted ?? anchor) + Double(state.next_ms) / 1000
        deadline = min(target, deadline ?? .infinity)
    }
}
