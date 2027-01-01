import Foundation

enum PetError: LocalizedError {
    case incompatibleCore, unavailableData, pack(String), test(String), profile(Int32)

    var errorDescription: String? {
        switch self {
        case .incompatibleCore: return "程序和动作引擎的版本不一致，请重新构建 PetVerse。"
        case .unavailableData: return "无法打开本地存档。请检查磁盘空间和写入权限后再试。"
        case .profile(PV_STORE_BUSY): return "档案正忙，请稍后再试。"
        case .profile(PV_STORE_CORRUPT): return "档案损坏，已保留原文件。"
        case .profile(PV_STORE_VERSION): return "档案版本不兼容，已保留原文件。"
        case .profile(PV_PACK_MISMATCH): return "角色与档案不符，请重新打开应用。"
        case .profile(PV_PACK_CONFLICT): return "档案存在冲突，请检查伙伴或角色版本。"
        case .profile(PV_STALE_EPOCH): return "档案已更改，请重新打开应用。"
        case .profile: return "无法读写档案，请检查磁盘和权限。"
        case .pack(let reason), .test(let reason): return reason
        }
    }
}

enum PetEvent: UInt32 {
    case walk = 2, sit, stand, pause, resume, size96, size104
    case reduceMotion, normalMotion, openChat, closeChat, recover
    case pointerEnter, pointerLeave, run
}

enum ReplyKind: UInt32, CaseIterable {
    case greet, cuddle, joke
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
    var preparingLift: Bool { event == PV_EVT_ROAM_FLY_READY || event == PV_EVT_ROAM_HOP_READY }
    var awaitingHighFive: Bool { has(PV_FLAG_CAN_ACCEPT) }

    func poseChanged(since prior: PvFrameEx) -> Bool {
        prior.clip != clip || prior.tile != tile || prior.physical != physical ||
            prior.facing_left != facing_left || prior.zone_set != zone_set || prior.flags != flags
    }
}

struct TouchTicket: Equatable {
    let epoch: UInt64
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
    let mode: UInt32
    var preview: Bool { mode == PV_OPEN_PREVIEW }
    var allowsMultiple: Bool { persistent && mode == PV_OPEN_LOCAL }
    private(set) var speech: FrameworkSpeech
    private(set) var companionAbilities: UInt32 = 0
    private(set) var epoch: UInt64 = 0
    var menuLabels: [String] { speech.performances }
    let uptime: () -> TimeInterval
    private let calendarClock: CalendarClock
    private(set) var stationarySince: TimeInterval?
    private var menuHeld = false

    func holdMenu(_ held: Bool) {
        menuHeld = held
        if stationarySince != nil { stationarySince = uptime() }
    }
    private(set) var hostFlags: UInt32?
    private(set) var savePending = false
    private(set) var lifeStatus = PV_PACK_OK
    private(set) var liveSyncVersion: UInt64 = 0
    #if PETVERSE_DEV
    var rejectDeskRead: ((PvDesktopState) -> Bool)?
    #endif
    private(set) var nameStatus = PV_PACK_OK
    private(set) var preferenceStatus = PV_PACK_OK
    private(set) var frame = PvFrameEx()

    enum Storage {
        case memory, preview
        case file(URL) // LOCAL fixture for the original multi-instance regressions
        case single(URL)
    }

    nonisolated static func currentClock() -> (Int64, Int32) {
        let date = Date()
        return (Int64((date.timeIntervalSince1970 * 1000).rounded(.down)),
                Int32(TimeZone.current.secondsFromGMT(for: date) / 60))
    }

    init(art: Artwork, storage: Storage,
         uptime: @escaping () -> TimeInterval = { ProcessInfo.processInfo.systemUptime },
         calendarClock: @escaping CalendarClock = Engine.currentClock) throws {
        self.uptime = uptime
        self.calendarClock = calendarClock
        self.art = art
        let path: String
        switch storage {
        case .memory, .preview:
            if case .preview = storage { mode = PV_OPEN_PREVIEW } else { mode = PV_OPEN_LOCAL }
            persistent = false
            path = ":memory:"
        case .file(let database), .single(let database):
            if case .single = storage { mode = PV_OPEN_SINGLE } else { mode = PV_OPEN_LOCAL }
            persistent = true
            do {
                try FileManager.default.createDirectory(at: database.deletingLastPathComponent(),
                                                        withIntermediateDirectories: true)
            } catch { throw PetError.profile(PV_LIFE_STORAGE) }
            path = database.path
        }
        var context: UnsafeMutableRawPointer?
        let openingMode = mode
        let status = path.withCString { pv_open_pack_ex($0, art.pack.handle, openingMode, &context) }
        guard status == PV_PACK_OK, let context else {
            throw mode == PV_OPEN_SINGLE ? PetError.profile(status) : PetError.unavailableData
        }
        guard let copy = FrameworkSpeech(handle: context, pack: art.pack, mode: openingMode) else {
            pv_close(context)
            throw PetError.incompatibleCore
        }
        handle = context
        speech = copy
        guard let current = identity else { throw PetError.incompatibleCore }
        epoch = current.epoch
        guard step(0), frame.hasPet == (epoch != 0) else { throw PetError.incompatibleCore }
    }

    deinit { pv_close(handle) }

    /// The framework supplies role-specific help only after opt-in.
    func enableChain() -> Bool {
        guard art.pack.chainArt != nil, chain(PV_CHAIN_ENABLE) != nil,
              let copy = FrameworkSpeech(handle: handle, pack: art.pack, mode: mode,
                                         abilities: companionAbilities) else { return false }
        speech = copy
        return true
    }

