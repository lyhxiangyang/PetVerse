import AppKit

/// One session, one optional surface. All eligibility, line choice, timing
/// and consumption belong to the core. An example never holds a core token.
@MainActor
final class ProactiveSession {
    private unowned let app: DesktopController
    private var engine: Engine { app.engine }
    private let signals: ProactiveSignals
    private(set) var active = false
    private(set) var deadline: TimeInterval?
    private(set) var panel: ProactivePanel?
    private(set) var view: ProactiveView?
    private var anchor: CGRect?
    private var token: UInt64 = 0
    private var changing = false
    private var readerObservation: NSKeyValueObservation?
    private(set) var rejectedOption: UInt32?
    private(set) var uncertain = false

    init(app: DesktopController, signals: ProactiveSignals) {
        self.app = app
        self.signals = signals
    }

    func start() {
        active = engine.persistent && engine.proactive.enabled
        if active { environmentChanged() }
    }

    func resetForSwitch() {
        dismiss()
        active = false
        deadline = nil
        rejectedOption = nil
        uncertain = false
    }

    func toggle(_ flag: UInt32, origin: UInt64) {
        guard engine.matches(origin), engine.persistent, engine.proactive.available else { return }
        app.beginInput()
        defer { app.endInput() }
        dismiss()
        app.settleProactive(sync: false)
        let old = engine.proactive.options
        let options = flag == PV_PRO_ON && old & flag != 0 ? 0 : old ^ flag
        let saved = engine.configure(options, origin: origin)
        rejectedOption = !saved && engine.proactive.options == old ? flag : nil
        active = engine.proactive.enabled
        if active && saved { environmentChanged() }
        else { app.render() }
    }

    func schedule(from anchorTime: TimeInterval) {
        deadline = nil
        guard active, !app.busy, panel?.manual != true, engine.frame.paused == 0,
              !app.handVisible || token != 0 else { return }
        let state = engine.proactive
        active = state.enabled
        if active && state.next_ms > 0 {
            deadline = anchorTime + Double(state.next_ms) / 1000
        }
    }

    func checkAnchor() {
        guard let view else { return }
        if app.panel.frame != anchor || (!view.manual && engine.proactive.token != token) { dismiss() }
    }

    func dismiss() {
        guard let panel else { return }
        let old = token
        token = 0
        self.panel = nil
        readerObservation = nil
        anchor = nil
        deadline = nil
        panel.onHidden = nil
        panel.onDismiss = nil
        panel.onQuit = nil
        view?.revoke()
        view = nil
        panel.orderOut(nil)
        panel.contentView = nil
        if old != 0 && engine.proactive.token == old {
            engine.report(PV_PRO_CANCEL, token: old)
            engine.step(0)
        }
    }

    private func close() {
        let manual = panel?.manual == true
        dismiss()
        app.roamChanged()
        if !manual { app.render() }
        else if active { app.scheduleWake() }
    }

    // MARK: Read-only examples

    private static let order: [BubbleStyle] = [.note, .ears, .cloud, .burst, .night, .mist]

    var hasExamples: Bool { engine.proactive.hasExamples && Self.order.contains { engine.example($0) != nil } }

    func preview(after style: BubbleStyle? = nil) {
        guard !app.busy, panel == nil || panel?.manual == true else { return }
        app.beginInput()
        defer { app.endInput() }
        let start = style.flatMap { Self.order.firstIndex(of: $0) }.map { $0 + 1 } ?? 0
        for index in Self.order.indices {
            let style = Self.order[(start + index) % Self.order.count]
            if let line = engine.example(style), let example = makeView(line, manual: true) {
                display(example, ticket: 0)
                if active { app.scheduleWake() }
                return
            }
        }
    }

    private func makeView(_ line: ProactiveLine, manual: Bool) -> ProactiveView? {
        guard let area = app.display?.usable else { return nil }
        return ProactiveView(line: line, manual: manual, pet: app.panel.frame, in: area,
                             contrast: signals.contrast())
    }

