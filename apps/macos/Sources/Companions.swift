import Foundation

struct CompanionIdentity: Equatable {
    let epoch: UInt64
    let packID: String
    let instanceID: String

    static func validID(_ value: String) -> Bool {
        guard let id = UUID(uuidString: value), id.uuidString.lowercased() == value else { return false }
        return id.uuid.6 >> 4 == 4 && id.uuid.8 >> 6 == 2
    }
}

struct CompanionRow {
    let name: String
    let instanceID: String
    let active: Bool
    let adoptedAt: Int64
}

enum CompanionChange {
    case adopt(String), select(String)
}

private func string<T>(_ bytes: T) -> String? {
    withUnsafeBytes(of: bytes) { raw in
        guard let end = raw.firstIndex(of: 0) else { return nil }
        return String(bytes: raw.prefix(end), encoding: .utf8)
    }
}

extension Engine {
    var identity: CompanionIdentity? {
        var raw = PvIdentity()
        guard pv_identity(handle, &raw) == PV_PACK_OK else { return nil }
        return Self.decodeIdentity(raw)
    }

    static func localIdentity(_ file: URL) throws -> CompanionIdentity? {
        try CharacterPack.checkABI()
        var raw = PvIdentity()
        let status = file.path.withCString { pv_local_identity($0, &raw) }
        guard status == PV_PACK_OK else { throw PetError.profile(status) }
        if withUnsafeBytes(of: raw, { $0.allSatisfy { $0 == 0 } }) { return nil }
        guard let id = decodeIdentity(raw), id.epoch != 0 else { throw PetError.incompatibleCore }
        return id
    }

    private static func decodeIdentity(_ raw: PvIdentity) -> CompanionIdentity? {
        guard withUnsafeBytes(of: raw.reserved, { $0.allSatisfy { $0 == 0 } }),
              let pack = string(raw.pack_id), CompanionIdentity.validID(pack),
              let instance = string(raw.instance_id), pack != instance,
              raw.epoch == 0 ? instance.isEmpty : CompanionIdentity.validID(instance) else { return nil }
        return CompanionIdentity(epoch: raw.epoch, packID: pack, instanceID: instance)
    }

    // Main-actor only. Compare before touching time, panels, or a pending gesture.
    func matches(_ origin: UInt64) -> Bool { epoch == origin }

    func companions() -> [CompanionRow]? {
        guard allowsMultiple, let current = identity, matches(current.epoch) else { return nil }
        var count: UInt32 = 0
        guard pv_list_instances(handle, nil, 0, &count) == PV_PACK_OK else { return nil }
        let capacity = count
        var rows = [PvInstanceRow](repeating: PvInstanceRow(), count: Int(capacity))
        guard pv_list_instances(handle, &rows, capacity, &count) == PV_PACK_OK, count <= capacity else { return nil }
        var result: [CompanionRow] = []
        for row in rows.prefix(Int(count)) {
            guard string(row.pack_id) == current.packID,
                  let instance = string(row.instance_id), CompanionIdentity.validID(instance),
                  let name = string(row.nickname), !name.isEmpty else { return nil }
            let active = row.flags & PV_INSTANCE_ACTIVE != 0
            guard active == (instance == current.instanceID) else { return nil }
            result.append(CompanionRow(name: name, instanceID: instance, active: active, adoptedAt: row.adopted_at))
        }
        return result.filter(\.active).count == 1 ? result : nil
    }
}

/// Keep the core's dialogue and gesture text intact. Only the host knows
/// whether this window is allowed to observe real ledges.
struct FrameworkSpeech {
    let welcome: Dialogue
    let choices: [String]
    let performances: [String]
    let help, compact, pat, accept, offer: String

