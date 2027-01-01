import CryptoKit
import Foundation
import ImageIO
import zlib

/// Pin the selected directory, then open just its three regular files. A system
/// symlink in an ancestor (e.g. /tmp) is fine. A link at the leaf is not.
struct PackDirectory {
    private let directory: FileHandle

    init(_ url: URL) throws {
        let fd = open(url.path, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC)
        guard fd >= 0 else { throw PetError.pack("无法打开角色目录，请选择普通目录。") }
        directory = FileHandle(fileDescriptor: fd, closeOnDealloc: true)
    }

    func read(_ name: String, limit: UInt32) throws -> Data {
        let fd = openat(directory.fileDescriptor, name, O_RDONLY | O_NONBLOCK | O_NOFOLLOW | O_CLOEXEC)
        guard fd >= 0 else { throw PetError.pack("\(name) 缺失或无法安全打开。") }
        defer { close(fd) }
        var info = stat()
        guard fstat(fd, &info) == 0, info.st_mode & S_IFMT == S_IFREG,
              info.st_size > 0, info.st_size <= limit else {
            throw PetError.pack("\(name) 须为大小在限制内的普通文件。")
        }
        // One extra byte detects concurrent growth without reading an unbounded file.
        var bytes = Data(count: Int(info.st_size) + 1)
        let count = bytes.withUnsafeMutableBytes { buffer -> Int in
            var pos = 0
            while pos < buffer.count {
                let n = Darwin.read(fd, buffer.baseAddress! + pos, buffer.count - pos)
                if n == -1 && errno == EINTR { continue }
                if n <= 0 { return n < 0 ? -1 : pos }
                pos += n
            }
            return pos
        }
        guard count == info.st_size else { throw PetError.pack("\(name) 读取不完整或正在更改。") }
        bytes.removeLast()
        return bytes
    }
}

/// Rust owns the schema, bindings and frame mapping. Keep the compiled handle
/// with the decoded art, even when two different directories declare the same ID.
final class CharacterPack {
    let handle: OpaquePointer
    let info: PvPackInfo
    let chainArt: ChainArt?
    let bubbleArt: BlowClips?
    let baseCells: Set<UInt32>