    private func display(_ next: ProactiveView, ticket: UInt64) {
        let origin = engine.epoch
        changing = true
        defer { changing = false }
        let window = panel ?? ProactivePanel(manual: next.manual, view: next)
        view?.revoke()
        anchor = app.panel.frame
        token = ticket
        panel = window
        view = next
        app.roamChanged()
        window.contentView = next
        window.setFrame(next.placement.rect, display: false)
        window.invalidateShadow()
        window.onDismiss = { [weak self, weak next] in
            guard let self, self.engine.matches(origin), let next, self.view === next else { return }
            self.close()
        }
        window.onHidden = { [weak self, weak next] in
            guard let self, self.engine.matches(origin), let next, self.view === next, !self.changing else { return }
            self.close()
        }
        next.onAction = { [weak self, weak next] action in
            guard let self, self.engine.matches(origin), let next, self.view === next, self.token == ticket else { return }
            switch action {
            case .close: self.close()
            case .next: self.preview(after: next.line.style)
            case .yes where next.manual:
                if let reply = next.line.answer, let answer = self.makeView(reply, manual: true) {
                    self.display(answer, ticket: 0)
                }
            case .later where next.manual: self.close()
            case .yes: self.consume(PV_PRO_YES, ticket)
            case .later: self.consume(PV_PRO_LATER, ticket)
            }
        }
        if next.manual {
            window.onQuit = { [weak self, weak next] in
                guard let self, self.engine.matches(origin), let next, self.view === next else { return }
                self.app.quit()
            }
            window.initialFirstResponder = next.buttons.first
        } else {
            next.onRead = { [weak self, weak next] _ in
                guard let self, self.engine.matches(origin), let next, self.view === next, !self.changing else { return }
                self.consume(PV_PRO_READ, ticket)
            }
        }
        app.presentProactive(window)
        if next.manual { window.makeFirstResponder(next.buttons.first) }
    }

    // MARK: Live delivery

    private func gate() -> UInt32 {
        guard !app.busy, engine.frame.paused == 0, signals.visible(app.panel),
              let area = app.display?.usable,
              ProactiveView.layout(invitation: view?.line.options.isEmpty == false,
                                   pet: app.panel.frame, in: area) != nil else { return PV_PRO_UNKNOWN }
        let session = signals.session()
        guard session == PV_PRO_CLEAR || session == PV_PRO_UNAVAILABLE else { return session }
        let coverage = app.proactiveGate()
        return coverage == PV_PRO_UNAVAILABLE ? session : coverage
    }

    private func ready() -> UInt32? {
        guard app.settleProactive() else { return nil }
        let result = gate()
        uncertain = result == PV_PRO_UNKNOWN
        guard result == PV_PRO_CLEAR || result == PV_PRO_UNAVAILABLE else {
            engine.report(PV_PRO_ENV, gate: result)
            return nil
        }
        return result
    }

    func environmentChanged() {
        guard active, !app.busy, engine.frame.paused == 0, panel?.manual != true else { return }
        if let result = ready() { engine.report(PV_PRO_ENV, gate: result, flags: PV_PRO_READY) }
        else { dismiss() }
        engine.step(0)
        app.render()
    }

    private var readable: Bool {
        guard let panel, let view, view.drawn, !view.isHidden, panel.contentView === view,
              panel.frame == view.placement.rect, anchor == app.panel.frame, signals.visible(panel),
              view.speech.drawn, view.speech.contentFits, view.bounds.contains(view.speech.frame) else { return false }
        return view.buttons.allSatisfy {
            $0.window === panel && $0.drawn && $0.isEnabled && !$0.isHidden && view.bounds.contains($0.frame)
        }
    }

    private var holds: UInt32 { (view?.holds ?? 0) | (signals.reader() ? PV_PRO_ASSIST : 0) }