    init?(handle: UnsafeMutableRawPointer, pack: CharacterPack, mode: UInt32, abilities: UInt32 = 0) {
        var bubble: UInt32 = 0
        func read(_ field: UInt32, _ index: UInt32 = 0) -> String {
            var bytes = [CChar](repeating: 0, count: Int(PV_SPEECH_TEXT_CAPACITY))
            let size = pv_speech_text(handle, field, index, &bytes, PV_SPEECH_TEXT_CAPACITY, &bubble)
            guard size > 0, size < bytes.count, bytes[Int(size)] == 0 else { return "" }
            return bytes.withUnsafeBytes { String(decoding: $0.prefix(Int(size)), as: UTF8.self) }
        }
        let text = read(PV_SPEECH_WELCOME)
        guard !text.isEmpty, let style = BubbleStyle(code: bubble) else { return nil }
        welcome = Dialogue(text: text, style: style)
        choices = ReplyKind.allCases.map { read(PV_SPEECH_CHAT_LABEL, $0.rawValue) }
        let instructions = read(PV_SPEECH_HELP)
        guard !instructions.isEmpty else { return nil }
        var guide = ""
        if abilities & PV_COMPANION_BUBBLE != 0 { guide += "碰泡泡帮它托起。" }
        if abilities & PV_COMPANION_RHYTHM != 0 { guide += "看它敲完，轻点一下，再在亮圈里敲三下。" }
        if abilities & PV_COMPANION_CROSS != 0 {
            guide += "指向邻窗后，它有时会自己跳过去。起跳前摸摸它，它就会留下。半空中也能拖住它。"
        }
        if !guide.isEmpty { guide += "不回应也没关系，它会自己玩完。" }
        guide += instructions
        guide += "想用键盘聊天、触碰或玩耍，可选「键盘操作…」。用方向键选择，回车确认，Esc 退出。"
        guide += "键盘不能指定触摸部位。"
        let invited = pack.hasInvite
        if invited { guide += "它举手时，键盘操作里可能出现「回应击掌」。" }
        if CharacterPack.echoEvents.allSatisfy(pack.supports) {
            guide += "选「学节奏…」，看小鼓的提示跟着敲。"
        }
        if pack.bubbleArt != nil {
            guide += "选「吹泡泡…」。按住空格或「吹泡泡」，松开后在面板内滚一下，或点「送风」。轻点会吹出小泡，按回车可以吹出中泡。用 Tab 切换按钮，按 Esc 关闭。"
        }
        if mode == PV_OPEN_PREVIEW {
            guide += "临时预览不读取真实窗口，伙伴也不会自行上窗。"
            var status = PvProactiveState()
            if pv_proactive_state(handle, &status) == PV_PACK_OK && status.hasExamples {
                guide += "想看看主动交流示例，可在「设置」的「主动交流」中选「看看示例」。"
            }
        } else if mode == PV_OPEN_SINGLE {
            guide += "拖到普通窗口上方再松开，窗沿也能接住它。"
            if pack.supports(PV_EVT_ROAM_FLY_UP) && pack.supports(PV_EVT_ROAM_HOP_UP) {
                guide += "伙伴有时会自己飞上窗沿，遇到低窗会跳上去，歇一会儿再下来。手动放稳后的五分钟内，伙伴不会主动离开窗沿。窗沿宽时，它会钓星或打盹，挤了会躲一躲。在桌角，它会给自己搭个窝。"
            }
            if pack.canCross {
                guide += "邻窗近而稳时，可在「键盘操作…」中选「向左跳」或「向右跳」。方向变灰时请等一等。"
            }
            guide += "选择「暂停自主活动」或「减弱动效」可停止这些活动。"
        }
        help = guide
        compact = read(PV_SPEECH_COMPACT_HELP)
        pat = read(PV_SPEECH_PAT_LABEL)
        accept = read(PV_SPEECH_ACCEPT_LABEL)
        offer = read(PV_SPEECH_OFFER_HINT)
        performances = (0..<pack.info.menu_count).map { index in
            invited && index == 0 ? read(PV_SPEECH_INVITE_LABEL) : pack.text(PV_TEXT_MENU_LABEL, index)
        }
        guard !choices.contains(""), !performances.contains(""), !compact.isEmpty,
              !invited || (!offer.isEmpty && !accept.isEmpty),
              !pack.supports(PV_EVT_TOUCH_PAT) || !pat.isEmpty else { return nil }
    }
}
