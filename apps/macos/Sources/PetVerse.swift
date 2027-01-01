import AppKit

@MainActor
final class SmokeProbe {
    let active: Bool
    var advances = 0
    var changes = 0
    var draws = 0

    init(active: Bool) { self.active = active }

    func report(_ panel: NSPanel) {
        let summary = "mode=\(active ? "active" : "idle") isVisible=\(panel.isVisible) " +
            "occlusionVisible=\(panel.occlusionState.contains(.visible)) " +
            "advances=\(advances) frameChanges=\(changes) draws=\(draws)\n"
        FileHandle.standardOutput.write(Data(summary.utf8))
    }
}

@MainActor
private final class AppDelegate: NSObject, NSApplicationDelegate {
    private let smoke: SmokeProbe?
    private let preview: Artwork?
    private var local: LocalLaunch?
    private var desktop: DesktopController?
    private var expiry: Timer?

    init(smoke: SmokeProbe?, preview: Artwork?) {
        self.smoke = smoke
        self.preview = preview
    }

    func applicationDidFinishLaunching(_ notification: Notification) {
        do {
            if smoke == nil && preview == nil {
                guard let root = Bundle.main.resourceURL else { throw PetError.pack("无法打开内置角色。") }
                let directory = try FileManager.default.url(for: .applicationSupportDirectory, in: .userDomainMask,
                                                            appropriateFor: nil, create: false)
                let file = directory.appendingPathComponent("PetVerse").appendingPathComponent(LocalLaunch.profileName)
                let launch = LocalLaunch(file: file, root: root)
                local = launch
                launch.start()
                return
            }
            let engine = try PetVerse.temporaryEngine(preview: preview)
            if smoke != nil {
                let timer = Timer(timeInterval: 50, target: self, selector: #selector(endSmoke),
                                  userInfo: nil, repeats: false)
                RunLoop.main.add(timer, forMode: .common)
                expiry = timer
            }
            let controller = DesktopController(engine: engine, smoke: smoke)
            desktop = controller
            controller.start(recover: preview != nil)
        } catch {
            if smoke != nil || preview != nil {
                FileHandle.standardError.write(Data("\(error.localizedDescription)\n".utf8))
                exit(1)
            }
            let alert = NSAlert()
            alert.messageText = "暂时没能打开 PetVerse"
            alert.informativeText = error.localizedDescription
            alert.addButton(withTitle: "退出")
            alert.runModal()
            NSApp.terminate(nil)
        }
    }

    func applicationShouldHandleReopen(_ sender: NSApplication, hasVisibleWindows flag: Bool) -> Bool {
        local?.reopen()
        desktop?.trigger(.recover)
        return false
    }

    @objc private func endSmoke() { NSApp.terminate(nil) }

    func applicationWillTerminate(_ notification: Notification) {
        if let desktop { smoke?.report(desktop.panel) }
        expiry?.invalidate()
        expiry = nil
        local?.stop()
        local = nil
        desktop?.stop()
        desktop = nil
    }
}

@main
enum PetVerse {
    // The CLI selects this route before resolving any user profile path.
    @MainActor static func temporaryEngine(preview: Artwork?,
                                           uptime: @escaping () -> TimeInterval = { ProcessInfo.processInfo.systemUptime },
                                           clock: @escaping Engine.CalendarClock = Engine.currentClock) throws -> Engine {
        let art = try preview ?? Artwork.bundled()
        let engine = try Engine(art: art, storage: preview == nil ? .memory : .preview,
                                uptime: uptime, calendarClock: clock)
        guard engine.save(name: "", renaming: false) else { throw PetError.unavailableData }
        return engine
    }

