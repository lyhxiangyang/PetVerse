import AppKit
import QuartzCore

/// All live observations are made here, never implicitly by the scheduler.
/// External packs and ordered-out tests get an inert source unless supplied
/// with explicit fixtures. No raw activity data is retained.
@MainActor
struct ProactiveSignals {
    var session: () -> UInt32 = { PV_PRO_UNKNOWN }
    var idle: () -> Double? = { nil }
    var reader: () -> Bool = { false }
    var observeReader: (@escaping () -> Void) -> NSKeyValueObservation? = { _ in nil }
    var contrast: () -> Bool = { false }
    var present: (ProactivePanel) -> Void = { _ in }
    var visible: (NSWindow) -> Bool = { _ in false }

    static var system: Self {
        Self(session: {
            guard let session = CGSessionCopyCurrentDictionary() as? [String: Any],
                  let console = session[kCGSessionOnConsoleKey as String] as? Bool,
                  let loggedIn = session[kCGSessionLoginDoneKey as String] as? Bool
            else { return PV_PRO_UNKNOWN }
            // macOS offers no permission-free Focus verdict. A failed session
            // check, Space mismatch or occluded pet must never use this fallback.
            return console && loggedIn ? PV_PRO_UNAVAILABLE : PV_PRO_BLOCKED
        }, idle: {
            guard let any = CGEventType(rawValue: UInt32.max) else { return nil }
            return CGEventSource.secondsSinceLastEventType(.combinedSessionState, eventType: any)
        }, reader: {
            NSWorkspace.shared.isVoiceOverEnabled
        }, observeReader: { changed in
            NSWorkspace.shared.observe(\.isVoiceOverEnabled, options: [.new]) { _, _ in
                DispatchQueue.main.async { changed() }
            }
        }, contrast: {
            NSWorkspace.shared.accessibilityDisplayShouldIncreaseContrast
        }, present: { window in
            window.display()
            if window.manual {
                window.makeKeyAndOrderFront(nil)
            } else {
                window.orderFrontRegardless()
            }
            window.displayIfNeeded()
            CATransaction.flush()
        }, visible: {
            $0.isVisible && $0.isOnActiveSpace && $0.occlusionState.contains(.visible) && !NSApp.isHidden
        })
    }

    func sample() -> UInt32 {
        guard let seconds = idle() else { return PV_PRO_NO_SOURCE }
        guard seconds.isFinite, seconds >= 0 else { return PV_PRO_BAD_SAMPLE }
        return seconds < 20 ? PV_PRO_ACTIVE : (seconds <= 90 ? PV_PRO_PAUSE : PV_PRO_AWAY)
    }
}

extension Desktop {
    func gate(on display: Display, snapshot: WindowSnapshot.Result) -> UInt32 {
        let a = display.frame, b = display.usable
        guard snapshot.reliable, a.contains(b), !b.isEmpty else { return PV_PRO_UNKNOWN }
        // Auto-hiding both bars needn't exclude a normal desktop. A reliable
        // snapshot with no covering window still distinguishes that case.
        // A full-size rectangle could also be a maximized window. Fail closed.
        if abs(a.minX-b.minX) <= 1 && abs(a.minY-b.minY) <= 1 &&
           abs(a.maxX-b.maxX) <= 1 && abs(a.maxY-b.maxY) <= 1 {
            let area = flip(a)
            if snapshot.windows.contains(where: {
                $0.left <= area.minX + 1 && $0.right >= area.maxX - 1 &&
                $0.top <= area.minY + 1 && $0.bottom >= area.maxY - 1
            }) { return PV_PRO_UNKNOWN }
        }
        return covered(display, windows: { _ in snapshot.windows }) ? PV_PRO_BLOCKED : PV_PRO_UNAVAILABLE
    }
}
