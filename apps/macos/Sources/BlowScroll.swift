import AppKit

/// A single local gesture. The input clock only rejects stale events. The
/// simulation still owns the independent 2.4 second limit.
struct BlowScroll {
    private var sum: CGFloat?
    private var previous: TimeInterval = 0

    mutating func wind(precise: Bool, phase: NSEvent.Phase, momentum: NSEvent.Phase,
                       vertical: CGFloat, stamp: TimeInterval, since: TimeInterval, now: TimeInterval) -> Bool {
        guard since > 0, stamp > since, stamp <= now, now.isFinite, stamp > previous,
              momentum.isEmpty, vertical.isFinite else { sum = nil; return false }
        previous = stamp
        if !precise {
            sum = nil
            return phase.isEmpty && vertical != 0
        }
        if phase == .began { sum = 0 }
        guard phase == .began || phase == .changed, let prior = sum else { sum = nil; return false }
        let distance = prior + vertical
        guard distance.isFinite else { sum = nil; return false }
        if abs(distance) < 6 { sum = distance; return false }
        sum = nil
        return true
    }
}
