import AppKit

private final class SpeechLabel: NSTextField {
    // NSTextField otherwise reports the visual line breaks as part of the
    // value, even after setAccessibilityValue. Keep the source text intact.
    private(set) var drawn = false
    override func draw(_ dirtyRect: NSRect) {
        super.draw(dirtyRect)
        drawn = true
    }

    var original: String?
    override func accessibilityValue() -> String? { original ?? super.accessibilityValue() }
    var onFocus: ((Bool) -> Void)?
    override func setAccessibilityFocused(_ focused: Bool) {
        super.setAccessibilityFocused(focused)
        onFocus?(focused)
    }
}

/// Plain text is retained for accessibility. A line break inserted here does
/// not change the framework response, the reply cursor, or the selected style.
final class Speech: NSScrollView {
    private let label = SpeechLabel(wrappingLabelWithString: "")
    var onReaderFocus: ((Bool) -> Void)? { didSet { label.onFocus = onReaderFocus } }
    var drawn: Bool { label.drawn }
    private(set) var fontName = ""
    private(set) var contentFits = false
    private(set) var lineText = ""
    private(set) var pointSize: CGFloat = 0

    init() {
        super.init(frame: .zero)
        drawsBackground = false
        hasVerticalScroller = false
        borderType = .noBorder
        autohidesScrollers = true
        documentView = label
        label.lineBreakMode = .byWordWrapping
        label.maximumNumberOfLines = 0
        label.alignment = .center
    }

    required init?(coder: NSCoder) { fatalError() }

    func present(_ line: Dialogue, area: CGRect, contrast: Bool) {
        let (text, style) = (line.text, line.style)
        let paragraph = NSMutableParagraphStyle()
        paragraph.alignment = .center
        paragraph.lineBreakMode = .byWordWrapping
        paragraph.lineBreakStrategy = [.standard, .pushOut]
        let width = area.width - 8
        hasVerticalScroller = false
        frame = area
        for size in stride(from: style.pointSize, through: CGFloat(13), by: -1) {
            let body = style.font(for: text, size: size, compact: size < 17)
            PackStage.mark(.layout)
            let color = contrast ? (style == .night ? NSColor.white : .black) : style.colors.text
            let heavy = style == .burst && size >= 17
            paragraph.lineSpacing = size >= 17 ? 3 : 1
            let attributes: [NSAttributedString.Key: Any] = [
                .font: body, .foregroundColor: color, .paragraphStyle: paragraph,
                .strokeWidth: heavy ? -2.4 : (contrast ? -0.8 : 0.0)
            ]
            let measure: (String) -> CGFloat = { ($0 as NSString).size(withAttributes: attributes).width }
            var display = text
            if measure(text) > width {
                // Prefer one complete line if a small size adjustment suffices.
                if size > 18 && measure(text) * 18 / size <= width { continue }
                if let balanced = Self.balance(text, within: width, measure: measure) {
                    if size > 17 && balanced.preferSmaller { continue }
                    display = balanced.text
                }
                else if size > 16 { continue }
            }
            label.attributedStringValue = NSAttributedString(string: display, attributes: attributes)
            label.preferredMaxLayoutWidth = area.width
            let h = ceil(label.intrinsicContentSize.height) + 2
            guard h <= area.height || size == 13 else { continue }
            contentFits = h <= area.height
            lineText = display
            fontName = body.fontName
            pointSize = size
            let height = min(area.height, h)
            frame = CGRect(x: area.minX, y: (area.midY-height/2).rounded(), width: area.width, height: height)
            hasVerticalScroller = !contentFits
            label.preferredMaxLayoutWidth = contentSize.width
            label.frame = CGRect(x: 0, y: 0, width: contentSize.width, height: ceil(label.intrinsicContentSize.height) + 2)
            label.toolTip = text
            label.original = text
            label.scrollToVisible(NSRect(x: 0, y: label.isFlipped ? 0 : label.bounds.maxY-1, width: 1, height: 1))
            break
        }
    }

    private static func balance(_ text: String, within width: CGFloat,
                                measure: (String) -> CGFloat) -> (text: String, preferSmaller: Bool)? {
        guard text.count <= 48, !text.contains("\n") else { return nil }
        let stops = "，。！？；：、…,.!? "
        let avoid = stops + "）】》”’」"
        var best: (text: String, score: CGFloat, pause: Bool)?
        var nearPause = false
        for split in text.indices.dropFirst(2).dropLast() {
            let a = String(text[..<split]), b = String(text[split...])
            guard let last = a.last, let first = b.first, !avoid.contains(first),
                  !"（【《“‘「".contains(last) else { continue }
            let l = measure(a), r = measure(b)
            let pause = stops.contains(last)
            if pause && max(l,r) <= width * 1.17 { nearPause = true }
            guard max(l, r) <= width else { continue }
            let score = abs(l - r) - (pause ? width * 0.71 : 0)
            if score < best?.score ?? .infinity { best = (a + "\n" + b, score, pause) }
        }
        return best.map { ($0.text, nearPause && !$0.pause) }
    }
}
