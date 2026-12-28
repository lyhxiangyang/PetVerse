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

    /// Point in unflipped view coordinates. Mirroring happens around a pixel edge.
    func contains(_ point: CGPoint, in bounds: CGRect, left: Bool) -> Bool {
        guard bounds.contains(point) else { return false }
        let x = Int((point.x - bounds.minX) * CGFloat(side) / bounds.width)
        let y = Int((point.y - bounds.minY) * CGFloat(side) / bounds.height)
        return alpha(column: left ? side - 1 - x : x, row: side - 1 - y) > 0
    }
}

@MainActor
final class Artwork {
    private struct Manifest: Decodable {
        struct Action: Decodable {
            let id: String
            let code, start, count, fps: Int
            let loop: Bool
        }
        struct Transition: Decodable, Equatable {
            let id: String
            let start, count, fps: Int
        }
        let id, version, facing, hit: String
        let schema, cell, columns, rows, baseline: Int
        let cellMap: [Int]
        let actions: [Action]
        let transitions: [Transition]

        @MainActor func validate() throws {
            guard schema == 2, id == "H.starmoon", version == "0.5.0",
                  facing == "right", hit == "alpha",
                  cell == 256, columns == 8, rows == 29, baseline == 250,
                  transitions == [.init(id: "settle", start: 223, count: 4, fps: 24),
                                  .init(id: "turn", start: 227, count: 4, fps: 24),
                                  .init(id: "stalk", start: 231, count: 4, fps: 24),
                                  .init(id: "miss", start: 235, count: 4, fps: 24)],
                  cellMap.count == Artwork.tileCount,
                  cellMap.enumerated().allSatisfy({ tile, physical in
                      (0..<(columns * rows)).contains(physical) && physical == pv_physical_tile(UInt32(tile))
                  }),
                  actions.count == Artwork.clips.count else {
                throw PetError.invalidArt
            }
            for (index, action) in actions.enumerated() {
                let clip = Artwork.clips[index]
                guard action.id == clip.id, action.code == index + 1,
                      action.start == clip.tiles.lowerBound, action.count == clip.tiles.count,
                      action.fps == clip.fps, action.loop == clip.loop else { throw PetError.invalidArt }
            }
        }
    }

    static let clips: [(id: String, tiles: Range<Int>, fps: Int, loop: Bool)] = [
        ("idle.stand", 0..<4, 4, true), ("touch.swat", 4..<8, 10, false),
        ("walk.edge", 8..<18, 24, true), ("touch.pat", 18..<25, 24, false),
        ("drag.hold", 25..<30, 24, true), ("fall", 30..<34, 24, true),
        ("h.glide", 34..<42, 24, true), ("land", 42..<47, 24, false),
        ("idle.look", 47..<55, 8, false), ("h.starplay", 55..<63, 8, false),
        ("idle.rest", 63..<71, 4, false), ("edge.peek", 71..<79, 4, true),
        ("edge.climb", 79..<87, 12, true), ("edge.hang", 87..<95, 6, true),
        ("idle.front", 95..<103, 4, true), ("idle.loaf", 103..<111, 4, true),
        ("touch.hover", 111..<119, 8, false), ("run.edge", 119..<127, 24, true),
        ("h.pounce", 127..<135, 8, false), ("touch.chase", 135..<151, 24, false),
        ("touch.highfive", 151..<163, 12, false), ("idle.wash", 163..<175, 8, false),
        ("idle.yawn", 175..<187, 8, false), ("play.roll", 187..<199, 8, false),
        ("h.flutter", 199..<211, 12, false), ("h.sneeze", 211..<223, 12, false)
    ]
    static let transitionTiles = clips.last!.tiles.upperBound..<239
    static let tileCount = transitionTiles.upperBound
    let portrait: NSImage
    private let atlas: CGImage
    private let cellMap: [Int]
    private var sprites: [Int: Sprite] = [:]
    private var cacheOrder: [Int] = []
    private var pixelSide = 0

    init(directory: URL) throws {
        guard let data = try? Data(contentsOf: directory.appendingPathComponent("manifest.json")),
              let manifest = try? JSONDecoder().decode(Manifest.self, from: data) else {
            throw PetError.invalidArt
        }
        try manifest.validate()
        cellMap = manifest.cellMap
        func source(_ file: String) -> CGImageSource? {
            CGImageSourceCreateWithURL(directory.appendingPathComponent(file) as CFURL, nil)
        }
        let thumbnail: [CFString: Any] = [kCGImageSourceCreateThumbnailFromImageAlways: true,
                                          kCGImageSourceThumbnailMaxPixelSize: 600,
                                          kCGImageSourceShouldCacheImmediately: true]
        guard let atlasFile = source("atlas.png"),
              let properties = CGImageSourceCopyPropertiesAtIndex(atlasFile, 0, nil) as? [CFString: Any],
              properties[kCGImagePropertyPixelWidth] as? Int == manifest.cell * manifest.columns,
              properties[kCGImagePropertyPixelHeight] as? Int == manifest.cell * manifest.rows,
              let sheet = CGImageSourceCreateImageAtIndex(atlasFile, 0,
                  [kCGImageSourceShouldCacheImmediately: true] as CFDictionary),
              sheet.width == manifest.cell * manifest.columns, sheet.height == manifest.cell * manifest.rows,
              let portraitFile = source("portrait.png"),
              let photo = CGImageSourceCreateThumbnailAtIndex(portraitFile, 0, thumbnail as CFDictionary) else {
            throw PetError.invalidArt
        }
        atlas = sheet
        portrait = NSImage(cgImage: photo, size: NSSize(width: photo.width, height: photo.height))
    }

    static func bundled() throws -> Artwork {
        guard let root = Bundle.main.resourceURL else { throw PetError.invalidArt }
        return try Artwork(directory: root.appendingPathComponent("starmoon"))
    }

    /// 动作编号决定交互。显示格与朝向由核心逐帧给出，过渡期间也只取这一张。
    static func tile(for frame: PvFrame) -> Int? {
        let index = Int(frame.action) - 1
        let tile = Int(frame.tile)
        guard clips.indices.contains(index), frame.facing_left <= 1 else { return nil }
        if transitionTiles.contains(tile) {
            return frame.reduced == 0 && frame.next_ms > 0 ? tile : nil
        }
        return clips[index].tiles.contains(tile) ? tile : nil
    }

    func sprite(tile: Int, pixels: Int) -> Sprite? {
        guard cellMap.indices.contains(tile), (1...512).contains(pixels) else { return nil }
        if pixelSide != pixels {
            sprites.removeAll(keepingCapacity: true)
            cacheOrder.removeAll(keepingCapacity: true)
            pixelSide = pixels
        }
        // 逻辑帧共用收势。绘制和命中使用同一份物理格，缩放后的像素最多缓存 4 MiB。
        let index = cellMap[tile]
        if let cached = sprites[index] { return cached }
        let rect = CGRect(x: (index % 8) * 256, y: (index / 8) * 256, width: 256, height: 256)
        guard let cell = atlas.cropping(to: rect), let sprite = Sprite(tile: cell, side: pixels) else { return nil }
        let limit = min(24, 4 * 1024 * 1024 / (pixels * pixels * 4))
        if cacheOrder.count >= limit { sprites.removeValue(forKey: cacheOrder.removeFirst()) }
        cacheOrder.append(index)
        sprites[index] = sprite
        return sprite
    }
}
