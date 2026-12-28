import AppKit

extension NSScrollView {
    /// Non-editable help and dialogue panels keep focus on their original
    /// buttons. Explicit navigation keys can still reach overflowing copy.
    func navigate(_ key: UInt16) -> Bool {
        guard let documentView, documentView.bounds.height > contentSize.height else { return false }
        let limit = documentView.bounds.height - contentSize.height
        let direction: CGFloat = documentView.isFlipped ? 1 : -1
        var origin = contentView.bounds.origin
        switch key {
        case 115: origin.y = documentView.isFlipped ? 0 : limit
        case 119: origin.y = documentView.isFlipped ? limit : 0
        case 116, 121: origin.y += direction * max(18, contentSize.height-28) * (key == 121 ? 1 : -1)
        case 125, 126: origin.y += direction * (key == 125 ? 22 : -22)
        default: return false
        }
        origin.y = min(limit, max(0, origin.y))
        contentView.scroll(to: origin)
        reflectScrolledClipView(contentView)
        return true
    }
}

final class GuidePage: NSView {
    override var isFlipped: Bool { true }
}

/// The native overlay scroller hides when idle. This margin marker stays
/// visible and follows the actual scroll position, even on first opening.
final class ReadingMargin: NSView {
    private weak var scroll: NSScrollView?
    override var isFlipped: Bool { true }
    override func hitTest(_ point: NSPoint) -> NSView? { nil }
    init(_ scroll: NSScrollView) {
        self.scroll = scroll
        super.init(frame: scroll.frame)
        setAccessibilityElement(false)
        scroll.contentView.postsBoundsChangedNotifications = true
        NotificationCenter.default.addObserver(self, selector: #selector(moved),
                                               name: NSView.boundsDidChangeNotification, object: scroll.contentView)
    }
    required init?(coder: NSCoder) { fatalError() }
    @objc private func moved() { needsDisplay = true }

    override func draw(_ dirtyRect: NSRect) {
        guard let scroll, let page = scroll.documentView, page.bounds.height > bounds.height else { return }
        let visible = scroll.documentVisibleRect
        let length = bounds.height
        let thumb = max(26, length * visible.height / page.bounds.height)
        let offset = (length - thumb) * visible.minY / max(1, page.bounds.height - visible.height)
        let track = CGRect(x: bounds.maxX-4, y: 0, width:3, height:length)
        let tint = NSColor(hex:0x766196)
        NSBezierPath.rounded(track, 1.5).paint(tint.withAlphaComponent(0.19))
        NSBezierPath.rounded(CGRect(x:track.minX, y:offset, width:3, height:thumb), 1.5).paint(tint)
        if visible.maxY < page.bounds.maxY-0.5 {
            let paper = NSColor(hex:0xFFF6E0)
            NSGradient(starting:paper.withAlphaComponent(0), ending:paper)?
                .draw(in: CGRect(x:0, y:bounds.maxY-22, width:bounds.width-7, height:22), angle:90)
        }
    }
}