    private func assess(_ op: UInt32, ticket: UInt64 = 0) -> PvProactiveState? {
        guard let result = ready() else { return nil }
        let state = engine.proactive
        guard state.enabled, state.token == ticket else { return nil }
        return engine.report(op, token: ticket, gate: result, flags: PV_PRO_READY,
                             idle: state.maySample ? signals.sample() : PV_PRO_NO_SAMPLE)
    }

    func service() {
        guard active, !app.busy, panel?.manual != true, !app.handVisible || token != 0 else { return }
        if token != 0 {
            consume(PV_PRO_EXPIRE, token)
            return
        }
        defer {
            engine.step(0)
            app.render()
        }
        // A pending write can get its own low-frequency wake from the core.
        // Even if sync clears DIRTY, this callback is only for that write.
        if engine.proactive.flags & PV_PRO_DIRTY != 0 {
            app.settleProactive()
            return
        }
        guard let candidate = assess(PV_PRO_POLL), candidate.phase == PV_PRO_PREPARED else { return }
        let ticket = candidate.token
        guard let line = engine.line(candidate.line_id, candidate.bubble, candidate.kind),
              let bubble = makeView(line, manual: false),
              let verified = assess(PV_PRO_VERIFY, ticket: ticket), verified.phase == PV_PRO_VERIFIED else {
            engine.report(PV_PRO_CANCEL, token: ticket)
            return
        }
        display(bubble, ticket: ticket)
        // WindowServer may post initial occlusion on the next turn. Never
        // acknowledge an order request alone or hold a transaction while waiting.
        if let panel, panel.isVisible, !signals.visible(panel) {
            let origin = engine.epoch
            DispatchQueue.main.async { [weak self, weak bubble] in
                guard let self, self.engine.matches(origin), let bubble, self.view === bubble, self.token == ticket else { return }
                self.confirm(ticket)
                self.engine.step(0)
                self.app.render()
            }
        } else { confirm(ticket) }
    }

    private func confirm(_ ticket: UInt64) {
        guard ticket == token, engine.proactive.phase == PV_PRO_VERIFIED else { return }
        guard let result = ready(), readable,
              let shown = engine.report(PV_PRO_SHOWN, token: ticket, gate: result,
                                        flags: PV_PRO_READY | PV_PRO_VISIBLE, hold: holds),
              shown.phase == PV_PRO_SHOWING else { dismiss(); return }
        let origin = engine.epoch
        readerObservation = signals.observeReader { [weak self] in
            guard let self, self.engine.matches(origin), self.panel != nil else { return }
            self.updateReading()
        }
    }

    func updateReading() {
        if token != 0 { consume(PV_PRO_READ, token) }
    }

    private func consume(_ op: UInt32, _ ticket: UInt64) {
        guard ticket != 0, token == ticket, let current = view else { return }
        if engine.proactive.phase == PV_PRO_VERIFIED && op == PV_PRO_READ { return }
        defer {
            engine.step(0)
            app.render()
        }
        guard let result = ready(), readable, engine.proactive.token == ticket else { dismiss(); return }
        let mask = holds
        let reading = op == PV_PRO_EXPIRE && mask != 0
        let receipt = engine.report(reading ? PV_PRO_READ : op, token: ticket, gate: result,
                                    flags: PV_PRO_READY | PV_PRO_VISIBLE | PV_PRO_CONTINUOUS, hold: mask)
        let state = receipt ?? engine.proactive
        guard state.token != 0 else { dismiss(); return }
        if op == PV_PRO_YES && state.phase == PV_PRO_ANSWERED && state.token != ticket {
            engine.step(0)
            token = state.token
            guard let reply = current.line.answer, let answer = makeView(reply, manual: false) else {
                dismiss()
                return
            }
            answer.inheritHover(from: current)
            display(answer, ticket: state.token)
            if !readable { dismiss() }
            else if mask != holds { updateReading() }
        } else if receipt == nil { dismiss() }
    }
}
