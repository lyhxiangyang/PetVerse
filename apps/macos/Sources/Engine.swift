import Foundation

enum PetError: LocalizedError {
    case incompatibleCore, unavailableData, pack(String), test(String)

    var errorDescription: String? {
        switch self {
        case .incompatibleCore: return "程序和动作引擎的版本不一致，请重新构建 PetVerse。"
        case .unavailableData: return "无法打开本地存档。请检查磁盘空间和写入权限后再试。"
        case .pack(let reason), .test(let reason): return reason
        }
    }
}

enum PetEvent: UInt32 {
    case pat = 1, walk, sit, stand, pause, resume, size96, size104
    case reduceMotion, normalMotion, openChat, closeChat, recover
    case pointerEnter, pointerLeave, run
}

enum ReplyKind: UInt32, CaseIterable {
    case greet, cuddle, joke

    var title: String {
        switch self {
        case .greet: return "打招呼"
        case .cuddle: return "撒个娇"
        case .joke: return "讲笑话"
        }
    }
}

extension PvFrameEx {
    var x: Double { base.x }
    var y: Double { base.y }
    var size: Double { base.size }
    var tile: UInt32 { base.tile }
    var facing_left: UInt32 { base.facing_left }
    var next_ms: UInt32 { base.next_ms }
    var mood: UInt32 { base.mood }
    var paused: UInt32 { base.paused }
    var reduced: UInt32 { base.reduced }
    var rect: CGRect { CGRect(x: x, y: y, width: size, height: size) }
    var hasPet: Bool { base.adopted != 0 }
    func has(_ flag: UInt32) -> Bool { flags & flag != 0 }
    var idle: Bool { has(PV_FLAG_IDLE) }
    var flying: Bool { has(PV_FLAG_AIRBORNE) }
    var awaitingHighFive: Bool { has(PV_FLAG_CAN_ACCEPT) }

    func poseChanged(since prior: PvFrameEx) -> Bool {
        prior.clip != clip || prior.tile != tile || prior.physical != physical ||
            prior.facing_left != facing_left || prior.zone_set != zone_set || prior.flags != flags
    }
}

struct TouchTicket: Equatable {
    let token: UInt64
    let accepting: Bool
}

/// The handle, input events and wakeups all belong to AppKit's main actor.
@MainActor
final class Engine {
    typealias CalendarClock = () -> (unixMS: Int64, offsetMinutes: Int32)

    let handle: UnsafeMutableRawPointer
    let art: Artwork
    let persistent: Bool
    let uptime: () -> TimeInterval
    private let calendarClock: CalendarClock
    private(set) var stationarySince: TimeInterval?
    private(set) var hostFlags: UInt32?
    private(set) var savePending = false
    private(set) var frame = PvFrameEx()

    enum Storage {
        case memory
        case file(URL)
    }

    init(art: Artwork, storage: Storage,
         uptime: @escaping () -> TimeInterval = { ProcessInfo.processInfo.systemUptime },
         calendarClock: @escaping CalendarClock = {
             let date = Date()
             return (Int64((date.timeIntervalSince1970 * 1000).rounded(.down)),
                     Int32(TimeZone.current.secondsFromGMT(for: date) / 60))
         }) throws {
        self.uptime = uptime
        self.calendarClock = calendarClock
        self.art = art
        let path: String
        switch storage {
        case .memory:
            persistent = false
            path = ":memory:"
        case .file(let database):
            persistent = true
            try FileManager.default.createDirectory(at: database.deletingLastPathComponent(),
                                                    withIntermediateDirectories: true)
            path = database.path
        }
        guard let context = path.withCString({ pv_open_pack($0, art.pack.handle) }) else {
            throw PetError.unavailableData
        }
        handle = context
        guard step(0) else { throw PetError.incompatibleCore }
    }

    deinit { pv_close(handle) }

    /// Calendar boundaries never advance animation. A busy store still accepts
    /// the supplied host mask. Retry only on the next event, never on a timer.
    @discardableResult
    func sync(_ flags: UInt32) -> Bool {
        let clock = calendarClock()
        let status = pv_life_sync(handle, clock.unixMS, clock.offsetMinutes, flags)
        guard status == PV_PACK_OK || status == PV_LIFE_STORAGE else { return false }
        if flags != hostFlags { stationarySince = nil }
        hostFlags = flags
        savePending = status == PV_LIFE_STORAGE
        return (flags == PV_HOST_EXIT || step(0)) && !savePending
    }

    var life: PvLifeSnapshot? {
        var value = PvLifeSnapshot()
        guard pv_life_snapshot(handle, &value) == PV_PACK_OK, value.days >= 1 else { return nil }
        return value
    }

    private func retrySave() {
        if savePending, hostFlags == 0 { sync(0) }
    }

    /// Subtract absolute millisecond readings so fractional ticks don't drift.
    static func elapsed(from start: TimeInterval, to end: TimeInterval) -> UInt32 {
        UInt32(clamping: Int64((end * 1000).rounded()) - Int64((start * 1000).rounded()))
    }

