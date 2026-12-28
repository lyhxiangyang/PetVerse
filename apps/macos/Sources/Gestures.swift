import AppKit

/// No global event tap or synthetic reposts. Mouse-up is still delivered to the
/// pressed view when the pointer leaves its original (possibly moving) window.
struct PetGesture {
    struct Limits {
        let doubleClick: TimeInterval
        let movement: CGFloat

        @MainActor static func system() -> Self {
            // AppKit's press recognizer defaults to the system double-click
            // movement tolerance, in screen points. A pan alone fires on jitter.
            let distance = NSPressGestureRecognizer().allowableMovement
            return Limits(doubleClick: NSEvent.doubleClickInterval,
                          movement: distance > 0 && distance.isFinite ? distance : 6)
        }
    }

    enum Result: Equatable {
        case none, touch(PetEvent), chat, drag(CGPoint), release(CGPoint)
    }

    private struct Press {
        let point: CGPoint
        let offset: CGPoint
        let limits: Limits
        let isSecond: Bool
        let touch: PetEvent?
        var dragging = false
        var samples = PointerSamples()
    }

    private var press: Press?
    private var pending: (deadline: TimeInterval, touch: PetEvent?)?
    var deadline: TimeInterval? { pending?.deadline }
    var pendingTouch: PetEvent? { pending?.touch }
    var isDown: Bool { press != nil }
    var dragging: Bool { press?.dragging == true }

    mutating func down(at point: CGPoint, origin: CGPoint, time: TimeInterval,
                       clickCount: Int, limits: Limits, touch: PetEvent? = .pat) -> Result {
        // clickCount accounts for both the system's timing and spatial slop.
        let second = clickCount >= 2 && deadline.map { time <= $0 } == true
        let settle: Result = second ? .none : pendingTouch.map(Result.touch) ?? .none
        pending = nil
        var next = Press(point: point, offset: CGPoint(x: point.x - origin.x, y: point.y - origin.y),
                         limits: limits, isSecond: second, touch: touch)
        next.samples.add(point, time)
        press = next
        return settle
    }

    mutating func move(to point: CGPoint, time: TimeInterval) -> Result {
        guard var held = press else { return .none }
        held.samples.add(point, time)
        if hypot(point.x - held.point.x, point.y - held.point.y) > held.limits.movement {
            held.dragging = true
        }
        press = held
        guard held.dragging else { return .none }
        return .drag(CGPoint(x: point.x - held.offset.x, y: point.y - held.offset.y))
    }

    mutating func up(at point: CGPoint, time: TimeInterval) -> Result {
        guard var held = press else { return .none }
        press = nil
        if held.dragging {
            held.samples.add(point, time)
            return .release(held.samples.velocity)
        }
        if held.isSecond { return .chat }
        guard time.isFinite else { return .none }
        pending = (time + held.limits.doubleClick, held.touch)
        return .none
    }

    mutating func settle(at time: TimeInterval) -> Result {
        guard let deadline, time >= deadline else { return .none }
        defer { pending = nil }
        return pendingTouch.map(Result.touch) ?? .none
    }

    mutating func cancel() -> Bool {
        defer {
            press = nil
            pending = nil
        }
        return dragging
    }
}

// Positions are desktop points after the AppKit y flip, before the core clamps
// the pet to the work area. A flick can start or finish against a boundary.
private struct PointerSamples {
    private var points: [(point: CGPoint, t: TimeInterval)] = []
    private var lastMotion: TimeInterval?

    mutating func add(_ point: CGPoint, _ t: TimeInterval) {
        guard t.isFinite, point.x.isFinite, point.y.isFinite else {
            self = PointerSamples()
            return
        }
        if let last = points.last {
            if t < last.t || t - last.t > 0.1 + 1e-6 {
                self = PointerSamples()
            } else {
                if hypot(point.x - last.point.x, point.y - last.point.y) >= 0.5 { lastMotion = t }
                if last.t == t { points.removeLast() }
            }
        }
        points.append((point, t))
        points.removeAll { t - $0.t > 0.1 + 1e-6 }
    }

    var velocity: CGPoint {
        guard let first = points.first, let last = points.last, let lastMotion,
              last.t - lastMotion < 0.05 - 1e-6,
              last.t - first.t >= 0.008 - 1e-6 else { return .zero }
        let dt = last.t - first.t
        let v = CGPoint(x: (last.point.x - first.point.x) / dt,
                        y: (last.point.y - first.point.y) / dt)
        return v.x.isFinite && v.y.isFinite ? v : .zero
    }
}
