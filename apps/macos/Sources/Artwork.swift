import AppKit
import ImageIO

/// Rows in the bitmap and in the PNG both start at the top. Draw and sample
/// the same premultiplied pixels, including fractional alpha on individual hairs.
final class Sprite {
    let image: CGImage
    private let pixels: CGContext
    let side: Int

    init?(tile: CGImage, side: Int) {
        let format = CGBitmapInfo.byteOrder32Big.rawValue | CGImageAlphaInfo.premultipliedLast.rawValue
        guard let space = CGColorSpace(name: CGColorSpace.sRGB),
              let bitmap = CGContext(data: nil, width: side, height: side, bitsPerComponent: 8,
                                     bytesPerRow: side * 4, space: space, bitmapInfo: format) else { return nil }
        bitmap.interpolationQuality = .high
        bitmap.draw(tile, in: CGRect(x: 0, y: 0, width: side, height: side))
        guard let result = bitmap.makeImage(), bitmap.data != nil else { return nil }
        pixels = bitmap
        image = result
        self.side = side
    }

    func alpha(column: Int, row: Int) -> UInt8 {
        guard (0..<side).contains(column), (0..<side).contains(row) else { return 0 }
        return pixels.data!.load(fromByteOffset: 4 * (row * side + column) + 3, as: UInt8.self)
    }

    // Ignore hidden RGB and rounding noise. Compare the actual premultiplied
    // channels at display size, including a reflected second beat.
    func animates(to next: Sprite, minimum: Int = 1) -> Bool {
        guard side == next.side else { return false }
        let a = pixels.data!.assumingMemoryBound(to: UInt8.self)
        let b = next.pixels.data!.assumingMemoryBound(to: UInt8.self)
        let threshold = max(1, minimum)
        var visible = 0, nextVisible = 0, changed = 0, reflectedChanged = 0
        for y in 0..<side {
            for x in 0..<side {
                let i = (y * side + x) * 4
                let j = (y * side + side - 1 - x) * 4
                if a[i + 3] >= 8 { visible += 1 }
                if b[i + 3] >= 8 { nextVisible += 1 }
                if changed < threshold && (0..<4).contains(where: { abs(Int(a[i+$0]) - Int(b[i+$0])) >= 8 }) {
                    changed += 1
                }
                if reflectedChanged < threshold && (0..<4).contains(where: { abs(Int(a[i+$0]) - Int(b[j+$0])) >= 8 }) {
                    reflectedChanged += 1
                }
                if visible >= threshold && nextVisible >= threshold &&
                    changed >= threshold && reflectedChanged >= threshold { return true }
            }
        }
        return false
    }

    /// Point in unflipped view coordinates. Mirroring happens around a pixel edge.
    func contains(_ point: CGPoint, in bounds: CGRect, left: Bool) -> Bool {
        alpha(at: point, in: bounds, left: left) > 0
    }

    func alpha(at point: CGPoint, in bounds: CGRect, left: Bool) -> UInt8 {
        guard bounds.contains(point) else { return 0 }
        let x = Int((point.x - bounds.minX) * CGFloat(side) / bounds.width)
        let y = Int((point.y - bounds.minY) * CGFloat(side) / bounds.height)
        return alpha(column: left ? side - 1 - x : x, row: side - 1 - y)
    }
}

@MainActor
final class Artwork {
    let pack: CharacterPack
    let portrait: NSImage
    private let atlas: CGImage
    private var sprites: [UInt32: Sprite] = [:]
    private var cacheOrder: [UInt32] = []
    private var pixelSide = 0
    private(set) var supportedScales = Set<CGFloat>()

    private static func portrait(_ pack: CharacterPack, in directory: PackDirectory) throws -> NSImage {
        let photo = try pack.image(in: directory, atlas: false)
        guard visible(photo) else { throw PetError.pack("portrait.png 缺少可见头像。") }
        return NSImage(cgImage: photo, size: NSSize(width: photo.width, height: photo.height))
    }

    /// The chooser needs two portraits but never two atlases or sessions.
    static func portraits(in root: URL) throws -> [AdoptionPortrait] {
        try Builtin.allCases.map { role in
            let directory = try PackDirectory(root.appendingPathComponent(role.directory))
            let pack = try CharacterPack(directory, requiring: role)
            return AdoptionPortrait(role: role, name: pack.text(PV_TEXT_DISPLAY_NAME),
                                    nickname: pack.text(PV_TEXT_DEFAULT_NAME), image: try portrait(pack, in: directory))
        }
    }

