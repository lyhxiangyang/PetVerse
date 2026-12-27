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
        case none, pat, chat, drag(CGPoint), release(CGFloat)
    }

    private struct Press {
        let point: CGPoint
        let offset: CGPoint
        let limits: Limits
        let isSecond: Bool
        var dragging = false
        var samples = HorizontalSamples()
    }

    private var press: Press?
    private(set) var deadline: TimeInterval?
    var isDown: Bool { press != nil }
    var dragging: Bool { press?.dragging == true }

    mutating func down(at point: CGPoint, origin: CGPoint, time: TimeInterval,
                       clickCount: Int, limits: Limits) -> Result {
        // clickCount accounts for both the system's timing and spatial slop.
        let second = clickCount >= 2 && deadline.map { time <= $0 } == true
        let settle: Result = deadline != nil && !second ? .pat : .none
        deadline = nil
        var next = Press(point: point, offset: CGPoint(x: point.x - origin.x, y: point.y - origin.y),
                         limits: limits, isSecond: second)
        next.samples.add(point.x, time)
        press = next
        return settle
    }

    mutating func move(to point: CGPoint, time: TimeInterval) -> Result {
        guard var held = press else { return .none }
        held.samples.add(point.x, time)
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
            held.samples.add(point.x, time)
            return .release(held.samples.speed(at: time))
        }
        if held.isSecond { return .chat }
        deadline = time + held.limits.doubleClick
        return .none
    }

    mutating func settle(at time: TimeInterval) -> Result {
        guard let deadline, time >= deadline else { return .none }
        self.deadline = nil
        return .pat
    }

    mutating func cancel() -> Result {
        defer {
            press = nil
            deadline = nil
        }
        return dragging ? .release(0) : .none
    }
}

private struct HorizontalSamples {
    private var points: [(x: CGFloat, t: TimeInterval)] = []
    private var lastMotion: TimeInterval?

    mutating func add(_ x: CGFloat, _ t: TimeInterval) {
        if let last = points.last {
            guard t >= last.t else { return }
            if abs(x - last.x) >= 0.5 { lastMotion = t }
            if last.t == t { points.removeLast() }
        }
        points.append((x, t))
        points.removeAll { t - $0.t > 0.1 + 1e-6 }
    }

    func speed(at time: TimeInterval) -> CGFloat {
        guard let lastMotion, time - lastMotion < 0.05 - 1e-6,
              let first = points.first, let last = points.last,
              last.t - first.t >= 0.008 - 1e-6 else { return 0 }
        // The core alone applies its body-width threshold and limits travel.
        return (last.x - first.x) / (last.t - first.t)
    }
}
