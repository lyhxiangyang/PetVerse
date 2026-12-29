import AppKit

/// CG's front-to-back list already uses the core's global, top-left point
/// coordinates. Only the AppKit visibleFrame needs Desktop.flip. Keep the full
/// rectangle even when its top or one side is on a different display.
@MainActor
enum WindowSnapshot {
    struct Result {
        let windows: [PvWindow]
        let reliable: Bool
    }

    static func query(in area: CGRect) -> Result {
        guard let rows = CGWindowListCopyWindowInfo([.optionOnScreenOnly, .excludeDesktopElements],
                                                    kCGNullWindowID) as? [NSDictionary]
        else { return Result(windows: [], reliable: false) }
        var reliable = true
        let windows = select(rows, in: area, onFailure: { reliable = false }) { pid in
            guard let app = NSRunningApplication(processIdentifier: pid) else { reliable = false; return false }
            return app.activationPolicy == .regular && !app.isTerminated && !app.isHidden
        }
        return Result(windows: windows, reliable: reliable && windows.count < 256)
    }

    /// Use keyed access on the system dictionaries. Do not decode names,
    /// titles or other application data, or retain the dictionaries.
    static func select(_ rows: [NSDictionary], in area: CGRect, fixtures: Set<CGWindowID>? = nil,
                       onFailure: () -> Void = {}, isRegular: (pid_t) -> Bool) -> [PvWindow] {
        var windows: [PvWindow] = []
        var owners: [pid_t: Bool] = [:]
        let ownPID = getpid()
        for row in rows {
            let pid = (row[kCGWindowOwnerPID] as? NSNumber)?.int32Value
            if fixtures == nil ? pid == ownPID : pid != ownPID { continue }
            // A known exclusion cannot conceal a normal, visible window.
            // Defer failures until we rule out irrelevant layers and screens.
            let layer = row[kCGWindowLayer] as? Int
            if let layer, layer != Int(CGWindowLevelForKey(.normalWindow)) { continue }
            let shown = row[kCGWindowIsOnscreen] as? Bool
            let alpha = row[kCGWindowAlpha] as? Double
            if shown == false || (alpha.map { $0.isFinite && $0 <= 0 } ?? false) { continue }
            guard let bounds = row[kCGWindowBounds] as? NSDictionary,
                  let rect = CGRect(dictionaryRepresentation: bounds),
                  rect.minX.isFinite, rect.minY.isFinite, rect.maxX.isFinite, rect.maxY.isFinite
            else { onFailure(); continue }
            guard rect.size.width > 0, rect.size.height > 0 else { onFailure(); continue }
            guard !rect.intersection(area).isEmpty else { continue }
            guard let pid, pid > 0, layer != nil, shown == true, alpha?.isFinite == true,
                  let id = (row[kCGWindowNumber] as? NSNumber)?.uint32Value, id != 0
            else { onFailure(); continue }
            guard fixtures?.contains(id) ?? true else { continue }
            if fixtures == nil {
                let regular = owners[pid] ?? isRegular(pid)
                owners[pid] = regular
                guard regular else { continue }
            }
            windows.append(PvWindow(id: UInt64(id), left: rect.minX, top: rect.minY,
                                    right: rect.maxX, bottom: rect.maxY))
            if windows.count == 256 { break }
        }
        return windows
    }
}