    init(directory: URL, requiring role: Builtin? = nil) throws {
        let directory = try PackDirectory(directory)
        let pack = try CharacterPack(directory, requiring: role)
        self.pack = pack
        atlas = try pack.image(in: directory, atlas: true)
        portrait = try Self.portrait(pack, in: directory)
        for p in 0..<pack.info.physical_count where pv_pack_uses_tile(pack.handle, p) != 0 {
            guard let image = crop(p), Self.visible(image) else {
                throw PetError.pack("atlas.png 第 \(p) 格缺少可见主体。")
            }
        }
        try pack.chainArt?.validate(crop: crop)
        try pack.bubbleArt?.validate(crop: crop)
        for scale: CGFloat in [1, 2] where supportsCompanion(scale: scale) { supportedScales.insert(scale) }
        for event in CharacterPack.ledgeEvents where pack.supports(event) {
            guard let pair = pack.ledgePair(event), let a = crop(pair[0]), let b = crop(pair[1]) else {
                throw PetError.pack("窗沿动作 \(event) 缺少独立画格。")
            }
            // Also check at the native resolution, before nonintegral scaling
            // can turn a mirrored copy into slightly different edge pixels.
            for size in Set([a.width, 96, 104]) {
                guard let first = Sprite(tile: a, side: size), let second = Sprite(tile: b, side: size),
                      first.animates(to: second) else {
                    throw PetError.pack("窗沿动作 \(event) 前两拍缺少可见变化（\(size)）。")
                }
            }
        }
    }

    private static func visible(_ image: CGImage) -> Bool {
        let w = image.width, h = image.height
        guard let context = CGContext(data: nil, width: w, height: h, bitsPerComponent: 8,
                                      bytesPerRow: 2 * w, space: CGColorSpaceCreateDeviceGray(),
                                      bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue),
              let bytes = context.data else { return false }
        context.setBlendMode(.copy)
        context.draw(image, in: CGRect(x: 0, y: 0, width: w, height: h))
        let pixels = UnsafeRawBufferPointer(start: bytes, count: 2 * w * h)
        return stride(from: 1, to: pixels.count, by: 2).contains { pixels[$0] >= 8 }
    }

    static func bundled(_ role: Builtin = .starmoon, in root: URL? = Bundle.main.resourceURL) throws -> Artwork {
        guard let root else { throw PetError.pack("无法打开内置角色。") }
        return try Artwork(directory: root.appendingPathComponent(role.directory), requiring: role)
    }

    private func crop(_ physical: UInt32) -> CGImage? {
        let cell = Int(pack.info.cell), columns = Int(pack.info.columns), p = Int(physical)
        let rect = CGRect(x: (p % columns) * cell, y: (p / columns) * cell, width: cell, height: cell)
        return atlas.cropping(to: rect)
    }

    private func supportsCompanion(scale: CGFloat) -> Bool {
        guard !pack.baseCells.isEmpty, pack.supports(PV_EVT_TOUCH_PAT) else { return false }
        for physical in pack.baseCells {
            guard let image = crop(physical) else { return false }
            for size: CGFloat in [96, 104] {
                guard let sprite = Sprite(tile: image, side: Int(size * scale)),
                      sprite.supportsCue(size: size, left: false),
                      sprite.supportsCue(size: size, left: true) else { return false }
            }
        }
        return true
    }

    func sprite(physical: UInt32, pixels: Int) -> Sprite? {
        guard physical < pack.info.physical_count, (1...512).contains(pixels) else { return nil }
        if pixelSide != pixels {
            sprites.removeAll(keepingCapacity: true)
            cacheOrder.removeAll(keepingCapacity: true)
            pixelSide = pixels
        }
        if let cached = sprites[physical] { return cached }
        guard let cell = crop(physical), let sprite = Sprite(tile: cell, side: pixels) else { return nil }
        let limit = min(24, 4 * 1024 * 1024 / (pixels * pixels * 4))
        if cacheOrder.count >= limit { sprites.removeValue(forKey: cacheOrder.removeFirst()) }
        cacheOrder.append(physical)
        sprites[physical] = sprite
        return sprite
    }
}
