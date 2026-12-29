import AppKit

/// Independent, click-through art so a sparkle never enlarges the pet's silhouette.
final class FeedbackView: NSView {
    var progress: CGFloat = 0 { didSet { needsDisplay = true } }
    var reduced = false
    var affectionate = true
    override var isFlipped: Bool { true }

    init() {
        super.init(frame: CGRect(x: 0, y: 0, width: 122, height: 80))
    }
    required init?(coder: NSCoder) { fatalError() }

    override func draw(_ dirtyRect: NSRect) {
        guard let cg = NSGraphicsContext.current?.cgContext else { return }
        cg.clear(bounds)
        let p = min(1, max(0, progress))
        let rise = reduced ? 0 : 1 - pow(1 - p, 2)
        let opacity = reduced ? 1 - p : min(1, 0.5 + p * 6) * min(1, (1 - p) * 3)
        cg.saveGState()
        cg.setAlpha(opacity)
        cg.setShadow(offset: CGSize(width: 0, height: -1), blur: 3,
                     color: NSColor(hex: 0x5E396D, alpha: 0.45).cgColor)
        if !reduced {
            let glints: [(CGFloat, CGFloat, CGFloat)] = [(-27, 20, 5), (-14, 4, 3), (22, 7, 6), (32, 24, 3)]
            for (x, y, size) in glints {
                let center = CGPoint(x: 61 + x * (0.5 + rise), y: 46 + y - 35 * rise)
                Ink.sparkle(center, size * 1.25, color: .white)
                Ink.sparkle(center, size, color: NSColor(hex: 0xFFBF42))
            }
        }
        let center = CGPoint(x: 61 + rise * 4, y: 48 - 35 * rise)
        if affectionate {
            cg.translateBy(x: center.x, y: center.y)
            cg.rotate(by: -0.14 + 0.2 * rise)
            let path = NSBezierPath()
            path.move(to: CGPoint(x: 0, y: -5))
            path.curve(to: CGPoint(x: 0, y: 8), controlPoint1: CGPoint(x: -9, y: -14),
                       controlPoint2: CGPoint(x: -14, y: 0))
            path.curve(to: CGPoint(x: 0, y: -5), controlPoint1: CGPoint(x: 14, y: 0),
                       controlPoint2: CGPoint(x: 9, y: -14))
            path.close()
            NSGradient(starting: NSColor(hex: 0xFFABC4), ending: NSColor(hex: 0xED5483))?.draw(in: path, angle: 90)
            path.outline(.white.withAlphaComponent(0.96), width: 1.3)
            Ink.oval(CGPoint(x: -4, y: -4), width: 2.8, height: 2, color: .white.withAlphaComponent(0.87))
        } else {
            Ink.sparkle(center, 10, color: .white)
            Ink.sparkle(center, 8, color: NSColor(hex: 0xFFB732))
        }
        cg.restoreGState()
    }
}

@MainActor
final class Feedback: NSObject {
    let view = FeedbackView()
    private lazy var panel = PetPanel(view: view, passive: true)
    private var timer: Timer?
    private var start: TimeInterval = 0

    func play(over pet: CGRect, within area: CGRect, reduced: Bool, heart: Bool) {
        stop()
        let proposed = CGRect(x: pet.midX - view.bounds.width / 2, y: pet.maxY - 37,
                              width: view.bounds.width, height: view.bounds.height)
        panel.setFrame(Desktop.clipped(proposed, to: area), display: false)
        view.reduced = reduced
        view.affectionate = heart
        view.progress = 0
        panel.orderFrontRegardless()
        start = ProcessInfo.processInfo.systemUptime
        let timer = Timer(timeInterval: 1.0 / 24, target: self, selector: #selector(advance),
                          userInfo: nil, repeats: true)
        RunLoop.main.add(timer, forMode: .common)
        self.timer = timer
    }

    @objc private func advance(_ source: Timer) {
        guard timer === source else { return }
        let elapsed = ProcessInfo.processInfo.systemUptime - start
        let fraction = elapsed / (view.reduced ? 0.22 : 0.58)
        if fraction >= 1 { stop() } else { view.progress = fraction }
    }

    func stop() {
        guard let timer else { return }
        timer.invalidate()
        self.timer = nil
        panel.orderOut(nil)
    }
}
