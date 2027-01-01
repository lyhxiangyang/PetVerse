#pragma once
#include "fixtures.hpp"

namespace pv::test {

// Validate the actual application_id in a newly-created SINGLE file and
// keep a byte-for-byte copy when probing intentionally incompatible data.
inline void singleStream(const Pack& pack, const std::filesystem::path& input) {
    const auto path = input.parent_path() / "play-single.sqlite3";
    const auto file = path.string();
    const auto model = pack.handle.get();
    PvIdentity identity{};
    check(!std::filesystem::exists(path) && !pv_local_identity(file.c_str(), &identity) &&
          !identity.epoch && !std::filesystem::exists(path), "probe created SINGLE storage");
    {
        std::unique_ptr<void, decltype(&pv_close)> session{
            openSession(file, model, PV_OPEN_SINGLE), pv_close};
        syncLife(session.get());
        check(!pv_adopt(session.get(), "") && !pv_identity(session.get(), &identity) && identity.epoch,
              "SINGLE adoption");
        syncLife(session.get(), PV_HOST_EXIT);
    }
    PvIdentity reopened{};
    check(!pv_local_identity(file.c_str(), &reopened) &&
          std::string(identity.instance_id) == reopened.instance_id, "changed SINGLE instance");
    const auto bytes = [&] {
        std::ifstream stream(path, std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>());
    };
    auto original = bytes();
    check(original.size() >= 72 && original.substr(68, 4) == "PV18" &&
          original.substr(60, 4) == std::string("\0\0\0\5", 4), "SINGLE header");
    void* refused = nullptr;
    check(pv_open_pack_ex(file.c_str(), model, PV_OPEN_LOCAL, &refused) == PV_STORE_VERSION &&
          !refused && original == bytes(), "LOCAL opened a SINGLE file");
    const FixedProfile local(input, "local-reject");
    check(pv_open_pack_ex(local.path.string().c_str(), model, PV_OPEN_SINGLE, &refused) == PV_STORE_VERSION &&
          !refused, "SINGLE opened a LOCAL file");
    const auto reject = [&](const char* application, char version) {
        auto fixture = original;
        fixture.replace(68, 4, application);
        fixture[63] = version;
        std::ofstream(path, std::ios::binary).write(fixture.data(), static_cast<std::streamsize>(fixture.size()));
        check(pv_local_identity(file.c_str(), &reopened) == PV_STORE_VERSION && !reopened.epoch &&
              pv_open_pack_ex(file.c_str(), model, PV_OPEN_SINGLE, &refused) == PV_STORE_VERSION &&
              !refused && fixture == bytes(), "incompatible SINGLE profile accepted or modified");
    };
    reject("PV10", 3);
    reject("PV10", 4);
    reject("PV11", 3);
    reject("PV11", 4);
    reject("PV12", 3);
    reject("PV12", 4);
    reject("PV12", 5);
    reject("PV13", 3);
    reject("PV13", 4);
    reject("PV13", 5);
    reject("PV14", 3);
    reject("PV14", 4);
    reject("PV14", 5);
    reject("PV15", 3);
    reject("PV15", 4);
    reject("PV15", 5);
    reject("PV16", 3);
    reject("PV16", 4);
    reject("PV16", 5);
    reject("PV17", 3);
    reject("PV17", 4);
    reject("PV17", 5);
    reject("PV18", 3);
    reject("PV18", 4);
    reject("PV18", 6);
    check(std::filesystem::remove(path), "SINGLE test cleanup");
    std::cout << "PASS PV18, v5, read-only probe, PV10/PV11/PV12/PV13/PV14/PV15/PV16/PV17 and v3/v4/v6 refusal, SINGLE and LOCAL separation\n";
}
} // namespace pv::test
