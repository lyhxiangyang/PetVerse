import AppKit

/// The first meeting has no Engine. A successful open or adoption hands a single,
/// already verified session to the desktop, without reopening it or replaying chat.
@MainActor
final class LocalLaunch: NSObject {
    static let profileName = "profiles-0.17.sqlite3"
    private let root: URL
    private let file: URL
    private let fixedDisplay: Desktop?
    private let signals: ProactiveSignals
    private let snapshot: (CGRect) -> WindowSnapshot.Result
    private let testScene: RoamScene.Query?
    private let uptime: () -> TimeInterval
    private let calendarClock: Engine.CalendarClock
    private let quit: () -> Void
    private var portraits: [AdoptionPortrait] = []
    private(set) var desktop: DesktopController?
    private(set) var panel: ActionPanel?
    var form: AdoptionView? { panel?.contentView as? AdoptionView }
    private(set) var problem: String?
    private(set) var ready = false
    private var started = false
    private var stopped = false
    private var committing = false
    private var hidden = false
    private var asleep = false
    private var screenOff = false
    private var locked = false
    private var status: NSStatusItem?

    convenience init(file: URL, root: URL) {
        self.init(file: file, root: root, fixedDisplay: nil, signals: .system,
                  snapshot: { WindowSnapshot.query(in: $0) }, quit: { NSApp.terminate(nil) })
    }

    init(file: URL, root: URL, fixedDisplay: Desktop?, signals: ProactiveSignals,
         snapshot: @escaping (CGRect) -> WindowSnapshot.Result,
         testScene: RoamScene.Query? = nil,
         uptime: @escaping () -> TimeInterval = { ProcessInfo.processInfo.systemUptime },
         calendarClock: @escaping Engine.CalendarClock = Engine.currentClock,
         quit: @escaping () -> Void) {
        self.root = root
        self.file = file
        self.fixedDisplay = fixedDisplay
        self.signals = signals
        self.snapshot = snapshot
        self.testScene = testScene
        self.uptime = uptime
        self.calendarClock = calendarClock
        self.quit = quit
    }

    func start() {
        guard !started, !stopped else { return }
        started = true
        if fixedDisplay == nil { hidden = NSApp.isHidden }
        do {
            if let id = try Engine.localIdentity(file) {
                guard let role = Builtin(rawValue: id.packID) else { throw PetError.profile(PV_PACK_MISMATCH) }
                let engine = try open(role)
                guard engine.identity == id, engine.frame.hasPet else { throw PetError.profile(PV_STALE_EPOCH) }
                activate(engine)
                return
            }
            portraits = try Artwork.portraits(in: root)
        } catch {
            // Do not fall back to a new profile, or bring up a modal dialog in a locked Space.
            problem = error.localizedDescription
        }
        if fixedDisplay == nil { observe() }
        refresh(focus: true)
    }

    private func open(_ role: Builtin) throws -> Engine {
        let art = try Artwork.bundled(role, in: root)
        return try Engine(art: art, storage: .single(file), uptime: uptime, calendarClock: calendarClock)
    }

    private func activate(_ engine: Engine) {
        let app = DesktopController(engine: engine, testDesktop: fixedDisplay, testSignals: signals,
                                    testSnapshot: snapshot, testScene: testScene)
        desktop = app
        retireChooser()
        app.start()
    }

    private func visibleDisplay() -> (Desktop, Desktop.Display)? {
        guard !stopped, desktop == nil, !asleep, !screenOff, !locked, !hidden else { return nil }
        let session = signals.session()
        guard session == PV_PRO_CLEAR || session == PV_PRO_UNAVAILABLE else { return nil }
        let screens = fixedDisplay ?? .current()
        guard let display = screens.displays.first, display.usable.width >= 296, display.usable.height >= 406,
              screens.gate(on: display, snapshot: snapshot(screens.flip(display.frame))) == PV_PRO_UNAVAILABLE
        else { return nil }
        return (screens, display)
    }

    private func adopt(_ role: Builtin, name: String) throws {
        guard ready, !committing, visibleDisplay() != nil else { throw PetError.pack("请回到桌面后再确认。") }
        committing = true
        defer { committing = false }
        // Revalidate the fixed bundle location. The bundle or profile may have changed
        // while the user was choosing. Never sync an unexpected resident.
        let engine = try open(role)
        let expected = CompanionIdentity(epoch: 0, packID: role.rawValue, instanceID: "")
        guard engine.identity == expected, !engine.frame.hasPet else { throw PetError.profile(PV_STALE_EPOCH) }
        guard let (screens, display) = visibleDisplay() else { throw PetError.pack("请回到桌面后再确认。") }
        engine.bounds(screens.flip(display.usable))
        guard engine.save(name: name, renaming: false, origin: 0) else { throw PetError.profile(engine.nameStatus) }
        guard let id = engine.identity, id.epoch != 0, id.packID == role.rawValue, engine.frame.hasPet else {
            throw PetError.incompatibleCore
        }
        activate(engine)
    }

    @objc func reopen() {
        guard !stopped else { return }
        if let desktop { desktop.trigger(.recover) }
        else { refresh(focus: true) }
    }