    @discardableResult
    func step(_ milliseconds: UInt32) -> Bool {
        var newFrame = PvFrameEx()
        let info = art.pack.info
        guard pv_step_ex(handle, milliseconds, &newFrame) == PV_PACK_OK,
              newFrame.x.isFinite, newFrame.y.isFinite, newFrame.size.isFinite,
              !newFrame.hasPet || ((newFrame.size == 96 || newFrame.size == 104) &&
                  newFrame.facing_left <= 1 && newFrame.physical < info.physical_count &&
                  newFrame.tile < info.logical_count && newFrame.clip < info.clip_count &&
                  newFrame.zone_set <= info.zone_count) else {
            frame.base.next_ms = 0
            return false
        }
        frame = newFrame
        if frame.hasPet && frame.idle && frame.next_ms == 0 && (hostFlags ?? 0) == 0 {
            if stationarySince == nil || milliseconds > 0 { stationarySince = uptime() }
        } else {
            stationarySince = nil
        }
        return true
    }

    /// An open conversation or a pause may put the core to sleep indefinitely.
    /// Charge that interval once, while the pause is still in force. Mouse-down
    /// does not mutate the core, and a drag supersedes the old idle pose.
    @discardableResult
    func settleIdle() -> UInt32 {
        guard let start = stationarySince else { return 0 }
        let delta = Self.elapsed(from: start, to: uptime())
        if delta > 0 { step(delta) }
        return delta
    }

    var name: String { readString { pv_name(handle, $0, $1) } }

    func save(name: String, renaming: Bool) -> Bool {
        guard !name.utf8.contains(0) else { return false }
        settleIdle()
        if !renaming && !sync(hostFlags ?? 0) { return false }
        let result = name.withCString { renaming ? pv_rename(handle, $0) : pv_adopt(handle, $0) }
        step(0)
        return result == 0
    }

    func bounds(_ rect: CGRect) {
        if hostFlags == nil { sync(0) }
        settleIdle()
        pv_bounds(handle, rect.minX, rect.minY, rect.maxX, rect.maxY)
        step(0)
    }

    var support: UInt64 { pv_support(handle) }

    @discardableResult
    func perform(_ index: UInt32) -> Bool {
        settleIdle()
        retrySave()
        let result = pv_perform(handle, index)
        return step(0) && result == PV_PACK_OK
    }

    func probe(_ displayed: PvFrameEx, u: Double, v: Double) -> TouchTicket? {
        guard displayed.has(PV_FLAG_TAPPABLE),
              !displayed.has(PV_FLAG_INVITING) || displayed.awaitingHighFive else { return nil }
        var visible = displayed
        let token = pv_probe_touch(handle, &visible, u, v)
        return token == 0 ? nil : TouchTicket(token: token, accepting: displayed.awaitingHighFive)
    }

    func cancel(_ ticket: TouchTicket) {
        pv_cancel_touch(handle, ticket.token)
    }

    func commit(_ ticket: TouchTicket) -> Int32 {
        settleIdle()
        retrySave()
        let result = pv_commit_touch(handle, ticket.token)
        step(0)
        return result
    }

    func windows(_ snapshot: [PvWindow]) {
        // A quiet pet can become airborne here. Settle passive time before
        // changing its support so none of it gets charged to the new fall.
        settleIdle()
        snapshot.withUnsafeBufferPointer { buffer in
            pv_windows(handle, buffer.isEmpty ? nil : buffer.baseAddress, UInt32(min(256, buffer.count)))
        }
        step(0)
    }

    func drag(to point: CGPoint) {
        pv_drag(handle, point.x, point.y)
        step(0)
    }

    func release(velocity: CGPoint) {
        pv_release_2d(handle, velocity.x, velocity.y)
        step(0)
    }

    func cancelDrag() {
        // Losing capture is not an invitation to attach to the nearest edge.
        pv_release(handle, 0)
        step(0)
    }

    func send(_ event: PetEvent) {
        settleIdle()
        if event != .pointerEnter && event != .pointerLeave { retrySave() }
        pv_event(handle, event.rawValue)
        step(0)
    }

    func reply(_ category: ReplyKind) -> Dialogue? {
        settleIdle()
        var code: UInt32 = 0
        let text = readString { pv_reply_ex(handle, category.rawValue, $0, $1, &code) }
        guard !text.isEmpty, let style = BubbleStyle(code: code) else { return nil }
        step(0)
        return Dialogue(text: text, style: style)
    }

    func readString(_ fill: (UnsafeMutablePointer<CChar>, UInt32) -> UInt32) -> String {
        var buffer = [CChar](repeating: 0, count: 512)
        let count = Int(fill(&buffer, UInt32(buffer.count)))
        guard (1..<buffer.count).contains(count), buffer[count] == 0 else { return "" }
        return buffer.withUnsafeBytes { String(decoding: $0.prefix(count), as: UTF8.self) }
    }
}