    static func checkABI() throws {
        guard PvDesktopState.compatible, pv_version() == PV_ABI_VERSION, PV_ABI_VERSION == 2,
              pv_pack_api_version() == PV_PACK_API_VERSION, PV_PACK_API_VERSION == 6, PV_PACK_SCHEMA == 7,
              pv_companion_api_version() == PV_COMPANION_API_VERSION, PV_COMPANION_API_VERSION == 1,
              MemoryLayout<PvCompanionState>.size == 32, MemoryLayout<PvCompanionState>.stride == 32,
              MemoryLayout<PvCompanionState>.offset(of: \.token) == 0,
              MemoryLayout<PvCompanionState>.offset(of: \.ticket) == 8,
              MemoryLayout<PvCompanionState>.offset(of: \.phase) == 16,
              MemoryLayout<PvCompanionState>.offset(of: \.enabled) == 20,
              MemoryLayout<PvCompanionState>.offset(of: \.left_ms) == 24,
              MemoryLayout<PvCompanionState>.offset(of: \.count) == 28,
              pv_bubble_api_version() == PV_BUBBLE_API_VERSION, PV_BUBBLE_API_VERSION == 1,
              MemoryLayout<PvBubbleState>.size == 24, MemoryLayout<PvBubbleState>.stride == 24,
              MemoryLayout<PvBubbleState>.offset(of: \.token) == 0,
              MemoryLayout<PvBubbleState>.offset(of: \.round) == 8,
              MemoryLayout<PvBubbleState>.offset(of: \.phase) == 12,
              MemoryLayout<PvBubbleState>.offset(of: \.size_permille) == 16,
              MemoryLayout<PvBubbleState>.offset(of: \.flags) == 20,
              pv_chain_api_version() == PV_CHAIN_API_VERSION, PV_CHAIN_API_VERSION == 1,
              MemoryLayout<PvChainState>.size == 40, MemoryLayout<PvChainState>.stride == 40,
              MemoryLayout<PvChainState>.offset(of: \.token) == 0,
              MemoryLayout<PvChainState>.offset(of: \.u) == 8,
              MemoryLayout<PvChainState>.offset(of: \.v) == 16,
              MemoryLayout<PvChainState>.offset(of: \.phase) == 24,
              MemoryLayout<PvChainState>.offset(of: \.mark) == 28,
              MemoryLayout<PvChainState>.offset(of: \.event) == 32,
              MemoryLayout<PvChainState>.offset(of: \.left_ms) == 36,
              pv_ledge_api_version() == PV_LEDGE_API_VERSION, PV_LEDGE_API_VERSION == 1,
              MemoryLayout<PvLedgeState>.size == 24, MemoryLayout<PvLedgeState>.stride == 24,
              MemoryLayout<PvLedgeState>.offset(of: \.token) == 0,
              MemoryLayout<PvLedgeState>.offset(of: \.phase) == 8,
              MemoryLayout<PvLedgeState>.offset(of: \.directions) == 12,
              MemoryLayout<PvLedgeState>.offset(of: \.contact_ms) == 16,
              MemoryLayout<PvLedgeState>.offset(of: \.reserved) == 20,
              pv_echo_api_version() == PV_ECHO_API_VERSION, PV_ECHO_API_VERSION == 1,
              MemoryLayout<PvEchoState>.size == 24, MemoryLayout<PvEchoState>.stride == 24,
              MemoryLayout<PvEchoState>.offset(of: \.token) == 0,
              MemoryLayout<PvEchoState>.offset(of: \.phase) == 8,
              MemoryLayout<PvEchoState>.offset(of: \.input_count) == 12,
              MemoryLayout<PvEchoState>.offset(of: \.replay_count) == 16,
              MemoryLayout<PvEchoState>.offset(of: \.flags) == 20,
              pv_proactive_api_version() == PV_PROACTIVE_API_VERSION,
              MemoryLayout<PvProactiveInput>.size == 32, MemoryLayout<PvProactiveState>.size == 56,
              MemoryLayout<PvProactiveInput>.offset(of: \.idle) == 24,
              MemoryLayout<PvProactiveState>.offset(of: \.interval_ms) == 48,
              MemoryLayout<PvProactiveExample>.size == 12,
              pv_life_api_version() == PV_LIFE_API_VERSION, MemoryLayout<PvLifeSnapshot>.size == 48,
              MemoryLayout<PvLifeSnapshot>.offset(of: \.mood) == 16,
              MemoryLayout<PvLifeSnapshot>.offset(of: \.flags) == 36,
              MemoryLayout<PvLifeSnapshot>.offset(of: \.reward_left_ms) == 44,
              MemoryLayout<PvFrame>.size == 56, MemoryLayout<PvWindow>.size == 40,
              MemoryLayout<PvPackInfo>.size == 104, MemoryLayout<PvFrameEx>.stride == 88,
              MemoryLayout<PvFrameEx>.offset(of: \.event) == 72,
              MemoryLayout<PvFrameEx>.offset(of: \.reserved) == 76,
              MemoryLayout<PvFrameEx>.offset(of: \.input_stamp) == 80,
              MemoryLayout<PvIdentity>.stride == 88, MemoryLayout<PvInstanceRow>.stride == 184,
              MemoryLayout<PvInstanceRow>.offset(of: \.nickname) == 86 else {
            throw PetError.incompatibleCore
        }
    }

