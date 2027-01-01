import AppKit

/// A pending gift shares DIRTY with a privacy transaction. Only a later
/// successful live sync for this instance and a matching readback can
/// discharge a restriction. A failed read is never an all-zero success.
struct DeskPrivacyEdit {
    let owner: CompanionIdentity
    let version: UInt64
    let removed: UInt32
    let erased: Bool

    func confirmed(owner current: CompanionIdentity?, version next: UInt64, state: PvDesktopState?) -> Bool {
        guard current == owner, next > version, let state, state.valid, state.has(PV_DESK_ENABLED),
              state.options & removed == 0 else { return false }
        return !erased || (state.calm == 0 && state.play == 0 && state.correction == 0 && state.preference == PV_DESK_AUTO)
    }
}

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
    private(set) var writeStatus = PV_PACK_OK
    private var pendingPrivacy: DeskPrivacyEdit?
    var privacyNeedsSave: Bool {
        guard enabled, let edit = pendingPrivacy, edit.owner.epoch == engine.epoch else { return false }
        let current = engine.identity
        if let current, current != edit.owner { return false }
        if edit.confirmed(owner: current, version: engine.liveSyncVersion, state: state) {
            pendingPrivacy = nil
            return false
        }
        return true
    }
    var saveFailed: Bool { rejectedWrite || privacyNeedsSave }
    private(set) var observation: DeskObservation?
    var enabled: Bool { epoch == engine.epoch }
    var state: PvDesktopState? { enabled ? engine.deskState : nil }

    // nil keeps the legacy LOCAL/preview presentation. In SINGLE, even
    // when the state read fails, never reveal older habit counters instead.
    var displayPreference: UInt32? {
        guard engine.mode == PV_OPEN_SINGLE else { return nil }
        guard let state, !engine.savePending, !state.has(PV_DESK_DIRTY), !privacyNeedsSave,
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
        guard enabled, engine.mode == PV_OPEN_SINGLE, app.accepts(origin),
              let owner = engine.identity, owner.epoch == origin, let previous = state else { return false }
        let prior = privacyNeedsSave ? pendingPrivacy : nil
        let result = engine.desk(op, arg: arg)
        writeStatus = result
        let current = state
        if result == PV_LIFE_STORAGE {
            // Prefer the actual transition. Preserve a pending restriction if
            // its readback fails. Do not use the zeroed failed FFI output.
            let removed = op == PV_DESK_SET ?
                previous.options & ~(current?.options ?? arg) & (PV_DESK_MEMORY | PV_DESK_SHARE) : 0
            // FORGET can also clear anniversary progress, absent from STATE.
            // A no-op returns 0 unless an earlier change is still pending.
            let clearing = op == PV_DESK_FORGET && previous.options & PV_DESK_MEMORY != 0 &&
                (prior == nil || previous.calm != 0 || previous.play != 0 || previous.correction != 0)
            if removed != 0 || clearing {
                pendingPrivacy = DeskPrivacyEdit(owner: owner, version: engine.liveSyncVersion,
                    removed: (prior?.removed ?? 0) | removed,
                    erased: prior?.erased == true || clearing || removed & PV_DESK_MEMORY != 0)
            }
        }
        rejectedWrite = result == PV_LIFE_STORAGE && pendingPrivacy == nil
        app.render()
        return result == PV_PACK_OK && current != nil && !saveFailed
    }

    func schedule(from anchor: TimeInterval) {
        guard let state, !app.dormant, state.next_ms > 0 else { deadline = nil; return }
        let target = max(anchor, submitted ?? anchor) + Double(state.next_ms) / 1000
        deadline = min(target, deadline ?? .infinity)
    }
}
