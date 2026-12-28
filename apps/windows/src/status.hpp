#pragma once

#include "pet_core.h"
#include <string>

namespace pv {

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
