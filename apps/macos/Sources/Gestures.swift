import AppKit

/// No global event tap or synthetic reposts. Mouse-up is still delivered to the
/// pressed view when the pointer leaves its original (possibly moving) window.
struct PetGesture {
    struct Limits {
        let doubleClick: TimeInterval
        let movement: CGFloat

        static let synthetic = Limits(doubleClick: 0.5, movement: 6)

        static func companionWindow(_ seconds: TimeInterval) -> UInt32? {
            guard seconds > 0, seconds <= 2 else { return nil }
            return UInt32(ceil(seconds * 1000))
        }

        @MainActor static func system() -> Self {
            // AppKit's press recognizer defaults to the system double-click
            // movement tolerance, in screen points. A pan alone fires on jitter.
            let distance = NSPressGestureRecognizer().allowableMovement
            return Limits(doubleClick: NSEvent.doubleClickInterval,
                          movement: distance > 0 && distance.isFinite ? distance : 6)
        }
    }

    enum Result: Equatable {
        case none, touch(TouchTicket), chat, drag(CGPoint), release(CGPoint)
    }

    private struct Press {
        let point: CGPoint
        let offset: CGPoint
        let limits: Limits
        let isSecond: Bool
        var touch: TouchTicket?
        var withdrawn = false
        var dragging = false
        var samples = PointerSamples()
    }

    private let discard: (TouchTicket) -> Void
    init(discard: @escaping (TouchTicket) -> Void = { _ in }) { self.discard = discard }

    private var press: Press?
    private var pending: (deadline: TimeInterval, touch: TouchTicket?)?
    var deadline: TimeInterval? { pending?.deadline }
    var pendingTouch: TouchTicket? { pending?.touch }
    var isDown: Bool { press != nil }
    var dragging: Bool { press?.dragging == true }
    var holdsPose: Bool { press?.withdrawn == false && !dragging }

    /// Keep ownership of the physical down for a later drag. A lost,
    /// expired or slipped beat must never become an ordinary delayed tap.
    mutating func withdraw(_ ticket: TouchTicket) {
        if press?.touch == ticket {
            press?.touch = nil
            press?.withdrawn = true
        }
        if pendingTouch == ticket { pending = nil }
    }

    mutating func down(at point: CGPoint, origin: CGPoint, time: TimeInterval,
                       clickCount: Int, limits: Limits, touch: TouchTicket? = nil) -> Result {
        // clickCount accounts for both the system's timing and spatial slop.
        let second = clickCount >= 2 && deadline.map { time < $0 } == true
        let settle: Result = second ? .none : pendingTouch.map(Result.touch) ?? .none
        if second {
            pendingTouch.map(discard)
            touch.map(discard)
        }
        pending = nil
        var next = Press(point: point, offset: CGPoint(x: point.x - origin.x, y: point.y - origin.y),
                         limits: limits, isSecond: second, touch: second ? nil : touch)
        next.samples.add(point, time)
        press = next
        return settle
    }

    mutating func move(to point: CGPoint, time: TimeInterval) -> Result {
        guard var held = press else { return .none }
        held.samples.add(point, time)
        if hypot(point.x - held.point.x, point.y - held.point.y) > held.limits.movement {
            held.touch.map(discard)
            held.touch = nil
            held.dragging = true
        }
        press = held
        guard held.dragging else { return .none }
        return .drag(CGPoint(x: point.x - held.offset.x, y: point.y - held.offset.y))
    }

    mutating func up(at point: CGPoint, time: TimeInterval, releasedAt: TimeInterval? = nil,
                     immediate: Bool = false) -> Result {
        guard var held = press else { return .none }
        press = nil
        if held.dragging {
            held.samples.add(point, time)
            return .release(held.samples.velocity)
        }
        if held.isSecond { return .chat }
        if held.withdrawn { return .none }
        guard time.isFinite else { held.touch.map(discard); return .none }
        if immediate { return held.touch.map(Result.touch) ?? .none }
        pending = ((releasedAt ?? time) + held.limits.doubleClick, held.touch)
        return .none
    }

    mutating func settle(at time: TimeInterval) -> Result {
        guard let deadline, time >= deadline else { return .none }
        defer { pending = nil }
        return pendingTouch.map(Result.touch) ?? .none
    }

    mutating func crossedDisplay() {
        press?.samples.keepLastPoint()
    }

    mutating func cancel() -> Bool {
        defer {
            press?.touch.map(discard)
            pendingTouch.map(discard)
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

    mutating func keepLastPoint() {
        if let last = points.last { points = [last] }
    }

    mutating func add(_ point: CGPoint, _ t: TimeInterval) {
        guard t.isFinite, point.x.isFinite, point.y.isFinite else {
            self = PointerSamples()
            return
        }
        if let last = points.last {
            if t < last.t || t - last.t > 0.1 + 1e-6 {
                points.removeAll(keepingCapacity: true)
            } else if last.t == t {
                points.removeLast()
            }
        }
        points.append((point, t))
        // 留下 100 毫秒缓冲区前紧邻的一点，稀疏事件也能在窗口边界插值。
        while points.count > 1 && t - points[1].t > 0.1 + 1e-6 { points.removeFirst() }
    }

    var velocity: CGPoint {
        guard let first = points.first, let last = points.last,
              last.t - first.t >= 0.008 - 1e-6,
              let moving = points.lastIndex(where: {
                  hypot($0.point.x - last.point.x, $0.point.y - last.point.y) >= 0.5
              }), last.t - points[moving + 1].t < 0.05 - 1e-6 else { return .zero }
        // 用松手前 48 毫秒的真实二维位移。手势更短时按实际时长，限速交给核心。
        let start = max(first.t, last.t - 0.048)
        guard let index = points.lastIndex(where: { $0.t <= start }), index + 1 < points.count else { return .zero }
        let a = points[index], b = points[index + 1]
        let t = (start - a.t) / (b.t - a.t)
        let dx = last.point.x - (a.point.x + (b.point.x - a.point.x) * t)
        let dy = last.point.y - (a.point.y + (b.point.y - a.point.y) * t)
        guard hypot(dx, dy) >= 0.5 else { return .zero }
        let v = CGPoint(x: dx / (last.t - start), y: dy / (last.t - start))
        return v.x.isFinite && v.y.isFinite ? v : .zero
    }
}
