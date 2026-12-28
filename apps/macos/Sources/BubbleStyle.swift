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

    /// Use exact PostScript names. Family names can also match optional assets.
    private var faces: [String] {
        switch self {
        case .cloud: ["STYuanti-SC-Bold", "STYuanti-SC-Regular"]
        case .ears:  ["DFWaWaSC-W5", "HanziPenSC-W3", "STYuanti-SC-Bold"]
        case .night: ["STKaitiSC-Bold", "STKaiti", "STSongti-SC-Bold"]
        case .note:  ["HannotateSC-W5", "HanziPenSC-W3", "STKaitiSC-Regular"]
        case .burst: ["PingFangSC-Semibold", "STYuanti-SC-Bold"]
        case .mist:  ["PingFangSC-Medium", "HiraginoSansGB-W3"]
        }
    }

    // Keep only our candidates from the process's registered font list.
    private static let localFaces = Set(allCases.flatMap(\.faces))
        .intersection(CTFontManagerCopyAvailablePostScriptNames() as? [String] ?? [])

    @MainActor func font(for text: String, size: CGFloat, compact: Bool = false) -> NSFont {
        // Initialize the AppKit font bridge before returning a CTFont as NSFont.
        let fallback = NSFont.systemFont(ofSize: size, weight: .medium)
        let chars = Array(text.utf16)
        var glyphs = [CGGlyph](repeating: 0, count: chars.count)
        let candidates = compact ? ["PingFangSC-Medium"] : faces + (self == .mist ? [] : ["PingFangSC-Medium"])
        PackStage.mark(.fontList)
        for face in candidates where Self.localFaces.contains(face) {
            PackStage.mark(.fontMatch)
            let font = CTFontCreateWithNameAndOptions(face as CFString, size, nil,
                                                      [.preventAutoActivation, .preventAutoDownload])
            PackStage.mark(.glyphs)
            // Core Text can return a substitute even when an exact face is unavailable.
            if CTFontCopyPostScriptName(font) as String == face,
               CTFontGetGlyphsForCharacters(font, chars, &glyphs, chars.count) { return font as NSFont }
        }
        return fallback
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
