import AppKit

/// All input is scoped to this nonactivating window. No tracking loop, event
/// monitor, key-state query or mouse polling. The usual NSButton click path
/// is deliberately not wired to the game.
final class BlowPanel: ActionPanel {
    struct Turn: Equatable {
        let token: UInt64
        let round, phase: UInt32
        let sequence: UInt64
    }
    private enum Source: Equatable { case key(UInt16), pointer(Int) }
    private struct Press {
        let source: Source
        let button: BlowButton
        let down: TimeInterval
        let turn: Turn
    }

    let board: BlowView
    let origin: UInt64
    private let simulated: Bool
    private let uptime: () -> TimeInterval
    private var since: TimeInterval
    private var lastDown: TimeInterval = 0
    private var sequence: UInt64 = 0
    private var scroll = BlowScroll()
    private var press: Press?
    private var returnToBlow = false
    var onCommand: ((UInt32, Turn) -> Bool)?
    var acceptsInput: Bool {
        onCommand != nil && contentView === board &&
        (simulated || (isKeyWindow && isVisible && isOnActiveSpace && occlusionState.contains(.visible)))
    }
    var turn: Turn {
        let state = board.state
        return Turn(token: state.token, round: state.round, phase: state.phase, sequence: sequence)
    }

    init(view: BlowView, origin: UInt64, simulated: Bool, uptime: @escaping () -> TimeInterval) {
        self.board = view
        self.origin = origin
        self.simulated = simulated
        self.uptime = uptime
        since = uptime()
        super.init(view: view, title: "吹泡泡", movable: false)
        acceptsMouseMovedEvents = true
    }

    func reflect(_ state: PvBubbleState) {
        if state.round != turn.round || state.phase != turn.phase {
            // Even an accessibility press without an NSEvent takes its
            // WAIT_WIND fence here, in the systemUptime domain.
            since = uptime()
            clearInput()
        }
        let enteredWind = turn.phase != state.phase && state.phase == PV_BUBBLE_WAIT_WIND
        if turn.phase == PV_BUBBLE_WAIT_WIND && state.phase != turn.phase {
            returnToBlow = firstResponder === board.wind
        }
        board.update(state)
        // Disabling a focused NSButton can move the responder to Close.
        // After a completed release, make the new primary action explicit.
        if enteredWind && board.wind.isEnabled {
            makeFirstResponder(board.wind)
        } else if returnToBlow && state.flags & PV_BUBBLE_CAN_BLOW != 0 {
            returnToBlow = false
            makeFirstResponder(board.blow)
        }
    }

    func clearInput() {
        press?.button.isHighlighted = false
        press = nil
        scroll = BlowScroll()
        sequence &+= 1
    }

    private func perform(_ op: UInt32, for original: Turn) -> Bool {
        guard acceptsInput, turn == original else { return false }
        return onCommand?(op, original) == true
    }

    private var composing: Bool {
        (firstResponder as? NSTextInputClient)?.hasMarkedText() == true
    }

    func accessible(_ button: BlowButton) -> Bool {
        guard acceptsInput, button.window === self, button.isEnabled else { return false }
        if button === board.close { onDismiss?(); return true }
        guard !composing, press == nil else { return false }
        if button === board.blow { return perform(PV_BUBBLE_FIXED, for: turn) }
        return button === board.wind && perform(PV_BUBBLE_WIND, for: turn)
    }

    private func begin(_ source: Source, button: BlowButton, time: TimeInterval) {
        guard press == nil, button.isEnabled, time > since, time > lastDown, time <= uptime() else { return }
        lastDown = time
        if button === board.blow {
            guard board.state.flags & PV_BUBBLE_CAN_BLOW != 0,
                  perform(PV_BUBBLE_BEGIN, for: turn), turn.phase == PV_BUBBLE_BLOWING else { return }
        }
        press = Press(source: source, button: button, down: time, turn: turn)
        button.isHighlighted = true
    }

    private func finish(_ source: Source, time: TimeInterval, inside: Bool) {
        guard let held = press, held.source == source, time >= held.down, time <= uptime() else { return }
        held.button.isHighlighted = false
        press = nil
        guard held.turn == turn else { return }
        if held.button === board.close {
            if inside { onDismiss?() }
        } else if held.button === board.blow {
            _ = perform(inside ? PV_BUBBLE_RELEASE : PV_BUBBLE_RESET, for: held.turn)
        } else if inside {
            _ = perform(PV_BUBBLE_WIND, for: held.turn)
        }
    }

    func lostCapture() {
        guard let held = press, case .pointer = held.source else { return }
        held.button.isHighlighted = false
        press = nil
        if held.button === board.blow { _ = perform(PV_BUBBLE_RESET, for: held.turn) }
    }

