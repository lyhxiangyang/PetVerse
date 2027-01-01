#pragma once

#include "desktop_bridge.hpp"

namespace pv {
enum class JournalPage { Collection, Consent, Memory };

inline JournalPage journalPage(bool memory, const PvDesktopState& state) {
    if (!memory) return JournalPage::Collection;
    return (state.options & PV_DESK_MEMORY) ? JournalPage::Memory : JournalPage::Consent;
}

// Only the current page has native children. Keep the same check at
// dispatch so an earlier activation cannot follow a page or consent change.
inline bool journalAllows(JournalPage page, Command code, const PvDesktopState& s, bool confirm) {
    const bool enabled = (s.flags & PV_DESK_ENABLED) != 0;
    const bool dirty = (s.flags & PV_DESK_DIRTY) != 0;
    if (page == JournalPage::Collection) {
        if (code == Command::MemoryPage) return enabled;
        return code == Command::Explore && enabled && !dirty &&
               !(s.flags & PV_DESK_PENDING) && (s.options & PV_DESK_TRIPS);
    }
    if (code == Command::CollectionPage) return true;
    if (!enabled || page != journalPage(true, s)) return false;
    if (confirm) return page == JournalPage::Memory && (code == Command::Forget || code == Command::Automatic);
    if (code == Command::Remember) return !dirty || (s.options & PV_DESK_MEMORY);
    if (page != JournalPage::Memory) return false;
    if (code == Command::Share) return !dirty || (s.options & PV_DESK_SHARE);
    if (code == Command::Forget) return true;
    return !dirty && (code == Command::Automatic || code == Command::Calm || code == Command::Playful);
}

inline unsigned journalGrant(Command code) {
    return code == Command::Remember ? PV_DESK_MEMORY : code == Command::Share ? PV_DESK_SHARE : 0u;
}

// The four autonomous behaviours always retain their actual persisted bits.
inline unsigned journalOptions(unsigned current, Command code) {
    auto options = current ^ journalGrant(code);
    if (!(options & PV_DESK_MEMORY)) options &= ~PV_DESK_SHARE;
    return options;
}
} // namespace pv