    init(_ directory: PackDirectory, requiring role: Builtin? = nil) throws {
        try Self.checkABI()
        let json = try directory.read("manifest.json", limit: PV_PACK_MAX_JSON)
        var message = [CChar](repeating: 0, count: Int(PV_PACK_ERROR_CAPACITY))
        var compiled: OpaquePointer?
        var layout = PvPackInfo()
        let status = json.withUnsafeBytes { bytes in
            pv_pack_create(bytes.bindMemory(to: UInt8.self).baseAddress, UInt32(bytes.count),
                           &compiled, &layout, &message, PV_PACK_ERROR_CAPACITY)
        }
        guard status == PV_PACK_OK, let compiled else {
            throw PetError.pack("manifest.json 无效（\(status)）。")
        }
        guard layout.schema == 6 || layout.schema == PV_PACK_SCHEMA else {
            pv_pack_close(compiled)
            throw PetError.incompatibleCore
        }
        do {
            bubbleArt = try BlowClips.checked(json, layout: layout, handle: compiled)
            chainArt = try ChainArt.checked(json, layout: layout, handle: compiled)
        } catch {
            pv_pack_close(compiled)
            throw error
        }
        handle = compiled
        info = layout
        baseCells = Self.baseCells(in: json, layout: layout)
        if let role {
            guard info.schema == 7, chainArt != nil, bubbleArt != nil, pv_pack_is_bundled(handle) == 1,
                  text(PV_TEXT_ID) == role.rawValue,
                  text(PV_TEXT_VERSION) == (role == .starmoon ? "0.14.0" : "1.6.0"),
                  info.clip_count == (role == .starmoon ? 86 : 97),
                  Self.bundledEvents.count == 102,
                  Self.bundledEvents.allSatisfy({ capability($0) == PV_CAP_DIRECT }) else {
                throw PetError.pack("内置角色与版本不符，请检查应用资源。")
            }
        }
    }

    deinit { pv_pack_close(handle) }

    func text(_ field: UInt32, _ index: UInt32 = 0) -> String {
        var bytes = [CChar](repeating: 0, count: Int(PV_PACK_TEXT_CAPACITY))
        let n = pv_pack_text(handle, field, index, &bytes, PV_PACK_TEXT_CAPACITY)
        guard n > 0, n < bytes.count else { return "" }
        return bytes.withUnsafeBytes { String(decoding: $0.prefix(Int(n)), as: UTF8.self) }
    }

    func capability(_ event: UInt32) -> UInt32 {
        var kind: UInt32 = PV_CAP_NONE
        return pv_pack_capability(handle, event, &kind) == PV_PACK_OK ? kind : PV_CAP_NONE
    }

    var hasInvite: Bool {
        capability(PV_EVT_INVITE_OFFER) == PV_CAP_DIRECT && capability(PV_EVT_INVITE_HIT) == PV_CAP_DIRECT
    }

    var manualIndices: Range<UInt32> { (hasInvite ? 1 : 0)..<info.menu_count }

    func supports(_ event: UInt32) -> Bool {
        let kind = capability(event)
        return kind == PV_CAP_DIRECT || kind == PV_CAP_DEFAULT
    }

    static let ledgeEvents = Array(PV_EVT_LEDGE_HIDE...PV_EVT_CORNER_NEST) + Array(PV_EVT_CROSS_POINT...PV_EVT_CROSS_LAND)

    var canCross: Bool {
        [PV_EVT_CROSS_READY, PV_EVT_CROSS_AIR, PV_EVT_CROSS_LAND].allSatisfy { capability($0) == PV_CAP_DIRECT }
    }

    func ledgePair(_ event: UInt32) -> [UInt32]? {
        var pair: [UInt32] = [0, 0]
        guard pv_ledge_pair(handle, event, &pair) == PV_PACK_OK, pair[0] != pair[1],
              pair.allSatisfy({ $0 < info.physical_count }) else { return nil }
        return pair
    }

    static let bundledEvents: [UInt32] = [
        1000...1020, 1101...1128, 1201...1209, 1301...1303,
        1401...1412, 1501...1506, 1511...1513, 1601...1606
    ].flatMap { Array($0) } + ledgeEvents + [PV_EVT_CHAIN_PAIR, PV_EVT_CHAIN_REPEAT] + bubbleEvents

    static let bubbleEvents = [PV_EVT_BUBBLE_LIFT, PV_EVT_BUBBLE_POP]

