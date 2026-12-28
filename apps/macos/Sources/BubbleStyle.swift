import AppKit

enum BubbleStyle: String, CaseIterable {
    case cloud, ears, night, note, burst, mist

    var code: UInt32 {
        switch self {
        case .cloud: PV_BUBBLE_CLOUD
        case .ears: PV_BUBBLE_EARS
        case .night: PV_BUBBLE_NIGHT
        case .note: PV_BUBBLE_NOTE
        case .burst: PV_BUBBLE_BURST
        case .mist: PV_BUBBLE_MIST
        }
    }

    init?(code: UInt32) {
        guard let value = Self.allCases.first(where: { $0.code == code }) else { return nil }
        self = value
    }

    struct Colors {
        let text, secondary, accent, edge, top, bottom: NSColor

        init(_ ink: Int, _ muted: Int, _ tint: Int, _ border: Int, _ light: Int, _ shade: Int) {
            text = NSColor(hex: ink)
            secondary = NSColor(hex: muted)
            accent = NSColor(hex: tint)
            edge = NSColor(hex: border)
            top = NSColor(hex: light)
            bottom = NSColor(hex: shade)
        }
    }

    var colors: Colors {
        switch self {
        case .cloud: Colors(0x5B301C, 0x795038, 0x944918, 0xE09D42, 0xFFFDF5, 0xFFF0C3)
        case .ears:  Colors(0x821B46, 0x8A3C58, 0xA62153, 0xDF678F, 0xFFFAFC, 0xFFDEEB)
        case .night: Colors(0xFFF2CC, 0xDBDBFF, 0xFFDE8B, 0xF5C775, 0x383765, 0x191A3D)
        case .note:  Colors(0x583525, 0x744D36, 0x21675D, 0x845037, 0xFFFDEF, 0xFFF2CC)
        case .burst: Colors(0x401F47, 0x663454, 0xA32D31, 0x432344, 0xFFFEE6, 0xFFEF95)
        case .mist:  Colors(0x293958, 0x43567C, 0x394A91, 0x829BD9, 0xF6FEFF, 0xDFE8FF)
        }
    }

    /// A named face can be absent, or installed without the glyphs in a nickname.
    /// Leave system fallback to AppKit for mixed scripts and emoji.
    func font(for text: String, size: CGFloat, compact: Bool = false) -> NSFont {
        let faces: [String]
        switch self {
        case .cloud: faces = ["STYuanti-SC-Bold", "Yuanti SC"]
        case .ears:  faces = ["Wawati SC", "HanziPen SC", "Yuanti SC Bold"]
        case .night: faces = ["Kaiti SC Bold", "STKaiti", "Songti SC Bold"]
        case .note:  faces = ["Hannotate SC", "HanziPen SC", "Kaiti SC"]
        case .burst: faces = ["PingFangSC-Semibold", "Yuanti SC Bold"]
        case .mist:  faces = ["PingFangSC-Medium", "Hiragino Sans GB"]
        }
        let chars = Array(text.utf16)
        var glyphs = [CGGlyph](repeating: 0, count: chars.count)
        for face in (compact ? [] : faces) + ["PingFangSC-Medium"] {
            if let font = NSFont(name: face, size: size),
               CTFontGetGlyphsForCharacters(font, chars, &glyphs, chars.count) { return font }
        }
        return .systemFont(ofSize: size, weight: .medium)
    }

    var pointSize: CGFloat {
        switch self {
        case .ears, .note, .night: 21
        case .mist: 18
        default: 20
        }
    }
}

struct Dialogue {
    let text: String
    let style: BubbleStyle
}
