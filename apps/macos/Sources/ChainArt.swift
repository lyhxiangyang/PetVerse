import AppKit

/// Pixel references only, taken from the bounded bytes accepted by Rust.
/// Never resolve input here. The core owns part priority, mirror, eligibility
/// and tickets. The ABI does not expose a chain equivalent of pv_ledge_pair.
struct ChainArt {
    let anchors: [CGPoint]
    let baseTiles: Set<UInt32>
    let endings: [(first: UInt32, second: UInt32, reduced: UInt32)]

    static func checked(_ data: Data, layout: PvPackInfo, handle: OpaquePointer) throws -> ChainArt? {
        let bindings: [(UInt32, String)] = [(PV_EVT_CHAIN_PAIR, "chain.pair"), (PV_EVT_CHAIN_REPEAT, "chain.repeat")]
        let names = bindings.compactMap { event, name -> String? in
            var kind: UInt32 = 0
            return pv_pack_capability(handle, event, &kind) == PV_PACK_OK && kind == PV_CAP_DIRECT ? name : nil
        }
        guard !names.isEmpty else { return nil }
        typealias Object = [String: Any]
        let invalid = PetError.pack("接龙画格与清单不符。")
        guard layout.schema == 7, let manifest = try? JSONSerialization.jsonObject(with: data) as? Object,
              let rules = manifest["chains"] as? [Object], !rules.isEmpty,
              let clips = manifest["actions"] as? [Object], let events = manifest["events"] as? Object else {
            throw invalid
        }
        let anchors = try rules.map { rule -> CGPoint in
            guard let at = rule["at"] as? [Double], at.count == 2, at.allSatisfy({ $0 > 0 && $0 < 1 }) else {
                throw invalid
            }
            return CGPoint(x: at[0], y: at[1])
        }
        let map = manifest["cellMap"] as? [UInt32]
        func physical(_ tile: UInt32) throws -> UInt32 {
            guard tile < layout.logical_count, map == nil || map?.count == Int(layout.logical_count) else {
                throw invalid
            }
            let p = map?[Int(tile)] ?? tile
            guard p < layout.physical_count, pv_pack_uses_tile(handle, p) == 1 else { throw invalid }
            return p
        }
        func frames(_ name: String) throws -> ([UInt32], UInt32) {
            var id = events[name] as? String
            if let ref = (events[name] as? Object)?["reaction"] as? String {
                id = (manifest["reactions"] as? [String: Object])?[ref]?["clip"] as? String
            }
            guard let id, let clip = clips.first(where: { $0["id"] as? String == id }),
                  let tiles = clip["frames"] as? [UInt32], let first = tiles.first else { throw invalid }
            return (try tiles.map(physical), try physical(clip["reduced"] as? UInt32 ?? first))
        }
        let (ordinary, still) = try frames("pose.base")
        let endings = try names.map { name -> (UInt32, UInt32, UInt32) in
            let (tiles, reduced) = try frames(name)
            guard tiles.count >= 2, tiles[0] != tiles[1] else { throw invalid }
            return (tiles[0], tiles[1], reduced)
        }
        return ChainArt(anchors: anchors, baseTiles: Set(ordinary + [still]), endings: endings)
    }

    /// Top-left normalized coordinates. No offset, even at an edge.
    static func center(_ at: CGPoint, in bounds: CGRect) -> CGPoint? {
        let point = CGPoint(x: bounds.minX + at.x * bounds.width, y: bounds.maxY - at.y * bounds.height)
        guard point.x >= bounds.minX + 10, point.x <= bounds.maxX - 10,
              point.y >= bounds.minY + 10, point.y <= bounds.maxY - 10 else { return nil }
        return point
    }

    func validate(crop: (UInt32) -> CGImage?) throws {
        let invalid = PetError.pack("接龙提示不在可触主体上，或收尾缺少可见变化。")
        let sizes = [96, 104, 192, 208]
        for tile in baseTiles {
            guard let image = crop(tile) else { throw invalid }
            for side in Set(sizes + [image.width]) {
                guard let sprite = Sprite(tile: image, side: side) else { throw invalid }
                let points = side == 104 || side == 208 ? 104 : 96
                let bounds = CGRect(x: 0, y: 0, width: points, height: points)
                for at in anchors {
                    for left in [false, true] {
                        let shown = CGPoint(x: left ? 1 - at.x : at.x, y: at.y)
                        guard let p = Self.center(shown, in: bounds),
                              sprite.alpha(at: p, in: bounds, left: left) >= 8 else { throw invalid }
                    }
                }
            }
        }
        for ending in endings {
            guard let a = crop(ending.first), let b = crop(ending.second), let key = crop(ending.reduced) else {
                throw invalid
            }
            for side in Set(sizes + [a.width]) {
                guard let first = Sprite(tile: a, side: side), let second = Sprite(tile: b, side: side),
                      first.animates(to: second), let reduced = Sprite(tile: key, side: side),
                      (0..<side).contains(where: { y in
                          (0..<side).contains { x in reduced.alpha(column: x, row: y) >= 8 }
                      }) else { throw invalid }
            }
        }
    }
}