    @MainActor static func main() {
        let args = Array(CommandLine.arguments.dropFirst())
        PackStage.mark(.application)
        let app = NSApplication.shared
        let mode = args.first
        var preview: Artwork?
        var smoke: SmokeProbe?
        do {
            func directory(_ index: Int) throws -> URL {
                guard args.indices.contains(index), !args[index].isEmpty, !args[index].hasPrefix("--") else {
                    throw PetError.pack("请指定有效的目录。")
                }
                return URL(fileURLWithPath: args[index], isDirectory: true)
            }
            // Resolve exclusive modes before opening a profile, asking for a
            // desktop, or creating any normal application surfaces.
            switch mode {
            case "--self-test-pack" where args.count == 3:
                PackStage.mark(.artwork)
                let art = try Artwork(directory: directory(1))
                PackStage.mark(.activation)
                guard app.activationPolicy() == .prohibited || app.setActivationPolicy(.prohibited) else {
                    PackStage.mark(.policyRejected)
                    throw PetError.test("角色包回放无法禁止前台激活")
                }
                PackStage.mark(.launch)
                app.finishLaunching()
                try SelfTest(art: art, output: directory(2)).testPack()
                PackStage.mark(.returned)
                return
            case "--character-pack" where args.count == 2:
                preview = try Artwork(directory: directory(1))
            #if PETVERSE_DEV
            case "--self-test-desk" where args.count == 2:
                guard app.activationPolicy() == .prohibited || app.setActivationPolicy(.prohibited)
                else { throw PetError.test("离屏自测无法禁止前台激活") }
                app.finishLaunching()
                try SelfTest.runDeskOnly(output: directory(1))
                return
            case "--self-test-management", "--self-test-menu-regression":
                guard args.count == 2, app.activationPolicy() == .prohibited || app.setActivationPolicy(.prohibited)
                else { throw PetError.test("DEV 管理回放需要离屏环境和单独输出目录") }
                app.finishLaunching()
                try SelfTest.runMenusOnly(output: directory(1), regression: mode == "--self-test-menu-regression")
                return
            case "--self-test-companion" where args.count == 2:
                guard app.activationPolicy() == .prohibited || app.setActivationPolicy(.prohibited) else { throw PetError.test("DEV 无法禁止前台激活") }
                app.finishLaunching()
                try SelfTest.runCompanionOnly(output: directory(1))
                return
            case "--self-test-bubble" where args.count == 2:
                guard app.activationPolicy() == .prohibited || app.setActivationPolicy(.prohibited) else { throw PetError.test("DEV 无法禁止前台激活") }
                app.finishLaunching()
                try SelfTest.runBubbleOnly(output: directory(1))
                return
            #endif
            case "--self-test", "--self-test-windows":
                guard args.count <= 2 else { throw PetError.pack("自测参数不能混用。") }
                guard app.activationPolicy() == .prohibited || app.setActivationPolicy(.prohibited) else {
                    throw PetError.test("自测无法禁止前台激活")
                }
                app.finishLaunching()
                let output = args.count == 2 ? try directory(1)
                    : FileManager.default.temporaryDirectory.appendingPathComponent("PetVerse-preview-\(UUID())")
                try SelfTest.run(output: output, windowsOnly: mode == "--self-test-windows")
                return
            case "--smoke-active", "--smoke-idle":
                guard args.count == 1 else { throw PetError.pack("试玩参数不能混用。") }
                smoke = SmokeProbe(active: mode == "--smoke-active")
            default:
                guard !args.contains(where: { $0.hasPrefix("--") }) else {
                    throw PetError.pack("请单独使用 --character-pack <目录> 或 --self-test-pack <目录> <输出目录>。")
                }
            }
        } catch {
            let reason = (error as? PetError)?.localizedDescription ?? "无法写入自测目录。"
            FileHandle.standardError.write(Data("PetVerse 启动或自测失败：\(reason)\n".utf8))
            exit(1)
        }
        _ = app.setActivationPolicy(smoke?.active == true ? .prohibited : .accessory)
        let delegate = AppDelegate(smoke: smoke, preview: preview)
        app.delegate = delegate
        withExtendedLifetime(delegate) { app.run() }
    }
}
