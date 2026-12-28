import Foundation

enum PetError: LocalizedError {
    case incompatibleCore, unavailableData, invalidArt, test(String)

    var errorDescription: String? {
        switch self {
        case .incompatibleCore: return "程序和动作引擎的版本不一致，请重新构建 PetVerse。"
        case .unavailableData: return "无法打开本地存档。请检查磁盘空间和写入权限后再试。"
        case .invalidArt: return "星月的图片不完整，请重新安装 PetVerse。"
        case .test(let reason): return reason
        }
    }
}

enum PetEvent: UInt32 {
    case pat = 1, walk, sit, stand, pause, resume, size96, size104
    case reduceMotion, normalMotion, openChat, closeChat, recover
    case pointerEnter, pointerLeave, run
    // Event codes 17...20 are reserved, independently of the sprite IDs.
    case highFive = 21, wash, stretch, roll, flutter, sneeze
    case touchFace = 28, touchBelly, touchWing, touchPaw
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

extension PvFrame {
    var rect: CGRect { CGRect(x: x, y: y, width: size, height: size) }
    var hasPet: Bool { adopted != 0 }
    var idle: Bool { action == 1 || action == 15 || action == 16 }
    var flying: Bool { action == 6 || action == 7 }
    var awaitingHighFive: Bool { action == 21 && tile == 156 }

    /// 折返正中的两帧可能复用同一格，只改变镜像。位置变化沿用原动画截止时间。
    func poseChanged(since prior: PvFrame) -> Bool {
        prior.action != action || prior.tile != tile || prior.facing_left != facing_left
    }
}

/// The handle, input events and wakeups all belong to AppKit's main actor.
@MainActor
final class Engine {
    private let handle: UnsafeMutableRawPointer
    let uptime: () -> TimeInterval
    private var stationarySince: TimeInterval?
    private(set) var frame = PvFrame()
    private(set) var chasingFromWindow = false

    enum Storage {
        case memory
        case file(URL)
    }

    init(storage: Storage, uptime: @escaping () -> TimeInterval = { ProcessInfo.processInfo.systemUptime }) throws {
        self.uptime = uptime
        guard pv_version() == 1, MemoryLayout<PvFrame>.size == 56, MemoryLayout<PvWindow>.size == 40 else {
            throw PetError.incompatibleCore
        }
        let path: String
        switch storage {
        case .memory:
            path = ":memory:"
        case .file(let database):
            try FileManager.default.createDirectory(at: database.deletingLastPathComponent(),
                                                    withIntermediateDirectories: true)
            path = database.path
        }
        guard let context = path.withCString({ pv_open($0) }) else {
            throw PetError.unavailableData
        }
        handle = context
        guard step(0) else { throw PetError.incompatibleCore }
    }

    deinit { pv_close(handle) }

    @discardableResult
    func step(_ milliseconds: UInt32) -> Bool {
        var newFrame = PvFrame()
        guard pv_step(handle, milliseconds, &newFrame) == 0,
              newFrame.x.isFinite, newFrame.y.isFinite, newFrame.size.isFinite,
              !newFrame.hasPet || ((newFrame.size == 96 || newFrame.size == 104) &&
                                   Artwork.tile(for: newFrame) != nil) else {
            frame.next_ms = 0
            return false
        }
        // The zero-step read after pv_pointer sees the wind-up, while the
        // takeoff support is still known. Keep it across all later action 20
        // frames, including detached flight and display/snapshot invalidation.
        if newFrame.action != frame.action {
            chasingFromWindow = newFrame.action == 20 && support != 0
        }
        frame = newFrame
        if frame.hasPet && frame.idle && frame.next_ms == 0 {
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
        let elapsed = min(max(0, (uptime() - start) * 1000), Double(UInt32.max))
        let delta = UInt32(elapsed)
        if delta > 0 { step(delta) }
        return delta
    }

    var name: String { readString { pv_name(handle, $0, $1) } }

    func save(name: String, renaming: Bool) -> Bool {
        guard !name.utf8.contains(0) else { return false }
        settleIdle()
        let result = name.withCString { renaming ? pv_rename(handle, $0) : pv_adopt(handle, $0) }
        step(0)
        return result == 0
    }

    func bounds(_ rect: CGRect) {
        settleIdle()
        pv_bounds(handle, rect.minX, rect.minY, rect.maxX, rect.maxY)
        step(0)
    }

    var support: UInt64 { pv_support(handle) }

    var pointerDelay: UInt32 { pv_pointer_delay(handle) }

    enum PointerSample {
        case unavailable, far, nearby(CGPoint)
    }

    /// The controller advances time before supplying a sample. A zero-time
    /// read picks up the very first chase tile and its new frame deadline.
    func pointer(_ sample: PointerSample) {
        switch sample {
        case .unavailable: pv_pointer(handle, 0, 0, 0)
        case .far: pv_pointer(handle, 0, 0, 2)
        case .nearby(let point): pv_pointer(handle, point.x, point.y, 1)
        }
        step(0)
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
        pv_event(handle, event.rawValue)
        step(0)
    }

    func reply(_ category: ReplyKind) -> String {
        settleIdle()
        let text = readString { pv_reply(handle, category.rawValue, $0, $1) }
        step(0)
        return text
    }

    private func readString(_ fill: (UnsafeMutablePointer<CChar>, UInt32) -> UInt32) -> String {
        var buffer = [CChar](repeating: 0, count: 512)
        let count = Int(fill(&buffer, UInt32(buffer.count)))
        guard (1..<buffer.count).contains(count), buffer[count] == 0 else { return "" }
        return buffer.withUnsafeBytes { String(decoding: $0.prefix(count), as: UTF8.self) }
    }
}
