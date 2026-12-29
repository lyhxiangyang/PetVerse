#include "app.hpp"
#include "welcome.hpp"
#include <cwchar>
#include <fstream>

namespace pv {
namespace {

struct Runtime {
    ULONG_PTR token = 0;
    Runtime() {
        require(SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)), "COM initialization");
        g::GdiplusStartupInput input;
        if (g::GdiplusStartup(&token, &input, nullptr) != g::Ok) {
            CoUninitialize();
            throw std::runtime_error("GDI+ initialization");
        }
        INITCOMMONCONTROLSEX controls{sizeof(controls), ICC_STANDARD_CLASSES};
        InitCommonControlsEx(&controls);
    }
    ~Runtime() {
        g::GdiplusShutdown(token);
        CoUninitialize();
    }
};

fs::path localProfile() {
    PWSTR folder = nullptr;
    require(SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, KF_FLAG_CREATE, nullptr, &folder)),
            "LocalAppData");
    const fs::path path = fs::path(folder) / L"PetVerse";
    CoTaskMemFree(folder);
    fs::create_directories(path);
    return path / L"profiles-0.12.sqlite3";
}

void diagnostic(const std::string& message) {
    DWORD count = 0;
    WriteFile(GetStdHandle(STD_ERROR_HANDLE), message.data(), static_cast<DWORD>(message.size()),
              &count, nullptr);
}

int launch(bool testing, const fs::path& pack, fs::path& output) {
    if (testing) {
        SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
        if (output.empty()) {
            output = fs::temp_directory_path() /
                     (L"PetVerse-test-" + std::to_wstring(GetCurrentProcessId()) + L"-" +
                      std::to_wstring(GetTickCount64()));
        }
        fs::create_directories(output);
    }
    std::unique_ptr<void, decltype(&CloseHandle)> instance(nullptr, CloseHandle);
    if (!testing && pack.empty()) {
        auto mutex = CreateMutexW(nullptr, FALSE, L"Local\\PetVerse.Starmoon");
        const bool existing = GetLastError() == ERROR_ALREADY_EXISTS;
        require(mutex != nullptr, "instance mutex");
        instance.reset(mutex);
        if (existing) {
            auto pet = FindWindowW(petClass, L"PetVerse");
            if (!pet) pet = FindWindowW(welcomeClass, nullptr);
            if (pet) PostMessageW(pet, restoreMessage, 0, 0);
            return 0;
        }
    }
    Runtime runtime;
    const auto dir = executableDir();
    if (testing) {
        Core core(dir / L"pet_core.dll");
        Assets assets(core, pack.empty() ? dir / L"starmoon" : pack);
        if (pack.empty()) selfTest(core, assets, output);
        else selfTestPack(core, assets, output);
        return 0;
    }
    // An explicit pack path is always a preview, including either installed
    // directory. Never obtain the profile path on that branch.
    auto pet = pack.empty() ? Welcome(dir, localProfile()).run() : openPreview(pack);
    if (!pet) return 0;
    App app(pet->core, pet->assets, false, !pack.empty());
    app.start();
    return app.run();
}

} // namespace
} // namespace pv

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    int count = 0;
    auto argv = CommandLineToArgvW(GetCommandLineW(), &count);
    if (!argv) return 2;
    const std::wstring mode = count > 1 ? argv[1] : L"";
    const bool ordinaryTest = mode == L"--self-test" || mode == L"--smoke";
    const bool packTest = mode == L"--self-test-pack";
    const bool preview = mode == L"--character-pack";
    const auto pathArg = [&](int i) {
        return count > i && argv[i][0] && std::wcsncmp(argv[i], L"--", 2) != 0;
    };
    const bool valid = count == 1 || (ordinaryTest && (count == 2 || (count == 3 && pathArg(2)))) ||
                       (preview && count == 3 && pathArg(2)) ||
                       (packTest && count == 4 && pathArg(2) && pathArg(3));
    pv::fs::path pack, output;
    if (valid) {
        if (preview || packTest) pack = argv[2];
        if (ordinaryTest && count == 3) output = argv[2];
        if (packTest) output = argv[3];
    }
    LocalFree(argv);
    if (!valid) {
        pv::diagnostic("PetVerse [--character-pack DIR | --self-test [OUT] | --self-test-pack DIR OUT]\n");
        return 2;
    }
    const bool testing = ordinaryTest || packTest;
    try {
        return pv::launch(testing, pack, output);
    } catch (const std::exception& failure) {
        const std::string reason = dynamic_cast<const pv::fs::filesystem_error*>(&failure)
                                     ? "file system error" : failure.what();
        pv::diagnostic("PetVerse: " + reason + "\n");
        if (testing) {
            if (!output.empty()) std::ofstream(output / L"failure.txt") << reason << '\n';
        } else if (!preview) {
            const auto message = L"PetVerse 暂时无法启动或继续运行。请检查组件、角色包和本地档案目录。\n\n" +
                                 pv::wide(reason.data(), static_cast<int>(reason.size()));
            const auto screen = pv::screenNear({0, 0});
            if (screen && pv::inputDesktopActive() && !pv::foregroundWindow(*screen).fullscreen(screen->bounds))
                MessageBoxW(nullptr, message.c_str(), L"PetVerse", MB_OK | MB_ICONERROR);
        }
        return 1;
    }
}
