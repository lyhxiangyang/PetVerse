#pragma once

#include "../src/app.hpp"

namespace pv::test {

void saveGuide(Panel& panel, PlayTips tips, const fs::path& folder, const std::string& prefix);

struct MenuItem {
    unsigned choice;
    std::wstring title;
};

// Read back the Win32 submenu the user actually gets, including its ordering,
// enabled state, escaped access keys and command IDs.
inline std::vector<MenuItem> menuItems(HMENU root) {
    std::unique_ptr<std::remove_pointer_t<HMENU>, decltype(&DestroyMenu)> owner(root, DestroyMenu);
    std::vector<MenuItem> items;
    for (int i = 0; i < GetMenuItemCount(root); ++i) {
        const auto sub = GetSubMenu(root, i);
        if (!sub || GetMenuItemID(sub, 0) != performanceBase) continue;
        for (int j = 0; j < GetMenuItemCount(sub); ++j) {
            const auto pos = static_cast<UINT>(j);
            wchar_t title[PV_PACK_TEXT_CAPACITY]{};
            const auto count = GetMenuStringW(sub, pos, title, static_cast<int>(std::size(title)),
                                              MF_BYPOSITION);
            const auto state = GetMenuState(sub, pos, MF_BYPOSITION);
            const auto choice = GetMenuItemID(sub, j);
            require(count > 0 && !(state & (MF_GRAYED | MF_DISABLED)) &&
                    choice == performanceBase + pos, "invalid performance menu");
            std::wstring label;
            for (int k = 0; k < count; ++k) {
                if (title[k] == L'&') require(title[++k] == L'&', "unescaped menu label");
                label += title[k];
            }
            items.push_back({choice, std::move(label)});
        }
    }
    return items;
}

} // namespace pv::test