    static let echoEvents = [PV_EVT_ECHO_FIRST, PV_EVT_ECHO_SECOND, PV_EVT_ECHO_THIRD]
    static let playEvents = [
        PV_EVT_DRAG_CATCH, PV_EVT_DRAG_WAIT, PV_EVT_LAND_PLACE_LEDGE, PV_EVT_LAND_CATCH_LEDGE,
        PV_EVT_RIDE_LEFT, PV_EVT_RIDE_RIGHT, PV_EVT_RIDE_UP, PV_EVT_RIDE_DOWN, PV_EVT_RIDE_STOP,
        PV_EVT_DRAG_SWING
    ] + echoEvents

    func foot(_ size: CGFloat) -> CGFloat { size * CGFloat(info.baseline) / CGFloat(info.cell) }

    func image(in directory: PackDirectory, atlas: Bool) throws -> CGImage {
        let file = atlas ? "atlas.png" : "portrait.png"
        let bytes = try directory.read(file, limit: PV_PACK_MAX_PNG)
        let expected = atlas ? info.atlas_sha256 : info.portrait_sha256
        let digest = SHA256.hash(data: bytes)
        guard withUnsafeBytes(of: expected, { digest.elementsEqual($0) }) else {
            throw PetError.pack("\(file) 的 SHA-256 与清单不符。")
        }
        guard let (w, h) = Self.pngSize(bytes),
              w > 0, h > 0, w <= PV_PACK_MAX_DIMENSION, h <= PV_PACK_MAX_DIMENSION,
              w * h <= PV_PACK_MAX_PIXELS,
              atlas ? (w == Int(info.cell) * Int(info.columns) && h == Int(info.cell) * Int(info.rows))
                    : (w <= PV_PACK_MAX_PORTRAIT && h <= PV_PACK_MAX_PORTRAIT) else {
            throw PetError.pack("\(file) 的 PNG 格式、尺寸或数据不正确。")
        }
        guard let source = CGImageSourceCreateWithData(bytes as CFData, nil),
              CGImageSourceGetCount(source) == 1,
              let image = CGImageSourceCreateImageAtIndex(source, 0,
                  [kCGImageSourceShouldCacheImmediately: true] as CFDictionary),
              CGImageSourceGetStatusAtIndex(source, 0) == .statusComplete,
              image.width == w, image.height == h, image.bitsPerComponent == 8,
              [.first, .last, .premultipliedFirst, .premultipliedLast].contains(image.alphaInfo) else {
            throw PetError.pack("\(file) 无法解码为单张 RGBA 图片。")
        }
        return image
    }

    // ImageIO can recover a partial image. Check PNG structure and every chunk
    // checksum first, including a complete IEND and no animation chunks.
    private static func pngSize(_ data: Data) -> (Int, Int)? {
        data.withUnsafeBytes { raw in
            let p = raw.bindMemory(to: UInt8.self)
            func word(_ i: Int) -> Int { Int(raw.loadUnaligned(fromByteOffset: i, as: UInt32.self).bigEndian) }
            guard p.count >= 45, p.prefix(8).elementsEqual([137, 80, 78, 71, 13, 10, 26, 10]),
                  word(8) == 13, word(12) == 0x49484452, // IHDR
                  p[24...28].elementsEqual([8, 6, 0, 0, 0]) else { return nil }
            var i = 8, hasPixels = false
            while i <= p.count - 12 {
                let n = word(i)
                guard n <= p.count - i - 12,
                      crc32(0, p.baseAddress! + i + 4, UInt32(n + 4)) == word(i + 8 + n) else { return nil }
                switch word(i + 4) {
                case 0x49484452: guard i == 8 else { return nil }
                case 0x6163544c, 0x6663544c, 0x66644154: return nil // acTL, fcTL, fdAT
                case 0x49444154: hasPixels = true // IDAT
                case 0x49454e44: // IEND
                    guard hasPixels, n == 0, i + 12 == p.count else { return nil }
                    return (word(16), word(20))
                default: break
                }
                i += 12 + n
            }
            return nil
        }
    }
}