    private func refresh(focus: Bool) {
        guard !stopped, desktop == nil else { return }
        guard let (_, display) = visibleDisplay() else {
            ready = false
            panel?.orderOut(nil)
            return
        }
        let area = display.usable
        if panel.map({ $0.frame.width > area.width || $0.frame.height > area.height }) ?? true {
            let window: ActionPanel
            if let problem {
                let view = NSView(frame: CGRect(x: 0, y: 0, width: min(380, area.width), height: 174))
                let background = NSBox(frame: view.bounds)
                background.boxType = .custom
                background.cornerRadius = 16
                background.fillColor = .windowBackgroundColor
                view.addSubview(background)
                let width = view.bounds.width
                view.text("暂时没能打开 PetVerse", frame: CGRect(x: 0, y: 117, width: width, height: 28),
                          size: 19, weight: .semibold)
                let label = NSTextField(wrappingLabelWithString: problem)
                label.frame = CGRect(x: 16, y: 61, width: width-32, height: 48)
                label.alignment = .center
                view.addSubview(label)
                let exit = NSButton(title: "退出", target: self, action: #selector(cancel))
                exit.frame = CGRect(x: width/2-50, y: 18, width: 100, height: 32)
                exit.keyEquivalent = "\r"
                view.addSubview(exit)
                window = ActionPanel(view: view, title: "PetVerse", movable: false)
                window.initialFirstResponder = exit
            } else {
                let view = AdoptionView(choices: portraits, available: area.size)
                if let form { view.restore(from: form) }
                view.onAdopt = { [weak self, weak view] role, name in
                    guard let self, let view, self.form === view else { throw PetError.profile(PV_STALE_EPOCH) }
                    try self.adopt(role, name: name)
                }
                view.onCancel = { [weak self, weak view] in
                    guard let self, let view, self.form === view else { return }
                    self.cancel()
                }
                window = ActionPanel(view: view, title: "选一位桌面伙伴", movable: true)
                window.initialFirstResponder = view.cards.first
            }
            window.onDismiss = { [weak self, weak window] in
                guard let self, let window, self.panel === window else { return }
                self.cancel()
            }
            window.onQuit = window.onDismiss
            panel?.orderOut(nil)
            panel = window
            ready = false
        }
        guard let panel else { return }
        if !ready || !area.contains(panel.frame) {
            panel.setFrameOrigin(CGPoint(x: (area.midX-panel.frame.width/2).rounded(),
                                         y: (area.midY-panel.frame.height/2).rounded()))
        }
        let wasReady = ready
        ready = true
        guard fixedDisplay == nil else { return }
        if focus { panel.makeKeyAndOrderFront(nil) }
        else if !wasReady { panel.orderFront(nil) }
    }

    func launcherMenu() -> NSMenu {
        let menu = NSMenu()
        menu.addItem(withTitle: "显示 PetVerse", action: #selector(reopen), keyEquivalent: "").target = self
        menu.addItem(withTitle: "退出 PetVerse", action: #selector(cancel), keyEquivalent: "q").target = self
        return menu
    }

    private func observe() {
        let item = NSStatusBar.system.statusItem(withLength: NSStatusItem.squareLength)
        item.button?.image = NSImage(systemSymbolName: "moon.stars.fill", accessibilityDescription: "PetVerse")
        item.menu = launcherMenu()
        status = item
        for name in [NSApplication.didHideNotification, NSApplication.didUnhideNotification,
                     NSApplication.didChangeScreenParametersNotification] {
            NotificationCenter.default.addObserver(self, selector: #selector(environmentChanged(_:)), name: name, object: nil)
        }
        for name in [NSWorkspace.screensDidSleepNotification, NSWorkspace.screensDidWakeNotification,
                     NSWorkspace.willSleepNotification, NSWorkspace.didWakeNotification,
                     NSWorkspace.sessionDidResignActiveNotification, NSWorkspace.sessionDidBecomeActiveNotification,
                     NSWorkspace.activeSpaceDidChangeNotification, NSWorkspace.didActivateApplicationNotification,
                     NSWorkspace.didHideApplicationNotification, NSWorkspace.didTerminateApplicationNotification] {
            NSWorkspace.shared.notificationCenter.addObserver(self, selector: #selector(environmentChanged(_:)),
                                                              name: name, object: nil)
        }
    }

    @objc func environmentChanged(_ notification: Notification) {
        switch notification.name {
        case NSWorkspace.screensDidSleepNotification: screenOff = true
        case NSWorkspace.screensDidWakeNotification: screenOff = false
        case NSWorkspace.willSleepNotification: asleep = true
        case NSWorkspace.didWakeNotification: asleep = false
        case NSWorkspace.sessionDidResignActiveNotification: locked = true
        case NSWorkspace.sessionDidBecomeActiveNotification: locked = false
        case NSApplication.didHideNotification: hidden = true
        case NSApplication.didUnhideNotification: hidden = false
        default: break
        }
        refresh(focus: false)
    }

    @objc private func cancel() {
        guard !committing, !stopped, desktop == nil else { return }
        stop()
        quit()
    }

    private func retireChooser() {
        ready = false
        if fixedDisplay == nil {
            NotificationCenter.default.removeObserver(self)
            NSWorkspace.shared.notificationCenter.removeObserver(self)
            if let status { NSStatusBar.system.removeStatusItem(status) }
            status = nil
        }
        panel?.orderOut(nil)
        panel = nil
        portraits.removeAll()
    }

    func stop() {
        guard !stopped else { return }
        stopped = true
        retireChooser()
        desktop?.stop()
        desktop = nil
    }
}