    func enableCompanion(_ mask: UInt32) {
        let op = preview ? PV_COMPANION_FIXTURE : PV_COMPANION_ENABLE
        guard let state = companion(op, arg: mask), state.enabled & ~mask == 0 else { return }
        companionAbilities = state.enabled
        if let copy = FrameworkSpeech(handle: handle, pack: art.pack, mode: mode, abilities: state.enabled) {
            speech = copy
        }
    }

    /// Calendar boundaries never advance animation. A busy store still accepts
    /// the supplied host mask. Retry only on the next event, never on a timer.
    @discardableResult
    func sync(_ flags: UInt32) -> Bool {
        let clock = calendarClock()
        let status = pv_life_sync(handle, clock.unixMS, clock.offsetMinutes, flags)
        lifeStatus = status
        guard status == PV_PACK_OK || status == PV_LIFE_STORAGE else { return false }
        if flags != hostFlags { stationarySince = nil }
        hostFlags = flags
        savePending = status == PV_LIFE_STORAGE
        let saved = (flags == PV_HOST_EXIT || step(0)) && !savePending
        if saved && flags != PV_HOST_EXIT { liveSyncVersion &+= 1 }
        return saved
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
        guard pv_step_v2(handle, milliseconds, &newFrame) == PV_PACK_OK,
              newFrame.reserved == 0, newFrame.hasPet == (newFrame.input_stamp != 0),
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
        guard !menuHeld, let start = stationarySince else { return 0 }
        let delta = Self.elapsed(from: start, to: uptime())
        if delta > 0 { step(delta) }
        return delta
    }

    var name: String { readString { pv_name(handle, $0, $1) } }

    func save(name: String, renaming: Bool, origin: UInt64? = nil) -> Bool {
        let expected = origin ?? epoch
        guard matches(expected), renaming == (expected != 0), !name.utf8.contains(0) else { return false }
        settleIdle()
        if !renaming && !sync(hostFlags ?? 0) { return false }
        nameStatus = name.withCString { renaming ? pv_rename(handle, expected, $0) : pv_adopt(handle, $0) }
        guard nameStatus == PV_PACK_OK, let current = identity, current.epoch != 0 else { return false }
        epoch = current.epoch
        // A preview can report example availability only after memory adoption.
        // A pack without chain or companion art has no later opt-in refresh.
        if preview && !renaming {
            guard let copy = FrameworkSpeech(handle: handle, pack: art.pack, mode: mode) else { return false }
            speech = copy
        }
        return step(0)
    }

    func switchTo(_ change: CompanionChange, origin: UInt64) -> Bool {
        guard allowsMultiple, matches(origin), origin != 0, hostFlags == 0 else { return false }
        let result: Int32
        switch change {
        case .adopt(let name):
            guard !name.utf8.contains(0) else { return false }
            result = name.withCString { pv_adopt_new(handle, origin, art.pack.handle, $0) }
        case .select(let id):
            result = id.withCString { pv_select_instance(handle, origin, art.pack.handle, $0) }
        }
        guard result == PV_PACK_OK, let current = identity, current.epoch != 0 else { return false }
        if current.epoch != origin {
            epoch = current.epoch
            stationarySince = nil
            hostFlags = nil
            nameStatus = PV_PACK_OK
            preferenceStatus = PV_PACK_OK
            frame = PvFrameEx()
        }
        return true
    }

    func bounds(_ rect: CGRect) {
        if hostFlags == nil { sync(0) }
        settleIdle()
        pv_bounds(handle, rect.minX, rect.minY, rect.maxX, rect.maxY)
        step(0)
    }

    var support: UInt64 { pv_support(handle) }

    @discardableResult
    func perform(_ index: UInt32, origin: UInt64) -> Bool {
        guard matches(origin) else { return false }
        settleIdle()
        retrySave()
        let result = pv_perform(handle, origin, index)
        return step(0) && result == PV_PACK_OK
    }

    func probe(_ displayed: PvFrameEx, u: Double, v: Double) -> TouchTicket? {
        guard displayed.has(PV_FLAG_TAPPABLE) else { return nil }
        var visible = displayed
        let token = pv_probe_touch_v2(handle, &visible, u, v)
        return token == 0 ? nil : TouchTicket(epoch: epoch, token: token, accepting: displayed.awaitingHighFive)
    }

    func intent(_ displayed: PvFrameEx, accepting: Bool, origin: UInt64) -> TouchTicket? {
        guard matches(origin) else { return nil }
        var visible = displayed
        let token = pv_probe_intent(handle, &visible, accepting ? PV_INTENT_ACCEPT : PV_INTENT_PAT)
        return token == 0 ? nil : TouchTicket(epoch: origin, token: token, accepting: accepting)
    }

    func cancel(_ ticket: TouchTicket) {
        guard matches(ticket.epoch) else { return }
        pv_cancel_touch(handle, ticket.token)
    }

    func commit(_ ticket: TouchTicket) -> Int32 {
        guard matches(ticket.epoch) else { return PV_STALE_EPOCH }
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
        pv_cancel_drag(handle)
        step(0)
    }

    func send(_ event: PetEvent, origin: UInt64? = nil) {
        let expected = origin ?? epoch
        guard matches(expected) else { return }
        settleIdle()
        if event != .pointerEnter && event != .pointerLeave { retrySave() }
        let status = pv_command(handle, expected, event.rawValue)
        switch event {
        case .size96, .size104, .pause, .resume, .reduceMotion, .normalMotion: preferenceStatus = status
        default: break
        }
        step(0)
    }

    func reply(_ category: ReplyKind, origin: UInt64) -> Dialogue? {
        guard matches(origin) else { return nil }
        settleIdle()
        var code: UInt32 = 0
        let text = readString { pv_reply_ex(handle, origin, category.rawValue, $0, $1, &code) }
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
