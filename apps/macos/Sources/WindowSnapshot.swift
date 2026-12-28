import AppKit

/// CG's front-to-back list already uses the core's global, top-left point
/// coordinates. Only the AppKit visibleFrame needs Desktop.flip. Keep the full
/// rectangle even when its top or one side is on a different display.
@MainActor
enum WindowSnapshot {
    static func current(in area: CGRect) -> [PvWindow] {
        query(in: area).windows
    }

    struct Result {
        let windows: [PvWindow]
        let reliable: Bool
    }

    static func query(in area: CGRect) -> Result {
        guard let rows = CGWindowListCopyWindowInfo([.optionOnScreenOnly, .excludeDesktopElements],
                                                    kCGNullWindowID) as? [NSDictionary], !rows.isEmpty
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
            guard let pid = (row[kCGWindowOwnerPID] as? NSNumber)?.int32Value, pid > 0 else { onFailure(); continue }
            // The probe only admits its own two fixtures. Normal use always
            // excludes this process, including its menus and chat windows.
            guard fixtures == nil ? pid != ownPID : pid == ownPID else { continue }
            guard let layer = row[kCGWindowLayer] as? Int else { onFailure(); continue }
            guard layer == Int(CGWindowLevelForKey(.normalWindow)) else { continue }
            guard let id = (row[kCGWindowNumber] as? NSNumber)?.uint32Value, id != 0,
                  let shown = row[kCGWindowIsOnscreen] as? Bool,
                  let alpha = row[kCGWindowAlpha] as? Double, alpha.isFinite,
                  let bounds = row[kCGWindowBounds] as? NSDictionary,
                  let rect = CGRect(dictionaryRepresentation: bounds),
                  rect.minX.isFinite, rect.minY.isFinite, rect.maxX.isFinite, rect.maxY.isFinite
            else { onFailure(); continue }
            guard fixtures?.contains(id) ?? true, shown, alpha > 0, rect.size.width > 0, rect.size.height > 0,
                  !rect.intersection(area).isEmpty else { continue }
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
