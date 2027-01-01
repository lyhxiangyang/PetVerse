// Included inside the Win32 self-test. A replay on Wine remains useful but
// must not appear in the native acceptance path.
inline const char* desktopRuntime() {
    const auto ntdll = GetModuleHandleW(L"ntdll.dll");
    require(ntdll != nullptr, "unidentified desktop runtime");
    if (GetProcAddress(ntdll, "wine_get_version") || GetProcAddress(ntdll, "wine_get_build_id")) return "wine";
    using Version = LONG (WINAPI*)(OSVERSIONINFOW*);
    const auto raw = GetProcAddress(ntdll, "RtlGetVersion");
    Version version{};
    static_assert(sizeof(version) == sizeof(raw));
    std::memcpy(&version, &raw, sizeof(raw));
    OSVERSIONINFOW info{};
    info.dwOSVersionInfoSize = sizeof(info);
    require(version && version(&info) == 0 && info.dwPlatformId == VER_PLATFORM_WIN32_NT &&
            info.dwMajorVersion >= 10 && info.dwBuildNumber >= 15063, "unverified Windows version");
    return "windows";
}

inline void DesktopTest::report(std::ostream& out) const {
    using Evidence = test::DeskEvidence;
    const auto& p = proofs.front();
    unsigned exact = 0;
    require(api == PV_DESKTOP_API_VERSION && packs.size() == 2 && sizes.size() == 2,
            "incomplete desktop hosts");
    for (const auto& result : proofs) {
        exact += result.exact;
        require(result.safety.size() == 4 && result.daily && result.dialog.size() == 4 &&
                result.stale == PV_PACK_REJECTED && result.trip.size() == 4 && result.gift &&
                result.memory.size() == 5 && result.exact == 0, "partial desktop replay");
    }
    const auto flag = [&](const char* name, bool Evidence::* field) {
        const bool passed = std::all_of(proofs.begin(), proofs.end(), [&](const Evidence& e) { return e.*field; });
        require(passed, "unverified desktop field");
        out << ",\"" << name << "\":" << passed;
    };
    const auto list = [&](const auto& rows, auto item) {
        out << '[';
        bool comma = false;
        for (const auto& row : rows) {
            if (comma) out << ',';
            item(row);
            comma = true;
        }
        out << ']';
    };
    const auto number = [&](auto value) { out << value; };
    const auto numbers = [&](const auto& row) { list(row, number); };
    out << std::boolalpha << R"(,"desktop":{"api":)" << api << R"(,"events":)" << events
        << R"(,"runtime":")" << desktopRuntime() << R"(","input":"synthetic","precision":"unavailable","packs":)";
    list(packs, [&](const std::string& name) { out << '"' << name << '"'; });
    out << R"(,"sizes":)";
    numbers(sizes);
    out << R"(,"exact_frames":)" << exact << R"(,"safety":)";
    list(p.safety, [&](const auto& row) {
        out << '[' << row.age << ',' << row.elapsed << ',' << row.safe << ']';
    });
    flag("reset", &Evidence::reset);
    flag("risk", &Evidence::risk);
    flag("hidden", &Evidence::hidden);
    flag("protected", &Evidence::protectedMove);
    out << R"(,"daily":[)" << p.daily << ',' << proofs.at(sizes.size()).daily << ']';
    flag("touch", &Evidence::touch);
    flag("drag", &Evidence::drag);
    flag("windows", &Evidence::windows);
    flag("switch", &Evidence::switched);
    out << R"(,"dialog":)";
    list(p.dialog, numbers);
    out << R"(,"stale":)" << p.stale;
    flag("timeout", &Evidence::timeout);
    flag("interrupt", &Evidence::interrupted);
    flag("focus", &Evidence::focus);
    out << R"(,"trip":)";
    list(p.trip, [&](const auto& row) {
        out << '[' << row.pending;
        for (auto count : row.items) out << ',' << count;
        out << ']';
    });
    out << R"(,"gift":)" << p.gift;
    flag("collection", &Evidence::collection);
    out << R"(,"memory":)";
    list(p.memory, numbers);
    flag("forget", &Evidence::forget);
    flag("isolated", &Evidence::isolated);
    out << '}';
}
