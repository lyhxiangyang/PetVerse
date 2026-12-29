import Foundation

extension Engine {
    var ledgeState: PvLedgeState? {
        var state = PvLedgeState()
        guard pv_ledge(handle, epoch, 0, PV_LEDGE_STATE, nil, 0, &state) == PV_PACK_OK,
              state.reserved == 0, (state.phase == PV_LEDGE_PHASE_IDLE) == (state.token == 0)
        else { return nil }
        return state
    }

    @discardableResult
    func ledge(_ operation: UInt32, token: UInt64 = 0, rows: [PvWindow] = []) -> PvLedgeState? {
        var state = PvLedgeState()
        let result = rows.withUnsafeBufferPointer {
            pv_ledge(handle, epoch, token, operation, $0.isEmpty ? nil : $0.baseAddress, UInt32($0.count), &state)
        }
        // Even a refused command may have moved the support. Discard its
        // cleared output. Never retry an old operation with a newer token.
        guard step(0), result == PV_PACK_OK, state.reserved == 0 else {
            _ = ledgeState
            return nil
        }
        return state
    }

    func cancelLedge(token: UInt64? = nil) {
        guard let state = ledgeState, state.token != 0, state.phase != PV_LEDGE_PHASE_AIR,
              token == nil || token == state.token else { return }
        ledge(PV_LEDGE_CANCEL, token: state.token)
    }
}

extension PvFrameEx {
    var sampledFlight: Bool { has(PV_FLAG_ROAM_AIR | PV_FLAG_CROSS_AIR) }
}

extension RoamScene {
    // The one-shot corner deadline shares the animation clock. A corner
    // never issues a geometry request, even when coverage is uncertain.
    func verify(_ engine: Engine, on desktop: Desktop, display: Desktop.Display,
                interrupting: Bool, deadline: TimeInterval?) {
        guard let state = engine.ledgeState else { return }
        let corner = state.phase == PV_LEDGE_PHASE_CORNER
        let limit = (corner ? deadline : launchDeadline) ?? -.infinity
        guard !interrupting, corner || state.phase == PV_LEDGE_PHASE_DUE,
              engine.uptime() <= limit + 0.150 else {
            engine.cancelLedge(token: state.token)
            return
        }
        if corner {
            if clearDisplay && environmentOK() { engine.ledge(PV_LEDGE_VERIFY, token: state.token) }
            else { engine.cancelLedge(token: state.token) }
        } else {
            _ = observe(engine, on: desktop, display: display, operation: PV_LEDGE_VERIFY,
                        token: state.token, expires: limit + 0.150)
        }
    }

    /// Each OPEN, PICK and VERIFY needs its own sample. Ordinary support
    /// samples may veto the locked route, but can never grant a departure.
    @discardableResult
    func observe(_ engine: Engine, on desktop: Desktop, display: Desktop.Display,
                 operation: UInt32, token: UInt64 = 0, expires: TimeInterval = .infinity,
                 using sample: Sample? = nil) -> PvLedgeState? {
        guard let before = engine.ledgeState, operation == PV_LEDGE_SAMPLE || token == before.token else {
            return nil
        }
        let origin = engine.epoch
        let start = engine.uptime()
        let rows = capture(engine, desktop, display, using: sample)
        guard engine.matches(origin), let current = engine.ledgeState, before.token == current.token,
              before.phase == current.phase else { return nil }
        let end = engine.uptime()
        guard let rows, end >= start, end <= expires else {
            engine.ledge(PV_LEDGE_MISS, token: before.token)
            return nil
        }
        let reply = engine.ledge(operation, token: token, rows: rows)
        if reply?.phase == PV_LEDGE_PHASE_READY && (operation == PV_LEDGE_LEFT || operation == PV_LEDGE_RIGHT) {
            launchDeadline = end + 0.420
        }
        return reply
    }

    func checkCross(_ engine: Engine, dt: UInt32, desktop: Desktop, display: Desktop.Display) {
        guard let state = engine.ledgeState, state.phase == PV_LEDGE_PHASE_AIR else { return }
        if dt > 150 || age > 150 {
            engine.ledge(PV_LEDGE_MISS, token: state.token)
            age = 0
        } else if age + dt >= 80 || (state.contact_ms > 0 && dt >= state.contact_ms) {
            observe(engine, on: desktop, display: display, operation: PV_LEDGE_AIR, token: state.token)
            age = 0
        }
    }
}
