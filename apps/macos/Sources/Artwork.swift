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
        let id, version: String
        let schema, cell, columns, rows: Int
        let actions: [Action]

        @MainActor func validate() throws {
            guard schema == 1, id == "H.starmoon", version == "0.1.0",
                  cell == 256, columns == 8, rows == 6, actions.count == 8 else {
                throw PetError.invalidArt
            }
            let ids = ["idle.stand", "idle.sit", "walk.edge", "touch.pat",
                       "drag.hold", "fall", "h.glide", "land"]
            for (index, action) in actions.sorted(by: { $0.code < $1.code }).enumerated() {
                let range = Artwork.ranges[index]
                guard action.id == ids[index], action.code == index + 1,
                      action.start == range.lowerBound, action.count == range.count,
                      action.fps == (index < 2 ? 4 : 24),
                      action.loop == (index != 3 && index != 7) else { throw PetError.invalidArt }
            }
        }
    }

    static let ranges = [0..<4, 4..<8, 8..<18, 18..<25, 25..<30, 30..<34, 34..<42, 42..<47]
    let portrait: NSImage
    private let atlas: CGImage
    private var sprites: [Int: Sprite] = [:]
    private var pixelSide = 0

    init(directory: URL) throws {
        guard let data = try? Data(contentsOf: directory.appendingPathComponent("manifest.json")),
              let manifest = try? JSONDecoder().decode(Manifest.self, from: data) else {
            throw PetError.invalidArt
        }
        try manifest.validate()
        func source(_ file: String) -> CGImageSource? {
            CGImageSourceCreateWithURL(directory.appendingPathComponent(file) as CFURL, nil)
        }
        let thumbnail: [CFString: Any] = [kCGImageSourceCreateThumbnailFromImageAlways: true,
                                          kCGImageSourceThumbnailMaxPixelSize: 600,
                                          kCGImageSourceShouldCacheImmediately: true]
        guard let atlasFile = source("atlas.png"),
              let sheet = CGImageSourceCreateImageAtIndex(atlasFile, 0, nil),
              sheet.width == 2048, sheet.height == 1536,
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

    static func tile(for frame: PvFrame) -> Int {
        let index = Int(frame.action) - 1
        guard ranges.indices.contains(index), ranges[index].contains(Int(frame.tile)) else { return 0 }
        return Int(frame.tile)
    }

    func sprite(tile: Int, pixels: Int) -> Sprite? {
        guard (0..<47).contains(tile), (1...512).contains(pixels) else { return nil }
        if pixelSide != pixels {
            sprites.removeAll(keepingCapacity: true)
            pixelSide = pixels
        }
        if let cached = sprites[tile] { return cached }
        let rect = CGRect(x: (tile % 8) * 256, y: (tile / 8) * 256, width: 256, height: 256)
        guard let cell = atlas.cropping(to: rect), let sprite = Sprite(tile: cell, side: pixels) else { return nil }
        sprites[tile] = sprite
        return sprite
    }
}
