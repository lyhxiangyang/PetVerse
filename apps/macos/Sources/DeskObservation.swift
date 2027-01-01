import AppKit

/// One immutable observation in global logical points. No idle, pointer,
/// text, screen contents, application identity or focus inference here.
struct DeskObservation {
    let screen: UInt32
    let work: CGRect
    let windows: [PvWindow]
    let sampled: TimeInterval
    let session: UInt32

    @MainActor
    init?(_ sample: RoamScene.Sample, at now: TimeInterval, desktop: Desktop,
          display: Desktop.Display, session: UInt32) {
        let box = display.usable
        guard display.id != 0, desktop.top.isFinite, display.frame.contains(box),
              box.width >= 104, box.height >= 104,
              [box.minX, box.minY, box.maxX, box.maxY].allSatisfy(\.isFinite),
              session == PV_PRO_CLEAR || session == PV_PRO_UNAVAILABLE,
              sample.start.isFinite, sample.start >= 0, now.isFinite,
              now >= sample.start, now <= (sample.start + 0.100).nextUp,
              sample.result.complete, desktop.gate(on: display, snapshot: sample.result) == PV_PRO_UNAVAILABLE
        else { return nil }
        screen = display.id
        work = desktop.flip(box)
        windows = sample.result.windows
        sampled = sample.start
        self.session = session
    }

    /// Check the whole rounded native surface, including transparent space.
    /// A complete empty list is different from an unavailable observation.
    func clear(_ frame: CGRect) -> Bool {
        !frame.isEmpty && work.contains(frame) && !windows.contains {
            frame.minX < $0.right && frame.maxX > $0.left && frame.minY < $0.bottom && frame.maxY > $0.top
        }
    }
}
