import AppKit

/// CG's front-to-back list already uses the core's global, top-left point
/// coordinates. Only the AppKit visibleFrame needs Desktop.flip. Keep the full
/// rectangle even when its top or one side is on a different display.
@MainActor
enum WindowSnapshot {
    static func current(in area: CGRect, fixtures: Set<CGWindowID>? = nil) -> [PvWindow] {
        guard let rows = CGWindowListCopyWindowInfo([.optionOnScreenOnly, .excludeDesktopElements],
                                                    kCGNullWindowID) as? [NSDictionary] else { return [] }
        return select(rows, in: area, fixtures: fixtures) { pid in
            guard let app = NSRunningApplication(processIdentifier: pid) else { return false }
            return app.activationPolicy == .regular && !app.isTerminated && !app.isHidden
        }
    }

    /// Use keyed access on the system dictionaries. Do not decode names,
    /// titles or other application data, or retain the dictionaries.
    static func select(_ rows: [NSDictionary], in area: CGRect, fixtures: Set<CGWindowID>? = nil,
                       isRegular: (pid_t) -> Bool) -> [PvWindow] {
        var windows: [PvWindow] = []
        var owners: [pid_t: Bool] = [:]
        let ownPID = getpid()
        for row in rows {
            guard let pid = (row[kCGWindowOwnerPID] as? NSNumber)?.int32Value, pid > 0 else { continue }
            // The probe only admits its own two fixtures. Normal use always
            // excludes this process, including its menus and chat windows.
            guard fixtures == nil ? pid != ownPID : pid == ownPID else { continue }
            guard let id = (row[kCGWindowNumber] as? NSNumber)?.uint32Value, id != 0,
                  fixtures?.contains(id) ?? true,
                  row[kCGWindowLayer] as? Int == Int(CGWindowLevelForKey(.normalWindow)),
                  row[kCGWindowIsOnscreen] as? Bool == true,
                  let alpha = row[kCGWindowAlpha] as? Double, alpha > 0,
                  let bounds = row[kCGWindowBounds] as? NSDictionary,
                  let rect = CGRect(dictionaryRepresentation: bounds),
                  rect.size.width > 0, rect.size.height > 0, rect.minX.isFinite, rect.minY.isFinite,
                  rect.maxX.isFinite, rect.maxY.isFinite, !rect.intersection(area).isEmpty else { continue }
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
