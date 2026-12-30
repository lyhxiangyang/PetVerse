#pragma once
#include "chain_geometry.hpp"
#include "blow_geometry.hpp"
#include <charconv>
#include <locale>
#include <sstream>
#include <string_view>

namespace pv::chain_art {

// A view over the SAME bytes already accepted by pv_pack_create. The C API
// exposes neither the ordered rectangles nor the list of ordinary/reduced
// base tiles. Keep only the geometry needed for raster checks, never a second
// event resolver. All identifiers used here are ASCII in the pack grammar.
class Value {
    std::string_view bytes_;
    static void requireValue(bool ok) {
        if (!ok) throw std::runtime_error("invalid chain geometry");
    }
    static char next(std::string_view& text) {
        const auto n = text.find_first_not_of(" \n\r\t");
        requireValue(n != text.npos);
        text.remove_prefix(n);
        return text.front();
    }
    static Value take(std::string_view& text) {
        const char first = next(text);
        std::size_t n = 0;
        if (first == '"' || first == '{' || first == '[') {
            int depth = 0;
            bool quoted = false;
            do {
                const char ch = text.at(n++);
                if (quoted && ch == '\\') ++n;
                else if (ch == '"') quoted = !quoted;
                else if (!quoted && (ch == '{' || ch == '[')) ++depth;
                else if (!quoted && (ch == '}' || ch == ']')) --depth;
            } while (quoted || depth);
        } else n = text.find_first_of(" \n\r\t,]}");
        requireValue(n > 0 && n <= text.size());
        Value item{text.substr(0, n)};
        text.remove_prefix(n);
        return item;
    }

public:
    explicit Value(std::string_view bytes = {}) : bytes_(bytes) {}
    explicit operator bool() const { return !bytes_.empty(); }
    std::string id() const {
        requireValue(bytes_.at(0) == '"');
        std::string name;
        for (std::size_t i = 1; i + 1 < bytes_.size(); ++i) {
            if (bytes_[i] != '\\') name += bytes_[i];
            else {
                requireValue(bytes_.at(++i) == 'u' && i + 4 < bytes_.size());
                unsigned ch = 0;
                const auto start = bytes_.data() + i + 1;
                const auto parsed = std::from_chars(start, start + 4, ch, 16);
                requireValue(parsed.ec == std::errc{} && parsed.ptr == start + 4 && ch < 128);
                name += static_cast<char>(ch);
                i += 4;
            }
        }
        return name;
    }
    double coordinate() const {
        std::istringstream in{std::string(bytes_)};
        in.imbue(std::locale::classic());
        double value = 0;
        requireValue(!!(in >> value) && value >= 0 && value <= 1);
        return value;
    }
    bool flag() const { return bytes_ == "true"; }
    bool object() const { return bytes_.at(0) == '{'; }
    unsigned index() const {
        unsigned value = 0;
        const auto result = std::from_chars(bytes_.data(), bytes_.data() + bytes_.size(), value);
        requireValue(result.ec == std::errc{} && result.ptr == bytes_.data() + bytes_.size());
        return value;
    }
    Value field(std::string_view key) const {
        auto text = bytes_;
        requireValue(next(text) == '{');
        text.remove_prefix(1);
        while (next(text) != '}') {
            const auto name = take(text).id();
            requireValue(next(text) == ':');
            text.remove_prefix(1);
            const auto value = take(text);
            if (name == key) return value;
            if (next(text) == ',') text.remove_prefix(1);
        }
        return Value{};
    }
    std::vector<Value> items() const {
        std::vector<Value> list;
        if (!*this) return list;
        auto text = bytes_;
        requireValue(next(text) == '[');
        text.remove_prefix(1);
        while (next(text) != ']') {
            list.push_back(take(text));
            if (next(text) == ',') text.remove_prefix(1);
        }
        return list;
    }
};

// Ground invitations need only the base clip. They have no dependency on
// touch zones, chain artwork, a window visit or either manual panel.
inline std::vector<unsigned> baseCells(std::string_view bytes) {
    const Value root(bytes);
    const auto cells = root.field("cellMap").items();
    const auto binding = root.field("events").field("pose.base");
    const auto name = binding.object() ?
        root.field("reactions").field(binding.field("reaction").id()).field("clip").id() : binding.id();
    std::vector<unsigned> result;
    for (const auto clip : root.field("actions").items()) {
        if (clip.field("id").id() != name) continue;
        auto frames = clip.field("frames").items();
        if (const auto reduced = clip.field("reduced")) frames.push_back(reduced);
        for (const auto tile : frames)
            result.push_back(cells.empty() ? tile.index() : cells.at(tile.index()).index());
        break;
    }
    std::sort(result.begin(), result.end());
    result.erase(std::unique(result.begin(), result.end()), result.end());
    return result;
}

// No ability inference here. Call only for a pair the core already
// accepted as direct, dedicated clips. Resolve their cells from those bytes.
inline BlowGeometry projectBubbles(std::string_view bytes) {
    BlowGeometry result;
    const Value root(bytes);
    const auto cells = root.field("cellMap").items();
    const auto physical = [&](Value tile) {
        return cells.empty() ? tile.index() : cells.at(tile.index()).index();
    };
    const auto actions = root.field("actions").items();
    const auto events = root.field("events");
    std::size_t i = 0;
    for (const auto key : {"bubble.lift", "bubble.pop"}) {
        const auto name = events.field(key).id();
        const auto it = std::find_if(actions.begin(), actions.end(), [&](Value action) {
            return action.field("id").id() == name;
        });
        if (it == actions.end()) throw std::runtime_error("missing bubble artwork");
        const auto frames = it->field("frames").items();
        const auto reduced = it->field("reduced");
        auto& clip = result.clips.at(i++);
        for (auto frame : frames) clip.frames.push_back(physical(frame));
        clip.reduced = physical(reduced ? reduced : frames.at(0));
    }
    result.available = true;
    return result;
}

inline ChainGeometry project(std::string_view bytes) {
    ChainGeometry geometry;
    const Value root(bytes);
    const auto cells = root.field("cellMap").items();
    const auto physical = [&](Value number) {
        return cells.empty() ? number.index() : cells.at(number.index()).index();
    };
    const auto clips = root.field("actions").items();
    const auto events = root.field("events");
    const auto action = [&](Value binding) {
        const auto name = binding.object() ?
            root.field("reactions").field(binding.field("reaction").id()).field("clip").id() : binding.id();
        for (auto clip : clips) if (clip.field("id").id() == name) return clip;
        throw std::runtime_error("missing chain artwork");
    };
    const auto base = action(events.field("pose.base"));
    for (auto tile : base.field("frames").items()) geometry.base.push_back(physical(tile));
    if (auto reduced = base.field("reduced")) geometry.base.push_back(physical(reduced));
    std::sort(geometry.base.begin(), geometry.base.end());
    geometry.base.erase(std::unique(geometry.base.begin(), geometry.base.end()), geometry.base.end());
    for (auto row : root.field("zones").field(base.field("zones").id()).items()) {
        ChainZone zone;
        zone.part = row.field("part").id();
        const auto rect = row.field("rect").items(), closed = row.field("closed").items();
        for (unsigned i = 0; i < 4; ++i) {
            zone.rect[i] = rect.at(i).coordinate();
            if (!closed.empty()) zone.closed[i] = closed.at(i).flag();
        }
        geometry.zones.push_back(std::move(zone));
    }
    for (auto rule : root.field("chains").items()) {
        const auto at = rule.field("at").items();
        geometry.anchors.push_back({at.at(0).coordinate(), at.at(1).coordinate(), rule.field("to").id()});
    }
    for (const auto name : {"chain.pair", "chain.repeat"}) {
        if (const auto binding = events.field(name)) {
            const auto clip = action(binding);
            const auto frames = clip.field("frames").items();
            const auto reduced = clip.field("reduced");
            geometry.endings.push_back({physical(frames.at(0)), physical(frames.at(1)),
                                        physical(reduced ? reduced : frames.at(0))});
        }
    }
    if (geometry.anchors.empty() || geometry.endings.empty() || geometry.base.empty())
        throw std::runtime_error("missing chain geometry");
    return geometry;
}
} // namespace pv::chain_art
