import Foundation

extension PvDesktopState {
    func has(_ mask: UInt32) -> Bool { flags & mask != 0 }

    /// Readable on demand, without stealing focus or posting live
    /// announcements for every frame of a silent performance.
    var activity: String? {
        guard phase != PV_DESK_IDLE, !has(PV_DESK_HIDE) else { return nil }
        switch scene {
        case PV_DESK_NEAR, PV_DESK_WRITING: return "在旁边安静陪伴"
        case PV_DESK_TIDY: return "在整理自己"
        case PV_DESK_STUDY: return "在练习新本领"
        case PV_DESK_GAME: return "在自己玩"
        case PV_DESK_NAP: return "在打盹"
        case PV_DESK_MISHAP: return "遇到了一点小意外"
        case PV_DESK_MOVE: return "在留意移动的窗口"
        case PV_DESK_STOP: return "停下来看看"
        case PV_DESK_SHRINK, PV_DESK_GONE, PV_DESK_CLOSE: return "在望向空出来的地方"
        case PV_DESK_SWITCH, PV_DESK_SPACE: return "在观察周围"
        case PV_DESK_CORNER: return "在探索桌角"
        case PV_DESK_STROKE, PV_DESK_REPEAT: return "在回应轻抚"
        case PV_DESK_BOND: return "正在打招呼"
        case PV_DESK_TRIP: return phase == PV_DESK_AWAY ? "正在本地探索" : "带着礼物回来了"
        default: return nil
        }
    }

    var valid: Bool {
        reserved0 == 0 && reserved1 == 0 && phase <= PV_DESK_ANNIVERSARY && scene <= PV_DESK_CLOSE &&
        gift <= PV_DESK_LETTER && preference <= PV_DESK_PLAY && correction <= PV_DESK_PLAY &&
        options & ~(PV_DESK_DEFAULT | PV_DESK_MEMORY | PV_DESK_SHARE) == 0 &&
        (options & PV_DESK_SHARE == 0 || options & PV_DESK_MEMORY != 0) &&
        (token == 0 ? !has(PV_DESK_CHOICES) : (1...6).contains(bubble))
    }

    static var compatible: Bool {
        pv_desktop_api_version() == PV_DESKTOP_API_VERSION && PV_DESKTOP_API_VERSION == 1 &&
        MemoryLayout<PvDesktopRect>.size == 32 && MemoryLayout<PvDesktopRect>.stride == 32 &&
        MemoryLayout<PvDesktopRect>.offset(of: \.bottom) == 24 &&
        MemoryLayout<PvDesktopInput>.size == 128 && MemoryLayout<PvDesktopInput>.stride == 128 &&
        MemoryLayout<PvDesktopInput>.offset(of: \.front) == 8 &&
        MemoryLayout<PvDesktopInput>.offset(of: \.flags) == 16 &&
        MemoryLayout<PvDesktopInput>.offset(of: \.arg) == 28 &&
        MemoryLayout<PvDesktopInput>.offset(of: \.editor) == 32 &&
        MemoryLayout<PvDesktopInput>.offset(of: \.caret) == 64 &&
        MemoryLayout<PvDesktopInput>.offset(of: \.candidate) == 96 &&
        MemoryLayout<Self>.size == 88 && MemoryLayout<Self>.stride == 88 &&
        MemoryLayout<Self>.offset(of: \.token) == 0 && MemoryLayout<Self>.offset(of: \.options) == 8 &&
        MemoryLayout<Self>.offset(of: \.event) == 24 && MemoryLayout<Self>.offset(of: \.gift) == 40 &&
        MemoryLayout<Self>.offset(of: \.calm) == 56 && MemoryLayout<Self>.offset(of: \.stage) == 72 &&
        MemoryLayout<Self>.offset(of: \.reserved1) == 84
    }
}

extension Engine {
    /// The ABI does not advance elapsed time. Refresh even rejected writes:
    /// revocation can take effect in memory while storage is still busy.
    var deskState: PvDesktopState? {
        var out = PvDesktopState()
        guard epoch != 0, pv_desktop(handle, epoch, PV_DESK_STATE, nil, nil, 0, &out) == PV_PACK_OK,
              out.valid else { return nil }
        #if PETVERSE_DEV
        if rejectDeskRead?(out) == true { return nil }
        #endif
        return out
    }

    @discardableResult
    func desk(_ op: UInt32, token: UInt64 = 0, arg: UInt32 = 0,
              sample: PvDesktopInput? = nil, windows: [PvWindow] = []) -> Int32 {
        var out = PvDesktopState()
        var input = sample ?? PvDesktopInput()
        let result: Int32
        switch op {
        case PV_DESK_SAMPLE:
            guard sample != nil, windows.count < 256 else { return PV_PACK_REJECTED }
            result = windows.withUnsafeBufferPointer {
                pv_desktop(handle, epoch, op, &input, $0.isEmpty ? nil : $0.baseAddress, UInt32($0.count), &out)
            }
        case PV_DESK_FIRST, PV_DESK_SECOND, PV_DESK_DISMISS, PV_DESK_SET, PV_DESK_CORRECT:
            input.token = token
            input.arg = arg
            result = pv_desktop(handle, epoch, op, &input, nil, 0, &out)
        default:
            result = pv_desktop(handle, epoch, op, nil, nil, 0, &out)
        }
        guard step(0), deskState != nil else {
            // A restriction may already apply in this session. A failed
            // refresh cannot turn that write failure into a simple rejection.
            return result == PV_LIFE_STORAGE ? result : PV_PACK_REJECTED
        }
        return result
    }
}
