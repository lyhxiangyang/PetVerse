import Foundation

extension Engine {
    /// Never send a previous observation again. A nil result is a failed
    /// observation, distinct from an empty, freshly observed desktop.
    @discardableResult
    func scene(_ operation: UInt32, windows: [PvWindow] = []) -> Bool {
        let status = windows.withUnsafeBufferPointer { rows in
            pv_roam_scene(handle, epoch, operation, rows.isEmpty ? nil : rows.baseAddress, UInt32(rows.count))
        }
        // A rejected sample may revoke the route. Read that pose too.
        return step(0) && status == PV_PACK_OK
    }
}

extension WindowSnapshot.Result {
    var complete: Bool {
        guard reliable, windows.count < 256 else { return false }
        var seen = Set<UInt64>()
        return windows.allSatisfy {
            $0.id != 0 && seen.insert($0.id).inserted &&
            $0.left.isFinite && $0.right.isFinite && $0.top.isFinite && $0.bottom.isFinite &&
            $0.left < $0.right && $0.top < $0.bottom
        }
    }
}

/// AppKit supplies geometry and awake time only. The core requests each
/// ground check and owns intent, trajectory, target and contact selection.
@MainActor
final class RoamScene {
    typealias Query = (CGRect) -> WindowSnapshot.Result
    typealias Sample = (start: TimeInterval, result: WindowSnapshot.Result)
    var onCapture: ((Sample) -> Void)?
    private let query: Query
    // Optional operation code only, for synthetic scene accounting.
    var onObservation: ((UInt32) -> Void)?
    private var readyEpoch: UInt64?
    // Age on the core clock, not wall time since the end of a capture.
    var age: UInt32 = 0
    private(set) var covered = false

    var approach: Approach?
    var verifiedAt: TimeInterval?
    var clearDisplay = false
    var desktopSafe = false
    let environmentOK: () -> Bool

    init(query: @escaping Query, session: @escaping () -> UInt32) {
        self.query = query
        environmentOK = {
            let result = session()
            return result == PV_PRO_UNAVAILABLE || result == PV_PRO_CLEAR
        }
    }

    func ready(for engine: Engine) -> Bool { readyEpoch == engine.epoch }

    func allow(_ ready: Bool, engine: Engine) {
        guard engine.epoch != 0, ready != self.ready(for: engine) else { return }
        if engine.scene(ready ? PV_ROAM_READY : PV_ROAM_BUSY) {
            readyEpoch = ready ? engine.epoch : nil
            reconcileApproach(engine)
        }
    }

    func invalidate(_ engine: Engine) {
        approach = nil
        verifiedAt = nil
        engine.ledge(PV_LEDGE_RESET)
        allow(false, engine: engine)
        if engine.frame.has(PV_FLAG_ROAM_AIR) { engine.scene(PV_ROAM_FAILED) }
        age = 0
    }

    /// A single ordered list serves both full-screen detection and physics.
    /// Keep the original rectangles, including negative and offscreen edges.
    func capture(_ engine: Engine, _ desktop: Desktop, _ display: Desktop.Display,
                 using sample: Sample? = nil) -> [PvWindow]? {
        let start = sample?.start ?? engine.uptime()
        let result = sample?.result ?? query(desktop.flip(display.frame))
        onCapture?((start, result))
        let gate = desktop.gate(on: display, snapshot: result)
        covered = gate == PV_PRO_BLOCKED
        let work = desktop.flip(display.usable)
        let rows = result.windows.filter {
            $0.left < work.maxX && $0.right > work.minX && $0.top < work.maxY && $0.bottom > work.minY
        }
        // UNAVAILABLE means a reliable full-screen exclusion on macOS,
        // where no permission-free Focus verdict exists. UNKNOWN fails shut.
        let valid = gate == PV_PRO_UNAVAILABLE && result.complete && environmentOK() &&
            (!engine.frame.preparingLift || desktopSafe)
        let end = engine.uptime()
        clearDisplay = valid && end >= start && end <= (start + 0.100).nextUp
        return clearDisplay ? rows : nil
    }

    private func sample(_ engine: Engine, _ desktop: Desktop, _ display: Desktop.Display) {
        let rows = capture(engine, desktop, display)
        engine.scene(rows == nil ? PV_ROAM_FAILED : PV_ROAM_FRESH, windows: rows ?? [])
    }

    func advance(_ engine: Engine, by dt: UInt32, on desktop: Desktop, display: Desktop.Display,
                 interrupting: Bool, deadline: TimeInterval?) -> Bool {
        covered = false
        verifiedAt = nil
        defer { reconcileApproach(engine) }
        let airborne = engine.frame.sampledFlight
        if engine.frame.has(PV_FLAG_CROSS_AIR) && dt > 0 {
            checkCross(engine, dt: dt, desktop: desktop, display: display)
        } else if airborne && dt > 0 {
            if dt > 150 {
                // A capture now cannot describe a missed contact in the past.
                engine.scene(PV_ROAM_FAILED)
            } else if age + dt >= 80 {
                sample(engine, desktop, display)
                age = 0
            }
        }
        guard !covered else { return true }
        guard engine.step(dt) else { return false }
        if dt > 0 && engine.frame.has(PV_FLAG_LEDGE_DUE) {
            verify(engine, on: desktop, display: display, interrupting: interrupting, deadline: deadline)
        } else if dt > 0 && !interrupting && engine.frame.has(PV_FLAG_SCENE_DUE) {
            sample(engine, desktop, display)
        }
        // A successful third ground reply samples at the END of that step.
        // Every subsequent capture samples at the START of its step.
        // A missed 151+ ms step already cleared the prediction. Ensure the
        // following positive step starts with a fresh observation.
        age = airborne && engine.frame.sampledFlight ? min(dt, 150) + age : 0
        return true
    }
}
