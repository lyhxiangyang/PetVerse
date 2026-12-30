#pragma once

#include "../src/windows.hpp"
#include <fstream>
#include <string_view>

namespace pv::test {

struct CompanionEvidence {
    unsigned schema = 0, version = 0;
    bool distinct = false, same = false, reopened = false, isolated = false;
    bool stale = false, preview = false, switched = false, speech = false;

    void report(std::ostream& out) const {
        require(schema == PV_PACK_SCHEMA && version == 4 && distinct && same && reopened &&
                isolated && stale && preview && switched && speech, "incomplete companion checks");
        out << R"(,"companions":{"schema":)" << schema << R"(,"store_version":)" << version
            << R"(,"distinct_instances":)" << distinct << R"(,"same_pack":)" << same
            << R"(,"reopened_active":)" << reopened << R"(,"state_isolated":)" << isolated
            << R"(,"stale_input_rejected":)" << stale << R"(,"preview_isolated":)" << preview
            << R"(,"menu_switch":)" << switched << R"(,"framework_speech":)" << speech << '}';
    }
};

inline bool uuidV4(std::string_view value) {
    if (value.size() != 36 || value[14] != '4' ||
        std::string_view("89ab").find(value[19]) == std::string_view::npos) return false;
    for (unsigned i = 0; i < 36; ++i) {
        const bool dash = i == 8 || i == 13 || i == 18 || i == 23;
        const char c = value[i];
        if (dash ? c != '-' : !((c >= 'a' && c <= 'f') || (c >= '0' && c <= '9'))) return false;
    }
    return true;
}

inline bool matches(const PvIdentity& a, const PvIdentity& b) {
    return !std::strcmp(a.pack_id, b.pack_id) && !std::strcmp(a.instance_id, b.instance_id);
}

inline bool traits(const PvLifeSnapshot& a, const PvLifeSnapshot& b) {
    return a.activity == b.activity && a.curiosity == b.curiosity &&
           a.activity <= 100 && a.curiosity <= 100;
}

inline unsigned fileVersion(const fs::path& path) {
    // Read the SQLite user_version even on compatibility layers that lack
    // the second (system) connection. Only called on our closed fixture.
    std::ifstream db(path, std::ios::binary);
    unsigned char header[64]{};
    db.read(reinterpret_cast<char*>(header), sizeof(header));
    require(db.good() && !std::memcmp(header, "SQLite format 3", 16), "SQLite header");
    return (unsigned(header[60]) << 24) | (unsigned(header[61]) << 16) |
           (unsigned(header[62]) << 8) | header[63];
}

inline std::wstring caption(HWND control) {
    wchar_t value[4096]{};
    require(control && GetWindowTextW(control, value, static_cast<int>(std::size(value))) > 0,
            "missing accessible caption");
    return value;
}

inline void effectImage(Surface& surface, const fs::path& file) {
    constexpr CLSID png{0x557cf406, 0x1a04, 0x11d3, {0x9a, 0x73, 0, 0, 0xf8, 0x1e, 0xf3, 0x2e}};
    const int area = surface.width() * surface.height();
    const auto opaque = std::count_if(surface.pixels(), surface.pixels() + area,
                                      [](Pixel pixel) { return pixel.a >= 128; });
    require(opaque > 40 && opaque < area / 3 &&
            surface.image().Save(file.c_str(), &png, nullptr) == g::Ok, "missing click effect");
    g::Bitmap check(file.c_str());
    require(check.GetLastStatus() == g::Ok && check.GetWidth() == static_cast<UINT>(surface.width()) &&
            check.GetHeight() == static_cast<UINT>(surface.height()), "effect PNG dimensions");
}

} // namespace pv::test
