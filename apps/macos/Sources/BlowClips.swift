import AppKit

/// The core validates the complete action graph. Resolve just the pixels to
/// inspect, from those same authenticated manifest bytes, before any OPEN.
struct BlowClips {
    private struct Beat {
        let first, second, still: UInt32
    }
    private let lift, pop: Beat

    static func checked(_ data: Data, layout: PvPackInfo, handle: OpaquePointer) throws -> BlowClips? {
        let invalid = PetError.pack("泡泡动作与图格不符。")
        let kinds = try CharacterPack.bubbleEvents.map { event -> UInt32 in
            var kind = UInt32.max
            guard pv_pack_capability(handle, event, &kind) == PV_PACK_OK else { throw invalid }
            return kind
        }
        if kinds.allSatisfy({ $0 == PV_CAP_NONE }) { return nil }
        typealias Object = [String: Any]
        guard layout.schema == 7, kinds.allSatisfy({ $0 == PV_CAP_DIRECT }),
              let manifest = try? JSONSerialization.jsonObject(with: data) as? Object,
              let events = manifest["events"] as? Object, let clips = manifest["actions"] as? [Object] else {
            throw invalid
        }
        let map = manifest["cellMap"] as? [UInt32]
        func cell(_ tile: UInt32) throws -> UInt32 {
            guard tile < layout.logical_count, map == nil || map?.count == Int(layout.logical_count) else {
                throw invalid
            }
            let p = map?[Int(tile)] ?? tile
            guard p < layout.physical_count, pv_pack_uses_tile(handle, p) == 1 else { throw invalid }
            return p
        }
        func beat(_ name: String) throws -> Beat {
            guard let id = events[name] as? String, let clip = clips.first(where: { $0["id"] as? String == id }),
                  let tiles = clip["frames"] as? [UInt32], tiles.count >= 2 else { throw invalid }
            return try Beat(first: cell(tiles[0]), second: cell(tiles[1]),
                            still: cell(clip["reduced"] as? UInt32 ?? tiles[0]))
        }
        return try BlowClips(lift: beat("bubble.lift"), pop: beat("bubble.pop"))
    }

    func validate(crop: (UInt32) -> CGImage?) throws {
        let invalid = PetError.pack("泡泡动作的前两拍或两种结局缺少可见变化。")
        guard let first = crop(lift.first) else { throw invalid }
        for side in Set([first.width, 96, 104, 192, 208]) {
            func draw(_ cell: UInt32) throws -> Sprite {
                guard let image = crop(cell), let sprite = Sprite(tile: image, side: side) else { throw invalid }
                return sprite
            }
            let a = try draw(lift.first), b = try draw(lift.second), c = try draw(lift.still)
            let d = try draw(pop.first), e = try draw(pop.second), f = try draw(pop.still)
            guard a.animates(to: b, minimum: side * side / 2000),
                  d.animates(to: e, minimum: side * side / 2000),
                  c.animates(to: f, minimum: side * side / 2000),
                  a.animates(to: d, minimum: side * side / 2000) ||
                  b.animates(to: e, minimum: side * side / 2000) else { throw invalid }
        }
    }
}
