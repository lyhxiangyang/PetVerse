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
    private let query: Query
    private var readyEpoch: UInt64?
    // Age on the core clock, not wall time since the end of a capture.
    private var age: UInt32 = 0
    private(set) var covered = false

    init(query: @escaping Query) { self.query = query }

    func ready(for engine: Engine) -> Bool { readyEpoch == engine.epoch }

    func allow(_ ready: Bool, engine: Engine) {
        guard engine.epoch != 0, ready != self.ready(for: engine) else { return }
        if engine.scene(ready ? PV_ROAM_READY : PV_ROAM_BUSY) {
            readyEpoch = ready ? engine.epoch : nil
        }
    }

    func invalidate(_ engine: Engine) {
        allow(false, engine: engine)
        if engine.frame.has(PV_FLAG_ROAM_AIR) { engine.scene(PV_ROAM_FAILED) }
        age = 0
    }

    /// A single ordered list serves both full-screen detection and physics.
    /// Keep the original rectangles, including negative and offscreen edges.
    private func sample(_ engine: Engine, _ desktop: Desktop, _ display: Desktop.Display) {
        let start = engine.uptime()
        let result = query(desktop.flip(display.frame))
        let gate = desktop.gate(on: display, snapshot: result)
        covered = gate == PV_PRO_BLOCKED
        let work = desktop.flip(display.usable)
        let rows = result.windows.filter {
            $0.left < work.maxX && $0.right > work.minX && $0.top < work.maxY && $0.bottom > work.minY
        }
        let valid = gate == PV_PRO_UNAVAILABLE && result.complete && engine.uptime() <= start + 0.100
        engine.scene(valid ? PV_ROAM_FRESH : PV_ROAM_FAILED, windows: valid ? rows : [])
    }

    func advance(_ engine: Engine, by dt: UInt32, on desktop: Desktop, display: Desktop.Display,
                 interrupting: Bool) -> Bool {
        covered = false
        let airborne = engine.frame.has(PV_FLAG_ROAM_AIR)
        if airborne && dt > 0 {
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
        if dt > 0 && !interrupting && engine.frame.has(PV_FLAG_SCENE_DUE) {
            sample(engine, desktop, display)
        }
        // A successful third ground reply samples at the END of that step.
        // Every subsequent capture samples at the START of its step.
        age = airborne && engine.frame.has(PV_FLAG_ROAM_AIR) ? age + dt : 0
        return true
    }
}
