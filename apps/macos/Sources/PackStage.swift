import Foundation

/// A breadcrumb precedes the work it names. Emit at most one short, fixed
/// line per stage, even for packs with many menu items or long replies.
@MainActor
enum PackStage: String {
    case application, artwork, activation, policyRejected, launch, output
    case engine, panel, start, menu, menuAction, capture, stop, otherMenus
    case menuReplay, face, zone, reduced, turned, opposite
    case chat, contrast, fontList, fontMatch, glyphs, layout, greeting, reply, accessibility
    case passive, adoption, confirm, wake, ledge, report, cleanup, returned

    private static let enabled = CommandLine.arguments.count == 4 &&
        CommandLine.arguments[1] == "--self-test-pack" && ProcessInfo.processInfo.environment["PV_PACK_TRACE"] == "1"
    private static var sent = Set<PackStage>()

    static func mark(_ stage: PackStage) {
        guard enabled, sent.insert(stage).inserted else { return }
        try? FileHandle.standardError.write(contentsOf: Data("PV_PACK \(stage.rawValue)\n".utf8))
    }
}