    private func pointer(_ event: NSEvent) {
        let time = event.timestamp
        let location = event.locationInWindow
        func inside(_ button: BlowButton) -> Bool {
            button.shape.contains(button.convert(location, from: nil))
        }
        switch event.type {
        case .leftMouseDown:
            guard time > since, time > lastDown, time <= uptime(),
                  event.modifierFlags.intersection([.command, .shift, .option, .control, .function]).isEmpty,
                  let target = board.buttons.first(where: inside), target.isEnabled else { return }
            if press != nil {
                // A new click can dismiss even while Space is held. It
                // cannot steal the hold, move focus, or become a WIND.
                if target === board.close { onDismiss?() }
                else { lostCapture() }
                return
            }
            guard makeFirstResponder(target), firstResponder === target else { return }
            begin(.pointer(event.eventNumber), button: target, time: time)
        case .leftMouseDragged, .leftMouseUp:
            guard let held = press, held.source == .pointer(event.eventNumber) else { return }
            if event.type == .leftMouseUp {
                finish(held.source, time: time, inside: inside(held.button))
            } else if time >= held.down && time <= uptime() {
                held.button.isHighlighted = inside(held.button)
            }
        default: break
        }
    }

    private func keyboard(_ event: NSEvent) -> Bool {
        let code = event.keyCode
        let time = event.timestamp
        if event.type == .keyUp {
            if let held = press, held.source == .key(code) {
                finish(held.source, time: time, inside: firstResponder === held.button)
            }
            return [36, 48, 49, 76].contains(code)
        }
        let flags = event.modifierFlags.intersection(.deviceIndependentFlagsMask)
        if code == 53 { onDismiss?(); return true }
        if code == 48 && (flags.isEmpty || flags == .shift) {
            guard press == nil, !event.isARepeat, time > since, time > lastDown, time <= uptime() else { return true }
            lastDown = time
            returnToBlow = false
            let buttons = board.buttons
            let start = buttons.firstIndex { firstResponder === $0 } ?? 0
            for i in 1...buttons.count {
                let b = buttons[(start + buttons.count + (flags.isEmpty ? i : -i)) % buttons.count]
                if b.isEnabled { makeFirstResponder(b); break }
            }
            return true
        }
        guard [36, 49, 76].contains(code) else { return false }
        guard flags.isEmpty || (code == 76 && flags == .numericPad),
              !event.isARepeat, time > since, time > lastDown, time <= uptime(),
              let button = firstResponder as? BlowButton, button.isEnabled else { return true }
        if button === board.close { onDismiss?(); return true }
        if code == 49 {
            begin(.key(code), button: button, time: time)
        } else if press == nil {
            lastDown = time
            _ = accessible(button)
        }
        return true
    }

    @discardableResult
    func wheel(at point: CGPoint, precise: Bool, phase: NSEvent.Phase, momentum: NSEvent.Phase,
               vertical: CGFloat, stamp: TimeInterval) -> Bool {
        guard acceptsInput, press == nil, !composing, board.state.flags & PV_BUBBLE_CAN_WIND != 0,
              board.visibleRect.contains(point), board.shape.contains(point) else {
            scroll = BlowScroll()
            return false
        }
        let original = turn
        guard scroll.wind(precise: precise, phase: phase, momentum: momentum, vertical: vertical,
                          stamp: stamp, since: since, now: uptime()) else { return false }
        return perform(PV_BUBBLE_WIND, for: original)
    }

    private func handle(_ event: NSEvent) -> Bool {
        guard acceptsInput, event.windowNumber == windowNumber else { return false }
        if composing { onDismiss?(); return false }
        switch event.type {
        case .keyDown, .keyUp:
            return keyboard(event)
        case .leftMouseDown, .leftMouseUp, .leftMouseDragged:
            pointer(event)
            return true
        case .scrollWheel:
            if !event.modifierFlags.intersection([.command, .shift, .option, .control]).isEmpty {
                scroll = BlowScroll()
                return false
            }
            return wheel(at: board.convert(event.locationInWindow, from: nil),
                         precise: event.hasPreciseScrollingDeltas, phase: event.phase, momentum: event.momentumPhase,
                         vertical: event.scrollingDeltaY, stamp: event.timestamp)
        case .mouseMoved:
            // On older macOS this local non-drag event is also evidence
            // that the previous pointer track ended without its mouseUp.
            if let held = press, event.timestamp > held.down { lostCapture() }
            return false
        default: return false
        }
    }

    override func sendEvent(_ event: NSEvent) {
        if !handle(event) { super.sendEvent(event) }
    }

    override func performKeyEquivalent(with event: NSEvent) -> Bool {
        handle(event) || super.performKeyEquivalent(with: event)
    }

    #if compiler(>=6.2)
    @available(macOS 26.0, *)
    override func mouseCancelled(with event: NSEvent) { lostCapture() }
    #endif
}
