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
    private var desktop: DesktopController?
    private var expiry: Timer?

    init(smoke: SmokeProbe?) { self.smoke = smoke }

    func applicationDidFinishLaunching(_ notification: Notification) {
        do {
            let storage: Engine.Storage
            if smoke != nil {
                storage = .memory
            } else {
                let directory = try FileManager.default.url(for: .applicationSupportDirectory, in: .userDomainMask,
                                                            appropriateFor: nil, create: true)
                storage = .file(directory.appendingPathComponent("PetVerse/pet.sqlite3"))
            }
            let art = try Artwork.bundled()
            let engine = try Engine(storage: storage)
            if smoke != nil {
                guard engine.save(name: "", renaming: false) else { throw PetError.unavailableData }
                let timer = Timer(timeInterval: 50, target: self, selector: #selector(endSmoke),
                                  userInfo: nil, repeats: false)
                RunLoop.main.add(timer, forMode: .common)
                expiry = timer
            }
            let controller = DesktopController(engine: engine, art: art, smoke: smoke)
            desktop = controller
            controller.start()
        } catch {
            if smoke != nil {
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
        guard let desktop else { return false }
        if desktop.engine.frame.hasPet {
            desktop.trigger(.recover)
        } else {
            desktop.showProfile(.adopt)
        }
        return false
    }

    @objc private func endSmoke() { NSApp.terminate(nil) }

    func applicationWillTerminate(_ notification: Notification) {
        if let desktop { smoke?.report(desktop.panel) }
        expiry?.invalidate()
        expiry = nil
        desktop?.stop()
        desktop = nil
    }
}

@main
enum PetVerse {
    @MainActor static func main() {
        let args = CommandLine.arguments
        let app = NSApplication.shared
        let windowsOnly = args.contains("--self-test-windows")
        if args.contains("--self-test") || windowsOnly {
            // This route never constructs the delegate or evaluates the user's
            // Application Support URL, including on failure.
            _ = app.setActivationPolicy(.prohibited)
            app.finishLaunching()
            let output = args.count == 3 && ["--self-test", "--self-test-windows"].contains(args[1])
                ? URL(fileURLWithPath: args[2], isDirectory: true)
                : FileManager.default.temporaryDirectory.appendingPathComponent("PetVerse-preview-\(UUID())")
            do {
                try SelfTest.run(output: output, windowsOnly: windowsOnly)
                return
            } catch {
                FileHandle.standardError.write(Data("PetVerse 自测失败：\(error.localizedDescription)\n".utf8))
                exit(1)
            }
        }
        let active = args.contains("--smoke-active")
        let smoke = active || args.contains("--smoke-idle") ? SmokeProbe(active: active) : nil
        _ = app.setActivationPolicy(active ? .prohibited : .accessory)
        let delegate = AppDelegate(smoke: smoke)
        app.delegate = delegate
        withExtendedLifetime(delegate) { app.run() }
    }
}
