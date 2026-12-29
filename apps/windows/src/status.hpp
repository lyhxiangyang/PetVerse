#pragma once

#include "pet_core.h"
#include <string>

namespace pv {

inline const wchar_t* nameError(int status) {
    switch (status) {
    case PV_PACK_OK: return nullptr;
    case PV_PACK_INVALID_ARG: return L"请输入 1 到 24 个有效字符，再试一次";
    case PV_STORE_BUSY: return L"档案正忙，未保存，请稍后重试";
    case PV_STALE_EPOCH: return L"档案已更改，未保存，请重启应用";
    default: return L"暂时无法保存，请稍后再试";
    }
}

inline std::wstring statusLine(const PvLifeSnapshot& life) {
    if (!life.days) return {};
    const auto trait = life.activity >= 65 ? L"爱热闹" : life.curiosity >= 60 ? L"爱观察" :
                       life.activity <= 35 ? L"慢性子" : L"温和";
    const auto state = life.mind == PV_MIND_RESTING ? L"想打个盹" :
        life.play_habit >= 3 && life.play_habit > life.calm_habit ? L"最近爱击掌" :
        life.calm_habit >= 3 && life.calm_habit > life.play_habit ? L"喜欢被摸摸" :
        life.mind == PV_MIND_PLAYFUL ? L"玩兴正浓" : life.mood >= 75 ? L"心情很好" : L"悠闲自在";
    return L"相伴第 " + std::to_wstring(life.days) + L" 天 · " + trait + L" · " + state;
}

} // namespace pv
