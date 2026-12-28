#include "app.hpp"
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
    return path / L"petverse.sqlite3";
}

void diagnostic(const std::string& message) {
    DWORD count = 0;
    WriteFile(GetStdHandle(STD_ERROR_HANDLE), message.data(), static_cast<DWORD>(message.size()),
              &count, nullptr);
}

int launch(bool testing, fs::path& output) {
    if (testing) {
        SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
        if (output.empty()) {
            output = fs::temp_directory_path() /
                     (L"PetVerse-test-" + std::to_wstring(GetCurrentProcessId()) + L"-" +
                      std::to_wstring(GetTickCount64()));
        }
        fs::create_directories(output);
        diagnostic(utf8(output.wstring()) + "\n");
    }
    std::unique_ptr<void, decltype(&CloseHandle)> instance(nullptr, CloseHandle);
    if (!testing) {
        auto mutex = CreateMutexW(nullptr, FALSE, L"Local\\PetVerse.Starmoon");
        const bool existing = GetLastError() == ERROR_ALREADY_EXISTS;
        require(mutex != nullptr, "instance mutex");
        instance.reset(mutex);
        if (existing) {
            auto pet = FindWindowW(petClass, L"PetVerse");
            if (pet) PostMessageW(pet, restoreMessage, 0, 0);
            return 0;
        }
    }
    Runtime runtime;
    const auto dir = executableDir();
    Core core(dir / L"pet_core.dll");
    Assets assets(dir / L"starmoon");
    if (testing) {
        selfTest(core, assets, output);
        return 0;
    }
    core.open(localProfile());
    App app(core, assets, false);
    app.start();
    return app.run();
}

} // namespace
} // namespace pv

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    int count = 0;
    auto argv = CommandLineToArgvW(GetCommandLineW(), &count);
    if (!argv) return 2;
    const bool testing = count >= 2 && (!lstrcmpW(argv[1], L"--self-test") || !lstrcmpW(argv[1], L"--smoke"));
    pv::fs::path output;
    if (testing && count == 3) output = argv[2];
    LocalFree(argv);
    if (count != 1 && !(testing && (count == 2 || count == 3))) return 2;
    try {
        return pv::launch(testing, output);
    } catch (const std::exception& failure) {
        if (testing) {
            pv::diagnostic(std::string("PetVerse self-test failed: ") + failure.what() + "\n");
            if (!output.empty()) std::ofstream(output / L"failure.txt") << failure.what() << '\n';
        } else {
            MessageBoxW(nullptr,
                        L"星月龙猫暂时无法启动或继续运行。\n\n"
                        L"请确认程序目录里有 pet_core.dll 和完整的 starmoon 文件夹，"
                        L"并检查本地档案目录是否可写。",
                        L"PetVerse", MB_OK | MB_ICONERROR);
        }
        return 1;
    }
}
