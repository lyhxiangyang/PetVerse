import Foundation

struct ProactiveLine {
    let id: UInt32
    let style: BubbleStyle
    let text: String
    let options: [String]
    let reply: String?
    var answer: Self? {
        reply.map { Self(id: id, style: style, text: $0, options: [], reply: nil) }
    }
}

extension PvProactiveState {
    var available: Bool { flags & PV_PRO_AVAILABLE != 0 }
    var hasExamples: Bool { flags & PV_PRO_HAS_EXAMPLES != 0 }
    var enabled: Bool { available && options & (PV_PRO_ON | PV_PRO_MUTED) == PV_PRO_ON }
    var maySample: Bool {
        enabled && options & PV_PRO_IDLE != 0 && flags & (PV_PRO_SAMPLE | PV_PRO_DIRTY) == PV_PRO_SAMPLE
    }
}

extension Engine {
    var proactive: PvProactiveState {
        var state = PvProactiveState()
        guard pv_proactive_state(handle, &state) == PV_PACK_OK else { return PvProactiveState() }
        return state
    }

    func configure(_ options: UInt32, origin: UInt64) -> Bool {
        guard matches(origin) else { return false }
        let result = pv_proactive_set(handle, origin, options)
        step(0)
        return result == PV_PACK_OK
    }

    @discardableResult
    func report(_ op: UInt32, token: UInt64 = 0, gate: UInt32 = PV_PRO_UNKNOWN, flags: UInt32 = 0,
                hold: UInt32 = 0, idle: UInt32 = PV_PRO_NO_SAMPLE) -> PvProactiveState? {
        var input = PvProactiveInput(token: token, op: op, gate: gate, flags: flags, hold: hold,
                                     idle: idle, reserved: 0)
        var state = PvProactiveState()
        guard pv_proactive_event(handle, &input, &state) == PV_PACK_OK else { return nil }
        return state
    }

    func example(_ style: BubbleStyle? = nil, id: UInt32 = 0) -> ProactiveLine? {
        var item = PvProactiveExample()
        guard pv_proactive_preview(handle, style?.code ?? 0, id, &item) == PV_PACK_OK else { return nil }
        return line(item.line_id, item.bubble, item.kind)
    }

    func line(_ id: UInt32, _ bubble: UInt32, _ kind: UInt32) -> ProactiveLine? {
        func field(_ key: UInt32) -> String {
            readString { pv_proactive_text(handle, id, key, $0, $1) }
        }
        guard let style = BubbleStyle(code: bubble), kind == PV_PRO_SAY || kind == PV_PRO_ASK else { return nil }
        let text = field(PV_PRO_TEXT)
        guard !text.isEmpty else { return nil }
        if kind == PV_PRO_ASK {
            let choices = [field(PV_PRO_ACCEPT), field(PV_PRO_DEFER)], reply = field(PV_PRO_RESPONSE)
            guard !choices.contains(""), !reply.isEmpty else { return nil }
            return ProactiveLine(id: id, style: style, text: text, options: choices, reply: reply)
        }
        return ProactiveLine(id: id, style: style, text: text, options: [], reply: nil)
    }
}
