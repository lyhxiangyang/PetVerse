#include "panel_art.hpp"

namespace pv {
namespace {
constexpr int person = 151, character = 153;
}

// A preceding native STATIC supplies the accessible name for each read-only
// EDIT. Selection, clipboard shortcuts and caret navigation stay in Win32.
void Panel::createNumbers(const PvIdentity& identity) {
    const auto number = [this](int code, const wchar_t* label, const char* value) {
        const auto child = [this](int index, const wchar_t* kind, const wchar_t* text, DWORD style) {
            HWND control = CreateWindowExW(0, kind, text, WS_CHILD | WS_VISIBLE | style, 0, 0, 1, 1,
                window_, reinterpret_cast<HMENU>(static_cast<INT_PTR>(index)), GetModuleHandleW(nullptr), nullptr);
            require(control != nullptr, "identity control");
            return control;
        };
        child(code - 1, L"STATIC", label, SS_OWNERDRAW | SS_NOPREFIX);
        const auto field = child(code, L"EDIT", wide(value, PV_ID_CAPACITY - 1).c_str(),
                                 WS_TABSTOP | ES_READONLY | ES_AUTOHSCROLL | ES_CENTER);
        require(SetWindowSubclass(field, childProcedure, 1, reinterpret_cast<DWORD_PTR>(this)) != FALSE,
                "identity field");
        return field;
    };
    require(identity.epoch && std::strlen(identity.instance_id) == PV_ID_CAPACITY - 1 &&
            std::strlen(identity.pack_id) == PV_ID_CAPACITY - 1, "identity fields");
    instanceId_ = number(person, L"伙伴编号 · 这一次领养", identity.instance_id);
    packId_ = number(character, L"角色包编号 · 同款伙伴共用", identity.pack_id);
}

void Panel::positionNumbers() {
    const auto dc = background_.dc();
    HFONT face = nullptr;
    int lineHeight = 0;
    // Measure the real substituted font as well, including on a narrow work area.
    for (int size = px(18); size > 0; --size) {
        face = CreateFontW(-size, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, ANSI_CHARSET,
                           OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                           FIXED_PITCH | FF_MODERN, L"Consolas");
        if (!face) continue;
        const auto old = SelectObject(dc, face);
        SIZE measured{};
        const bool fits = GetTextExtentPoint32W(dc, L"00000000-0000-4000-8000-000000000000", 36,
                                                &measured) && measured.cx <= px(350) && measured.cy <= px(28);
        SelectObject(dc, old);
        if (fits) {
            lineHeight = measured.cy;
            break;
        }
        DeleteObject(face);
        face = nullptr;
    }
    require(face != nullptr, "identity typeface");
    for (const auto code : {person, character}) {
        const auto field = GetDlgItem(window_, code);
        const auto top = code == person ? 208 : 286;
        SendMessageW(field, WM_SETFONT, reinterpret_cast<WPARAM>(face), FALSE);
        SendMessageW(field, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, 0);
        SetWindowPos(GetDlgItem(window_, code - 1), nullptr, px(34), px(top), px(362), px(23),
                     SWP_NOACTIVATE | SWP_NOZORDER);
        SetWindowPos(field, nullptr, px(34), px(top + 46) - lineHeight / 2, px(362), lineHeight + 1,
                     SWP_NOACTIVATE | SWP_NOZORDER);
    }
    if (editFont_) DeleteObject(editFont_);
    editFont_ = face;
}

void Panel::identityArt(g::Graphics& c) {
    using namespace art;
    Path shell(0, 0), inset(0, 0);
    shell.rounded(2, 2, 426, 456, 30);
    inset.rounded(10, 10, 410, 440, 23);
    c.Clear(color(0x8b704c));
    wash(c, shell, 0x102049, 0x343269, 0, 460);
    stroke(c, shell, 0xe0b779, 3);
    stroke(c, inset, 0x897aaa, 1);
    const auto state = c.Save();
    c.TranslateTransform(215, 94);
    c.RotateTransform(-13);
    g::Pen orbit(color(0x9cbbe9, 105), 1.f);
    c.DrawEllipse(&orbit, -153, -40, 306, 80);
    c.DrawEllipse(&orbit, -129, -50, 258, 100);
    dot(c, -116, 26, 3, 3, 0xffd78f);
    dot(c, 82, -34, 2, 2, 0xb1dafe);
    c.Restore(state);
    line(c, 0xa3c9ff, 1.f, {{38, 93}, {76, 74}, {103, 98}, {134, 80}}, 135);
    line(c, 0xa3c9ff, 1.f, {{299, 91}, {340, 116}, {365, 100}, {391, 133}}, 135);
    for (const auto& p : {g::PointF(38, 93), {76, 74}, {103, 98}, {134, 80}, {299, 91}, {340, 116},
                           {365, 100}, {391, 133}, {73, 164}, {355, 158}, {140, 47}, {287, 34}})
        dot(c, p.X, p.Y, 2, 2, 0xb8dcff);
    glint(c, 76, 74, 7, 0xffdda1);
    glint(c, 340, 116, 8, 0xffe7be);
    moon(c, 41, 35, 11);
    for (int i = 0; i < 7; ++i) {
        const float r = 54.f + static_cast<float>(i) * 2;
        dot(c, 215, 94, r, r, 0x98cdfa, 16);
    }
    dot(c, 215, 94, 55, 55, 0xffd78f);
    dot(c, 215, 94, 52, 52, 0xfff4dc);
    drawPortrait(c, *assets_.portrait, 161, 40, 108);
    glint(c, 263, 62, 8, 0xffedbd);
    for (const float y : {235.f, 313.f}) {
        Path field(0, 0);
        field.rounded(26, y, 378, 38, 10);
        fill(c, field, 0xffffff);
        stroke(c, field, 0xabbce5, 1.25f);
    }
    glint(c, 76, 414, 6, 0xffdda1);
    glint(c, 354, 414, 6, 0xffdda1);
}

void Panel::identityLabels(HDC dc) {
    using art::rgb;
    label(dc, testing_ ? L"模拟身份卡" : L"伙伴身份卡", 58, 21, 130, 28, 15, rgb(0xffdea1),
          FW_BOLD, DT_LEFT);
    nameFits_ = label(dc, name_, 24, 151, 382, 32, 23, rgb(0xfff8e4), FW_BOLD, DT_CENTER, 12);
    label(dc, assets_.displayName, 26, 181, 378, 23, 14, rgb(0xc3dcff));
    for (const auto code : {person, character}) {
        wchar_t title[64]{};
        GetDlgItemTextW(window_, code - 1, title, 64);
        label(dc, title, 34, code == person ? 208 : 286, 362, 23, 14, rgb(0xffdfaa),
              FW_SEMIBOLD, DT_LEFT);
    }
    label(dc, L"选中编号后按 Ctrl+C 复制", 25, 358, 380, 26, 13, rgb(0xe1eaff));
}

} // namespace pv
