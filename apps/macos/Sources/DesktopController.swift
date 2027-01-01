import AppKit

/// Isolated replays may drive the actual selectors with a synthetic clock
/// and the state of their own capture. Only a live window uses the run loop.
@MainActor
struct DesktopTimers {
    let schedule: (Timer, TimeInterval) -> Void
    let released: () -> Bool

    static var system: Self {
        Self(schedule: { timer, _ in RunLoop.main.add(timer, forMode: .common) },
             released: { NSEvent.pressedMouseButtons & 1 == 0 })
    }
}

@MainActor
final class DesktopController: NSObject, PetInput {
    struct Surface<View: NSView> {
        let panel: ActionPanel
        let view: View
    }

    let engine: Engine
    var art: Artwork { engine.art }
    private(set) var pet = PetView()
    private var inputSince: TimeInterval?
    private(set) var book: Surface<DeskBook>?
    private(set) var identityCard: Surface<IdentityCard>?
    private(set) var switchFailed = false
    let panel: PetPanel
    let feedback = Feedback()
    let offscreen: Bool
    private let testLimits: PetGesture.Limits
    private let timers: DesktopTimers?
    private let smoke: SmokeProbe?
    private let readWindows: RoamScene.Query
    private let roam: RoamScene?
    private var ledgeEnabled = false
    lazy var desk = DeskSession(self)
    lazy var dialogue = DeskDialogue(self)
    private let deskReplay: (() -> PvDesktopInput)?
    lazy var companion = CompanionSession(app: self)
    var doubleClick: TimeInterval { offscreen ? testLimits.doubleClick : NSEvent.doubleClickInterval }
    var menuVisit: MenuVisit?
    var keyboardRequest: MenuID?
    // Offscreen replays drive the same populated NSMenu targets without
    // entering a system popup or directing input at another application.
    var replayOperations: ((NSMenu) -> Void)?
    var replayManagement: ((NSMenu) -> Void)?
    weak var statusButton: NSButton?
    var offersDirections: Bool { ledgeEnabled && art.pack.canCross && !engine.preview }
    func canManage(inMenuBar: Bool) -> Bool {
        !stopped && !sleeping && !screensSleeping && !inactiveSession && engine.frame.hasPet &&
            (inMenuBar || !dormant)
    }
    var keyboardReady: Bool {
        !dormant && engine.frame.hasPet && book == nil && interaction == nil && profile == nil && identityCard == nil &&
        proactive.panel == nil && !playing && !gesture.isDown && gesture.deadline == nil &&
        captureCheck == nil && inputDepth == 0 &&
        (offscreen || (panel.isVisible && canAnimate && panel.isOnActiveSpace && !NSApp.isHidden)) &&
        (roam?.environmentOK() ?? true)
    }
    private var inputDepth = 0
    private let coverage: (CGRect) -> WindowSnapshot.Result
    private func isCovered(_ display: Desktop.Display, on desktop: Desktop) -> Bool {
        let start = now
        let snapshot = coverage(desktop.flip(display.frame))
        desk.offer((start, snapshot))
        let gate = desktop.gate(on: display, snapshot: snapshot)
        if let roam {
            roam.clearDisplay = snapshot.complete && gate == PV_PRO_UNAVAILABLE && now >= start && now <= start + 0.100
            let session = signals.session()
            roam.desktopSafe = roam.clearDisplay && (session == PV_PRO_UNAVAILABLE || session == PV_PRO_CLEAR)
        }
        return gate == PV_PRO_BLOCKED
    }
    private let signals: ProactiveSignals
    let presentProactive: (ProactivePanel) -> Void
    lazy var proactive = ProactiveSession(app: self, signals: signals)
    lazy var echo = EchoSession(app: self)
    lazy var bubble = BlowSession(app: self)
    private var playing: Bool { echo.panel != nil || bubble.panel != nil }
    lazy var chain = ChainSession(app: self)

    var busy: Bool { competing || dialogue.panel != nil || pet.withdrawn }
    private var competing: Bool {
        dormant || playing || book != nil || interaction != nil || profile != nil || identityCard != nil || trackingMenu ||
        gesture.isDown || gesture.deadline != nil || !engine.frame.hasPet
    }

    func proactiveGate() -> UInt32 {
        guard let display else { return PV_PRO_UNKNOWN }
        let result = desktop.gate(on: display, snapshot: coverage(desktop.flip(display.frame)))
        if result == PV_PRO_BLOCKED && !fullScreen {
            fullScreen = true
            reconcileVisibility()
        }
        return result
    }
    private var trackingMenu = false
    func accepts(_ origin: UInt64) -> Bool { !stopped && engine.matches(origin) }

    func currentInput(_ event: NSEvent) -> Bool {
        !stopped && (inputSince.map { event.timestamp >= $0 } ?? true)
    }
    private var animationDeadline: TimeInterval?
    private var lastSnapshot: TimeInterval?
    private var trackingUntil: TimeInterval = 0
    private(set) var desktop: Desktop
    private(set) var display: Desktop.Display?
    private(set) var interaction: Surface<InteractionView>?
    private(set) var profile: Surface<ProfileCard>?
    private(set) var gesture: PetGesture
    private(set) var lastPerformance: UInt32?
    private(set) var hoverPoint: CGPoint?
    private var cursorPoint: CGPoint?
    private(set) var handVisible = false
    var onHandChange: ((Bool) -> Void)?
    private var menuBar: NSStatusItem?
    private var tick: Timer?
    private var singleClick: Timer?
    private var captureCheck: Timer?
    private var releaseFlash: Timer?
    private var lastStep: TimeInterval = 0
    private var missedUp = false
    private var sleeping = false
    private var screensSleeping = false
    private var inactiveSession = false
    private var appHidden = false
    private var occluded = false
    private var fullScreen = false
    private var stopped = false
    private var askingToQuit: DeskQuitPrompt?
    var replayQuit: ((NSAlert) -> NSApplication.ModalResponse)?
    private var unavailable: Bool { sleeping || screensSleeping || inactiveSession || appHidden }
    private var hostFlags: UInt32 {
        var flags: UInt32 = 0
        if sleeping { flags |= PV_HOST_ASLEEP }
        // Session inactivity subsumes display sleep, never an unrelated
        // occlusion, missing display or explicitly hidden application.
        if inactiveSession { flags |= PV_HOST_LOCKED }
        if (screensSleeping && !inactiveSession) || appHidden || occluded || display == nil {
            flags |= PV_HOST_HIDDEN
        }
        if fullScreen { flags |= PV_HOST_FULLSCREEN }
        return flags
    }
    var dormant: Bool { stopped || hostFlags != 0 }
    var ticking: Bool { tick?.isValid == true }
    private var now: TimeInterval { engine.uptime() }

    /// The test harness supplies a synthetic desktop and never presents a surface.
    init(engine: Engine, testDesktop: Desktop? = nil, smoke: SmokeProbe? = nil,
         testSignals: ProactiveSignals? = nil,
         testPresenter: ((ProactivePanel) -> Void)? = nil,
         testSnapshot: ((CGRect) -> WindowSnapshot.Result)? = nil,
         testCoverage: ((CGRect) -> [PvWindow])? = nil,
         testWindows: ((CGRect) -> [PvWindow])? = nil,
         testScene: RoamScene.Query? = nil, testObservation: ((UInt32) -> Void)? = nil,
         testLimits: PetGesture.Limits = .synthetic, testTimers: DesktopTimers? = nil,
         previewFixture: Bool = false, testDesk: (() -> PvDesktopInput)? = nil) {
        deskReplay = testDesktop == nil ? nil : testDesk
        self.engine = engine
        self.testLimits = testLimits
        gesture = PetGesture(discard: engine.cancel)
        self.smoke = smoke
        panel = PetPanel(view: pet)
        offscreen = testDesktop != nil
        timers = offscreen ? testTimers : .system
        // Presentation is independent of access to live observations. A temporary
        // pack may show a user-requested example with all signal sources inert.
        if offscreen || smoke != nil { presentProactive = testPresenter ?? { _ in } }
        else { presentProactive = { $0.present() } }
        if offscreen || smoke != nil || engine.mode != PV_OPEN_SINGLE || !engine.frame.hasPet {
            signals = testSignals ?? ProactiveSignals()
            readWindows = testScene ?? { WindowSnapshot.Result(windows: testWindows?($0) ?? [], reliable: true) }
            if offscreen, smoke == nil, engine.mode == PV_OPEN_SINGLE || (engine.preview && previewFixture), let testScene {
                roam = RoamScene(query: testScene, session: testSignals?.session ?? { PV_PRO_UNAVAILABLE })
                roam?.onObservation = testObservation
            } else { roam = nil }
            coverage = testSnapshot ?? { WindowSnapshot.Result(windows: testCoverage?($0) ?? [], reliable: true) }
        } else {
            signals = .system
            readWindows = { WindowSnapshot.query(in: $0) }
            // A menu can outlive its original Space or visibility. Check
            // the pet panel again at observation time, with no global hook.
            roam = RoamScene(query: readWindows, session: { [weak panel, signals] in
                guard let panel, signals.visible(panel) else { return PV_PRO_UNKNOWN }
                return signals.session()
            })
            coverage = { WindowSnapshot.query(in: $0) }
        }
        if !offscreen && smoke == nil {
            onHandChange = { show in
                if show {
                    NSCursor.pointingHand.set()
                } else if NSCursor.current === NSCursor.pointingHand {
                    NSCursor.arrow.set()
                }
            }
        }
        desktop = testDesktop ?? .current()
        super.init()
        lastStep = now
        configurePet()
        if let smoke {
            pet.onDraw = { smoke.draws += 1 }
            panel.ignoresMouseEvents = true
            if smoke.active {
                panel.level = NSWindow.Level(Int(CGWindowLevelForKey(.minimumWindow)) + 1)
                panel.collectionBehavior = [.canJoinAllSpaces, .stationary, .fullScreenAuxiliary, .ignoresCycle]
            }
        }
    }

    private func configurePet() {
        pet.input = self
        pet.offerHint = engine.speech.offer
        pet.setAccessibilityHelp(engine.speech.help)
        pet.setAccessibilityLabel(engine.name)
    }

    func start(recover: Bool = false) {
        if roam != nil && CharacterPack.ledgeEvents.contains(where: art.pack.supports) {
            ledgeEnabled = engine.ledge(engine.preview ? PV_LEDGE_FIXTURE : PV_LEDGE_ENABLE) != nil
        }
        // A ground-only pack can play without a single 17xx binding.
        if roam != nil { companion.bind(ledge: ledgeEnabled, interval: doubleClick) }
        if engine.mode == PV_OPEN_SINGLE { inactiveSession = signals.session() == PV_PRO_BLOCKED }
        if !offscreen {
            if smoke?.active != true { menuBar = installStatusItem() }
            appHidden = NSApp.isHidden
            observeEnvironment()
        }
        if smoke == nil {
            desk.prepare(replay: deskReplay)
        }
        updateDisplays(desktop, recover: recover)
        proactive.start()
    }

    func stop() {
        guard !stopped else { return }
        proactive.dismiss()
        cancelMenus()
        stopped = true
        askingToQuit?.cancel()
        NotificationCenter.default.removeObserver(self)
        NSWorkspace.shared.notificationCenter.removeObserver(self)
        statusButton = nil
        if let menuBar { NSStatusBar.system.removeStatusItem(menuBar) }
        menuBar = nil
        closeBook()
        changeHost(to: PV_HOST_EXIT)
        dismissIdentity()
        profile?.panel.orderOut(nil)
        profile = nil
        panel.orderOut(nil)
    }

    func updateDisplays(_ replacement: Desktop, recover: Bool = false) {
        guard !stopped else { return }
        cancelMenus()
        beginInput(freeze: true)
        defer { endInput() }
        proactive.dismiss()
        closeBook()
        // A new Space can reuse precisely the old bounds and window ID.
        if display != nil && !dormant { invalidateScene(); resetPlay() }
        else if display != nil { desk.reset() }
        let previous = display?.id
        let wanted = recover ? nil : previous
        var next = replacement.displays.first { $0.id == wanted } ?? replacement.displays.first
        if !unavailable {
            fullScreen = next.map { isCovered($0, on: replacement) } ?? false
            if recover, fullScreen, let free = replacement.displays.dropFirst().first(where: {
                !isCovered($0, on: replacement)
            }) {
                next = free
                fullScreen = false
            }
        }
        if next?.id != previous || recover || (!offscreen && occluded && (!panel.isVisible || canAnimate)) {
            occluded = false
        }
        desktop = replacement
        display = next
        reconcileVisibility()
        guard let next, !dormant else { return }
        cancelGesture()
        engine.bounds(desktop.flip(next.usable))
        if !engine.frame.hasPet && engine.mode != PV_OPEN_SINGLE && profile == nil { showProfile(.adopt) }
        if engine.frame.hasPet && (recover || (previous != nil && previous != next.id)) {
            engine.send(.recover)
        }
        if !desk.enabled {
            desk.bind()
            if desk.enabled { roam?.onCapture = { [weak desk] sample in desk?.offer(sample) } }
        }
        // A Space or display change can invalidate a support while next_ms is 0.
        lastSnapshot = nil
        if let identityCard, !next.usable.contains(identityCard.panel.frame) {
            dismissIdentity()
            showIdentity()
        }
        if let profile {
            let frame = profile.panel.frame
            if !desktop.displays.contains(where: { $0.usable.contains(frame) }) {
                center(profile.panel, in: next.usable)
            }
        }
        render()
        proactive.environmentChanged()
    }

    private func sampleDesk(force: Bool = false) {
        guard desk.enabled, !dormant, let display, force || desk.pending != nil || desk.awaitingReady else { return }
        // The pet can be temporarily ordered out by the core. Its own
        // withdrawal must not become a permanent loss of host visibility.
        let ready = !competing && proactive.panel == nil && (!handVisible || dialogue.panel != nil) &&
            companion.press == nil &&
            !chain.visible && companion.state?.active != true &&
            (offscreen || pet.withdrawn || signals.visible(panel))
        if desk.pending == nil && (force || (ready && engine.frame.idle && engine.frame.paused == 0)) {
            let start = now
            desk.offer((start, readWindows(desktop.flip(display.frame))))
        }
        guard let sample = desk.pending else { return }
        if desktop.gate(on: display, snapshot: sample.result) == PV_PRO_BLOCKED {
            fullScreen = true
            reconcileVisibility()
            return
        }
        desk.sample(on: display, ready: ready, session: signals.session)
    }

    /// Render only changed pose/scale/position. Retain the animation timer during drags.
    func render(keepClock: Bool = false, advancedAt: TimeInterval? = nil) {
        guard !dormant, engine.frame.hasPet else { stopClock(); return }
        chain.bind()
        echo.reconcile()
        updateRoam(freeze: advancedAt != nil)
        // The open/pick calls own menu-time geometry.
        if !trackingMenu {
            if windowInterval != nil {
                if lastSnapshot == nil { refreshWindows(using: desk.pending) }
            } else {
                lastSnapshot = nil
                trackingUntil = 0
            }
            guard !dormant else { return }
        }
        bubble.reconcile()
        sampleDesk()
        guard !dormant else { return }
        desk.applyVisibility()
        let state = engine.frame
        var target = desktop.flip(state.rect)
        if smoke?.active == true {
            // Use the same NSPanel and timer with the entire panel off screen.
            let left = desktop.displays.map { $0.frame.minX }.min() ?? 0
            target.origin.x = left - target.width - 32
        }
        target.origin.x.round()
        target.origin.y.round()
        let moved = target != panel.frame
        if target.size != panel.frame.size {
            panel.setFrame(target, display: false)
        } else if target.origin != panel.frame.origin {
            panel.setFrameOrigin(target.origin)
        }
        let scale = offscreen ? (display?.fixtureScale ?? panel.backingScaleFactor) : panel.backingScaleFactor
        let pixels = Int((state.size * scale).rounded())
        guard let sprite = art.sprite(physical: state.physical, pixels: pixels) else {
            companion.interrupt()
            chain.reset()
            stopClock()
            return
        }
        if sprite !== pet.sprite || (state.facing_left != 0) != pet.facingLeft { smoke?.changes += 1 }
        pet.display(sprite: sprite, frame: state)
        pet.activity = desk.state?.activity
        // The ears move away from a stationary pointer while looking up.
        // Only real pointer or panel movement can change that initial hit.
        if moved { endHover() }
        if let cursorPoint { updateHand(at: cursorPoint) }
        proactive.checkAnchor()
        if updateRoam(freeze: true) && engine.frame.poseChanged(since: state) {
            render(advancedAt: advancedAt)
            return
        }
        if !pet.withdrawn, !offscreen, !panel.isVisible {
            panel.display()
            panel.orderFrontRegardless()
            // An already hidden Space may produce no initial occlusion edge.
            // Reconcile once after AppKit has applied the order, even if the
            // animation clock never started.
            let origin = engine.epoch
            DispatchQueue.main.async { [weak self] in
                guard let self, self.accepts(origin) else { return }
                self.visibilityChanged()
            }
        }
        if smoke?.active == true { panel.displayIfNeeded() }
        if interaction != nil { positionInteraction() }
        let wasVisible = chain.visible
        chain.reconcile(available: !pet.withdrawn && !busy && proactive.panel == nil && smoke == nil)
        if chain.visible != wasVisible { animationDeadline = nil }
        if companion.enabled {
            if companion.state?.active == true && (!safeForCompanion || pet.withdrawn) {
                companion.interrupt()
            } else {
                companion.reconcile(at: advancedAt ?? lastStep)
            }
            if engine.frame.poseChanged(since: state) {
                render(advancedAt: advancedAt)
                return
            }
        }
        if desk.enabled {
            book?.view.sync(desk.state, privacyPending: desk.privacyNeedsSave)
            dialogue.reconcile(contrast: signals.contrast)
            if engine.frame.poseChanged(since: state) {
                render(advancedAt: advancedAt)
                return
            }
        }
        if !keepClock || !ticking { startClock(advancedAt: advancedAt) }
    }

    func withdrawPet(_ hidden: Bool) {
        guard hidden != pet.withdrawn else { return }
        pet.withdrawn = hidden
        if hidden {
            panel.orderOut(nil)
            feedback.stop()
            resetPointer()
        }
    }

    private func stopClock() {
        tick?.invalidate()
        tick = nil
    }

    private var canAnimate: Bool { pet.withdrawn || offscreen || smoke?.active == true || panel.occlusionState.contains(.visible) }

    // Resolve a tap against the pose that was clicked, even at either end
    // of the invitation. Ledge samples can still interrupt a pending tap.
    private var resolvingHighFive: Bool {
        gesture.pendingTouch?.accepting == true && engine.frame.awaitingHighFive
    }

    // Hold the pressed pose, but keep following its support while the
    // button is down and while an accepted invitation awaits confirmation.
    private var poseFrozen: Bool { (gesture.holdsPose && companion.press == nil) || resolvingHighFive }

    private var safeForCompanion: Bool {
        !dormant && roam?.desktopSafe == true && roam?.environmentOK() == true
    }

    private var windowInterval: TimeInterval? {
        if engine.frame.sampledFlight { return nil }
        if engine.frame.flying { return 0.1 }
        guard engine.support != 0 else { return nil }
        return now < trackingUntil ? 0.1 : 0.25
    }

    private func refreshWindows(using sample: RoamScene.Sample? = nil) {
        guard !dormant, let display, !engine.frame.sampledFlight else { return }
        let previous = engine.frame.rect
        let footing = engine.support
        // A press without a touch ticket is still a press. Keep physical
        // support checks running while suppressing new ride candidates.
        if footing != 0 && !playing && (busy || proactive.panel != nil) {
            engine.resetPlay()
        }
        if let roam, footing != 0 && ledgeEnabled {
            if !poseFrozen { engine.settleIdle() }
            roam.observe(engine, on: desktop, display: display, operation: PV_LEDGE_SAMPLE, using: sample)
            lastSnapshot = now
            if consumeCover() { return }
            if let visit = menuVisit, let offer = visit.offer, engine.ledgeState?.token != offer.token {
                visit.disable()
                scheduleWake()
            }
        } else {
            let start = sample?.start ?? now
            let result = sample?.result ?? readWindows(desktop.flip(display.usable))
            desk.offer((start, result))
            lastSnapshot = now
            guard result.complete, now >= start, now <= start + 0.100 else {
                // A failed read cannot detach a passenger. A speculative
                // collision in free flight or on release must be discarded.
                if footing == 0 { engine.windows([]) }
                return
            }
            engine.windows(result.windows)
        }
        if (gesture.isDown || gesture.deadline != nil) && footing != 0 && engine.support != footing {
            cancelGesture()
        }
        if engine.support != 0 && previous != engine.frame.rect {
            chain.reset()
            trackingUntil = now + 0.5
            resetPointer()
        }
    }

    // Animation and window geometry keep independent deadlines.
    var nextWake: TimeInterval? {
        guard !dormant, engine.frame.hasPet, !poseFrozen || engine.support != 0 else { return nil }
        if trackingMenu {
            let expiry = menuVisit?.expiry ?? .infinity
            let edge = engine.frame.has(PV_FLAG_INVITING) && engine.frame.next_ms > 0
                ? lastStep + Double(engine.frame.next_ms) / 1000 : .infinity
            let deadline = min(expiry, edge)
            return deadline.isFinite ? max(0.001, deadline - now) : nil
        }
        var deadline = poseFrozen ? .infinity : (animationDeadline ?? .infinity)
        if let deskDue = desk.deadline { deadline = min(deadline, deskDue) }
        if let cue = companion.deadline { deadline = min(deadline, cue) }
        if let hint = chain.deadline { deadline = min(deadline, hint) }
        if let interval = windowInterval, let lastSnapshot {
            deadline = min(deadline, lastSnapshot + interval)
        }
        if let talk = proactive.deadline { deadline = min(deadline, talk) }
        return deadline.isFinite ? max(0.001, deadline - now) : nil
    }

    private func startClock(advancedAt: TimeInterval? = nil) {
        stopClock()
        guard !dormant else { return }
        let anchor = advancedAt ?? (companion.state?.active == true ? lastStep : now)
        lastStep = max(anchor, roam?.approach?.start ?? -.infinity, roam?.verifiedAt ?? -.infinity)
        if advancedAt == nil { animationDeadline = nil }
        if engine.frame.next_ms == 0 || poseFrozen {
            animationDeadline = nil
        } else {
            let next = lastStep + Double(engine.frame.next_ms) / 1000
            animationDeadline = min(animationDeadline ?? .infinity, next)
        }
        scheduleWake()
    }

    // Reading, menus and preview pages can change the earliest deadline
    // without starting a new animation interval.
    func scheduleWake() {
        stopClock()
        desk.schedule(from: engine.stationarySince ?? lastStep)
        proactive.schedule(from: engine.stationarySince ?? lastStep)
        guard let timers, canAnimate, let interval = nextWake else { return }
        let timer = Timer(timeInterval: interval, target: self, selector: #selector(advance),
                          userInfo: engine.epoch, repeats: false)
        // Never ask AppKit to coalesce an observation beyond the core's
        // refresh deadline. Actual lateness still invalidates the old sample.
        let refresh = desk.deadline.map { $0 <= now + interval + 0.0005 } ?? false
        timer.tolerance = refresh ? 0 : (interval >= 0.2 && !playing && !chain.visible ? 0.015 : 0.001)
        tick = timer
        timers.schedule(timer, interval)
        if trackingMenu && !offscreen {
            timer.tolerance = 0
            RunLoop.main.add(timer, forMode: .eventTracking)
        }
    }

    @objc private func advance(_ source: Timer) {
        guard tick === source, let origin = source.userInfo as? UInt64, accepts(origin) else { return }
        tick = nil
        guard !dormant else { return }
        guard canAnimate else { updateVisibility(false); return }
        smoke?.advances += 1
        advanceFrame()
    }

    // All advancing paths, including panel and proactive callbacks, share
    // the same pre-step flight check. A zero-time read never requests data.
    private func advanceEngine(_ dt: UInt32, at time: TimeInterval, interrupting: Bool = false) -> Bool {
        guard !trackingMenu else { return true }
        guard let roam, let display else { return engine.step(dt) }
        let prior = engine.frame.sampledFlight
        guard roam.advance(engine, by: dt, on: desktop, display: display, interrupting: interrupting,
                           deadline: animationDeadline) else {
            return false
        }
        if roam.covered {
            lastStep = time
            fullScreen = true
            reconcileVisibility()
            return false
        }
        if prior && !engine.frame.sampledFlight {
            // The last autonomous observation also covers this contact or
            // fallback. Do not send pv_windows again in the very same wake.
            lastSnapshot = time
        }
        if let verifiedAt = roam.verifiedAt { lastSnapshot = verifiedAt }
        return true
    }

    private func consumeCover() -> Bool {
        guard roam?.covered == true else { return false }
        fullScreen = true
        reconcileVisibility()
        return true
    }

    private func invalidateScene() {
        cancelMenus()
        invalidateJump()
        desk.reset()
        roam?.invalidate(engine)
        lastSnapshot = nil
        trackingUntil = 0
    }

    @discardableResult
    private func updateRoam(freeze: Bool = false) -> Bool {
        guard let roam, engine.epoch != 0 else { return false }
        // Keep an existing survey alive until its mandatory final read.
        // Unknown coverage denies that read with FAILED, never with stale rows.
        let safe = roam.desktopSafe || (engine.frame.preparingLift && roam.ready(for: engine))
        let ready = safe && !busy && inputDepth == 0 && !handVisible && hoverPoint == nil &&
            proactive.panel == nil && engine.frame.paused == 0 && engine.frame.reduced == 0
        guard roam.ready(for: engine) != ready else { return false }
        // A press has already probed the displayed frame. Never advance it
        // underneath its pending ticket or deliver a departure over the press.
        if !freeze && !dormant && !poseFrozen && !trackingMenu {
            let time = now
            let dt = Engine.elapsed(from: engine.stationarySince ?? lastStep, to: time)
            let manual = roam.approach?.automatic == false
            if dt > 0 && !advanceEngine(dt, at: time, interrupting: !ready && !manual) { return false }
            lastStep = time
        }
        roam.allow(ready, engine: engine)
        animationDeadline = nil
        return true
    }

    private func settleChainTime() {
        let time = now
        guard !dormant, !trackingMenu, time > lastStep else { return }
        if advanceEngine(Engine.elapsed(from: lastStep, to: time), at: time) {
            lastStep = time
            animationDeadline = nil
        }
    }

    private func interruptChain() {
        let hadHint = chain.visible
        if hadHint { settleChainTime() }
        chain.reset()
        if hadHint && !dormant {
            // RESET can restore hover flags or a zero wake on identical art.
            if let sprite = pet.sprite, pet.displayed.physical == engine.frame.physical {
                pet.display(sprite: sprite, frame: engine.frame)
            }
            startClock(advancedAt: lastStep)
        }
    }

    // A command may close one surface and open another synchronously.
    // Keep the whole hand-off busy, including nested callbacks.
    func beginInput(freeze: Bool = false, petPress: Bool = false) {
        if menuVisit?.tracking == true || keyboardRequest != nil { cancelMenus() }
        if !petPress {
            // A command can arrive with a physical button still held.
            // Release the watchdog synchronously, even if the command
            // also suppresses every future animation wake.
            if companion.press != nil { cancelGesture() }
            else {
                companion.interrupt()
                interruptChain()
            }
        }
        if !trackingMenu { invalidateJump() }
        inputDepth += 1
        if updateRoam(freeze: freeze) && !freeze && !dormant {
            render(advancedAt: lastStep)
        }
    }

    func endInput() {
        inputDepth -= 1
        roamChanged()
    }

    func roamChanged() {
        if updateRoam() && !dormant { render(advancedAt: lastStep) }
    }

    // General animation is suspended while AppKit tracks a menu. The
    // invitation's existing acceptance window must not gain those seconds.
    // Advance just that offer up to the first non-offer frame.
    func settleMenuInvitation() {
        guard trackingMenu, !dormant, engine.frame.has(PV_FLAG_INVITING) else { return }
        let time = now
        var remaining = Engine.elapsed(from: lastStep, to: time)
        guard remaining > 0 else { return }
        lastStep = time
        while remaining > 0 && engine.frame.has(PV_FLAG_INVITING) {
            let step = min(remaining, engine.frame.next_ms)
            guard step > 0, engine.step(step) else { cancelMenus(); break }
            remaining -= step
        }
        render(advancedAt: time)
    }

    func advanceFrame(allowDelivery: Bool = true) {
        if trackingMenu {
            settleMenuInvitation()
            if let visit = menuVisit, visit.expired(at: now) {
                cancelMenus()
            } else if engine.support != 0, let interval = windowInterval, now >= (lastSnapshot ?? 0) + interval {
                // A callback already in flight may still invalidate a moving
                // bank. No regular timer is armed during menu tracking.
                refreshWindows()
                render(advancedAt: now)
            }
            scheduleWake()
            return
        }
        guard nextWake != nil else { return }
        let time = now
        if time < lastStep {
            desk.reset()
            companion.interrupt()
            bubble.cancel()
            chain.reset()
            if ledgeEnabled, let state = engine.ledgeState { engine.ledge(PV_LEDGE_MISS, token: state.token) }
            lastSnapshot = nil
            animationDeadline = nil
            lastStep = time
            render(advancedAt: time)
            return
        }
        let deskDue = desk.due(time)
        let talkDue = time + 0.0005 >= (proactive.deadline ?? .infinity)
        let prior = engine.frame
        let dt = Engine.elapsed(from: lastStep, to: time)
        // Update airborne obstacles before crossing the ledge. On a support,
        // advance the old pose first so a newly triggered fall starts at t=0.
        let due = windowInterval.map { time + 0.0005 >= (lastSnapshot ?? 0) + $0 } ?? false
        let before = engine.frame.flying
        if due && before { refreshWindows() }
        if engine.frame.next_ms > 0 && !poseFrozen {
            guard advanceEngine(dt, at: time) else { stopClock(); return }
        }
        if (deskDue || talkDue) && prior.next_ms == 0 { engine.settleIdle() }
        if due && !before && (lastSnapshot ?? 0) < time { refreshWindows() }
        if deskDue && !dormant { sampleDesk(force: true) }
        guard !dormant else { return }
        if time + 0.0005 >= (animationDeadline ?? .infinity) || engine.frame.poseChanged(since: prior) {
            animationDeadline = nil
        }
        lastStep = time
        render(advancedAt: time)
        if talkDue && allowDelivery { proactive.service() }
    }

    // The same monotonic axis is used even when reduced motion has stopped
    // the normal animation timer. Never infer elapsed time from wall time.
    @discardableResult
    func settleProactive(sync: Bool = true) -> Bool {
        guard !dormant, !poseFrozen, !trackingMenu else { return false }
        let time = now
        if engine.stationarySince != nil { engine.settleIdle() }
        else if time > lastStep {
            guard advanceEngine(Engine.elapsed(from: lastStep, to: time), at: time) else { return false }
        }
        lastStep = time
        if engine.support != 0 && roam?.verifiedAt == nil { refreshWindows() }
        return !sync || engine.sync(hostFlags)
    }

    /// Every live drag sample and panel input owns one awake interval. The
    /// event timestamp is reserved for gesture classification and velocity.
    /// A held frame can have no timer and is never covered by settleIdle().
    func settlePlayInput(opening: Bool = false) -> TimeInterval? {
        guard !dormant, !poseFrozen else { return nil }
        let start = engine.stationarySince ?? lastStep
        let time = max(start, now)
        guard advanceEngine(Engine.elapsed(from: start, to: time), at: time) else { return nil }
        lastStep = time
        animationDeadline = nil
        if opening { resetPointer() }
        if engine.support != 0 && roam?.verifiedAt == nil { refreshWindows() }
        return time
    }

    // Resigning key can be the first half of a mouse-down on the pet.
    // Keep its exact displayed pixels until this dispatch finishes. CLOSE
    // has already withdrawn the panel and retained the matching core pose.
    func finishBubbleDismissal() {
        stopClock()
        let origin = engine.epoch, stamp = engine.frame.input_stamp
        DispatchQueue.main.async { [weak self] in
            guard let self, self.accepts(origin), !self.busy, self.engine.frame.input_stamp == stamp,
                  let time = self.settlePlayInput() else { return }
            self.render(advancedAt: time)
        }
    }

    // Only synchronous host boundaries invalidate the entire play context.
    // Individual button callbacks use the panel's original token instead.
    private func resetPlay() {
        companion.interrupt()
        bubble.detach()
        echo.detach()
        engine.resetPlay()
    }

    private func resetPointer() {
        updateHand(at: nil)
        endHover()
    }

    private var canJump: Bool {
        trackingMenu && menuVisit?.keyboard == true && !dormant && offersDirections && engine.support != 0 &&
        !gesture.isDown && gesture.deadline == nil && interaction == nil && identityCard == nil &&
        profile == nil && !playing && proactive.panel == nil &&
        engine.frame.paused == 0 && engine.frame.reduced == 0
    }

    func beginJump(_ visit: MenuVisit) {
        guard menuVisit === visit, visit.keyboard, !visit.cancelled, canJump, let roam, let display else { return }
        let state = roam.observe(engine, on: desktop, display: display, operation: PV_LEDGE_OPEN,
                                 expires: (visit.opened + MenuVisit.timeout).nextDown)
        lastSnapshot = now
        guard !consumeCover(), menuVisit === visit, !visit.cancelled else {
            if let state, state.phase == PV_LEDGE_PHASE_MENU { engine.cancelLedge(token: state.token) }
            return
        }
        if let state, state.phase == PV_LEDGE_PHASE_MENU { visit.offer = state }
        render(advancedAt: now)
    }

    func endJump(_ visit: MenuVisit) {
        guard let offer = visit.offer, accepts(visit.origin) else { return }
        defer { engine.cancelLedge(token: offer.token) }
        guard !visit.cancelled, let choice = visit.choice, canJump, let display, let roam, !visit.expired(at: now),
              (choice == PV_LEDGE_LEFT && offer.directions & PV_LEDGE_DIR_LEFT != 0) ||
              (choice == PV_LEDGE_RIGHT && offer.directions & PV_LEDGE_DIR_RIGHT != 0),
              engine.ledgeState?.token == offer.token else { return }
        roam.observe(engine, on: desktop, display: display, operation: choice, token: offer.token,
                     expires: (visit.opened + MenuVisit.timeout).nextDown)
        lastSnapshot = now
        _ = consumeCover()
    }

    func invalidateJump() {
        guard ledgeEnabled else { return }
        if let visit = menuVisit {
            if let offer = visit.offer { engine.cancelLedge(token: offer.token) }
            visit.disable()
        } else {
            engine.cancelLedge()
        }
        roam?.reconcileApproach(engine)
    }

    func trackMenu(_ open: Bool) {
        guard trackingMenu != open else { return }
        beginInput()
        defer { endInput() }
        if open {
            desk.reset()
            if !dormant && !poseFrozen && !engine.frame.sampledFlight {
                if engine.stationarySince != nil { engine.settleIdle() }
                else if now > lastStep {
                    _ = advanceEngine(Engine.elapsed(from: lastStep, to: now), at: now, interrupting: true)
                }
            }
            lastStep = now
            trackingMenu = true
            engine.holdMenu(true)
            echo.close()
            if !dormant {
                let prior = engine.frame
                resetPlay()
                if engine.frame.poseChanged(since: prior) || engine.frame.poseChanged(since: pet.displayed) {
                    render(advancedAt: lastStep)
                }
            }
            proactive.dismiss()
            cancelGesture()
            interruptReunion()
            scheduleWake()
        } else {
            trackingMenu = false
            engine.holdMenu(false)
            lastStep = now
            animationDeadline = nil
            if lastSnapshot != nil { lastSnapshot = lastStep }
            render(advancedAt: lastStep)
        }
    }

    private func interruptReunion() {
        guard !dormant, let snapshot = engine.life,
              snapshot.flags & (PV_LIFE_REUNION_PENDING | PV_LIFE_REUNION_ACTIVE) != 0 else { return }
        engine.send(engine.frame.has(PV_FLAG_STANDING) ? .stand : .sit)
        render()
    }

    // MARK: Gestures

    private func localPoint(_ screen: CGPoint) -> CGPoint {
        pet.convert(panel.convertPoint(fromScreen: screen), from: nil)
    }

    // 只跟踪本窗口收到的点。换帧时轮廓可能移出指针，举爪计时仍保留最初的命中。
    private func updateHand(at point: CGPoint?) {
        cursorPoint = nil
        if let point, !dormant, !trackingMenu, book == nil, profile == nil, identityCard == nil, interaction == nil, !playing, !gesture.dragging,
           panel.frame.contains(point),
           offscreen || (canAnimate && panel.isVisible && panel.isOnActiveSpace && !NSApp.isHidden) {
            cursorPoint = point
            if pet.containsBody(localPoint(point)) {
                // 非激活窗口也能显示小手。仅在取得光标时确认顶层命中，隔离自测不碰系统指针。
                if handVisible { return }
                if offscreen || smoke != nil || engine.mode != PV_OPEN_SINGLE ||
                   NSWindow.windowNumber(at: point, belowWindowWithWindowNumber: 0) == panel.windowNumber {
                    handVisible = true
                    onHandChange?(true)
                } else {
                    cursorPoint = nil
                }
                return
            }
        }
        guard handVisible else { return }
        handVisible = false
        onHandChange?(false)
    }

    private func endHover() {
        guard hoverPoint != nil else { return }
        hoverPoint = nil
        engine.send(.pointerLeave)
    }

    private func mouseMoved(to screenPoint: CGPoint) {
        guard !playing, proactive.view == nil, hoverPoint != screenPoint, !gesture.isDown, gesture.deadline == nil,
              interaction == nil, profile == nil, identityCard == nil, !trackingMenu, !occluded else { return }
        let hit = pet.containsBody(localPoint(screenPoint))
        if hit, hoverPoint != nil {
            hoverPoint = screenPoint
            return
        }
        if !hit && hoverPoint == nil { return }
        // Settle the previous pose at the event time. The first 200 ms do
        // not change the pose, but they can shorten the very next deadline.
        if now > lastStep { advanceFrame(allowDelivery: false) }
        if hit, handVisible, companion.state?.active != true, engine.frame.has(PV_FLAG_HOVER_ELIGIBLE),
           pet.containsBody(localPoint(screenPoint)) {
            hoverPoint = screenPoint
            engine.send(.pointerEnter)
        } else {
            endHover()
        }
        render(advancedAt: now)
    }

    func petMouse(_ event: NSEvent, at screenPoint: CGPoint) {
        let time = now
        guard !pet.withdrawn, !dormant, engine.frame.hasPet, currentInput(event) else { return }
        if let press = companion.press, event.timestamp < press.stamp { return }
        guard desktop.displays.contains(where: { $0.frame.contains(screenPoint) }) else {
            cancelGesture()
            return
        }
        let point = desktop.flip(screenPoint)
        let hadHand = handVisible
        defer {
            // With reduced motion the body still receives hits, but the core
            // has no dwell animation to wake us when the pointer moves away.
            roamChanged()
            if proactive.active && hadHand != handVisible { scheduleWake() }
        }
        switch event.type {
        case .mouseEntered, .cursorUpdate: updateHand(at: screenPoint)
        case .mouseMoved:
            updateHand(at: screenPoint)
            if handVisible { roamChanged() }
            mouseMoved(to: screenPoint)
        case .mouseExited:
            updateHand(at: nil)
            if hoverPoint != nil {
                if now > lastStep { advanceFrame(allowDelivery: false) }
                endHover()
                render(advancedAt: now)
            }
        case .leftMouseDown:
            let local = localPoint(screenPoint)
            guard book == nil, profile == nil, identityCard == nil, pet.containsBody(local) else { return }
            if trackingMenu { cancelMenus(); return }
            // Snapshot the displayed pixels before leaving hover or changing time.
            // Even a press without a single-click ticket may start a drag.
            if gesture.isDown { cancelGesture(); return }
            let limits = offscreen ? testLimits : PetGesture.Limits.system()
            let second = event.clickCount >= 2 && gesture.deadline.map { event.timestamp < $0 } == true
            if !second, companion.press != nil, let deadline = gesture.deadline {
                if time.nextUp >= deadline { settleClick(at: time) }
                else { companion.interrupt() }
            }
            let wasShown = chain.visible
            chain.beforeDown(timestamp: event.timestamp)
            let join = gesture.deadline == nil && companion.enabled && safeForCompanion
                ? companion.begin(at: local, event: event, now: time, lastStep: lastStep, interval: limits.doubleClick)
                : nil
            let touch = join ?? pet.touch(at: local, engine: engine)
            if join == nil && !second { companion.interrupt() }
            chain.afterDown(touch)
            // Only after the displayed press is locked may we charge the
            // interval since the last wake (up to six seconds on a still).
            if wasShown { settleChainTime() }
            beginInput(freeze: true, petPress: true)
            defer { endInput() }
            bubble.close()
            echo.close()
            if join == nil { engine.resetPlay() }
            dialogue.dismiss()
            proactive.dismiss()
            endHover()
            singleClick?.invalidate()
            singleClick = nil
            releaseFlash?.invalidate()
            stopClock()
            let result = gesture.down(at: point, origin: desktop.flip(panel.frame).origin, time: event.timestamp,
                                      clickCount: event.clickCount, limits: limits, touch: touch)
            if second { companion.interrupt() }
            perform(result, cursor: point)
            guard gesture.isDown else { return }
            if join != nil {
                settleCompanion(at: time)
                render(advancedAt: time)
            } else if engine.frame.poseChanged(since: pet.displayed) { render(advancedAt: lastStep) }
            pet.pressed = true
            pet.displayIfNeeded()
            if engine.support != 0 { startClock() }
            watchCapture(true)
        case .leftMouseDragged:
            perform(gesture.move(to: point, time: event.timestamp), cursor: point)
            if companion.press?.listen == true && !companion.inside(localPoint(screenPoint)) {
                companion.discardPress()
            }
        case .leftMouseUp:
            guard gesture.isDown else { return }
            watchCapture(false)
            // Include a coalesced final movement even if no drag was delivered.
            perform(gesture.move(to: point, time: event.timestamp), cursor: point, finalSample: true)
            if !gesture.dragging && !gesture.holdsPose {
                _ = gesture.up(at: point, time: event.timestamp)
                if companion.state?.active == true { settleCompanion(at: time) }
                render(advancedAt: lastStep)
                return
            }
            if !gesture.dragging, let press = companion.press {
                settleCompanion(at: time)
                companion.release(at: localPoint(screenPoint), event: event, now: time)
                let result = gesture.up(at: point, time: event.timestamp, releasedAt: time, immediate: press.listen)
                if case .touch(let ticket) = result { companion.commit(ticket) }
                else if gesture.deadline != nil { scheduleSingleClick() }
                pet.pressed = false
                render(advancedAt: time)
                return
            }
            let result = gesture.up(at: point, time: event.timestamp)
            if result == .none {
                if chain.pressing != nil { settleChainTime() }
                scheduleSingleClick()
                clearPressSoon()
                startClock()
            } else {
                pet.pressed = false
                perform(result, cursor: point)
            }
        default: break
        }
    }

    private func perform(_ result: PetGesture.Result, cursor: CGPoint, finalSample: Bool = false) {
        switch result {
        case .none: break
        case .touch(let ticket):
            // An independent new down can also settle a previous single tap.
            if engine.support != 0 { refreshWindows() }
            commit(ticket)
        case .chat: showInteraction(keyboard: false)
        case .drag(let origin):
            companion.interrupt()
            if chain.pressing != nil { chain.reset() }
            updateHand(at: nil)
            pet.pressed = false
            feedback.stop()
            if interaction != nil { closeInteraction() }
            let continuing = engine.frame.has(PV_FLAG_HELD)
            if continuing {
                guard settlePlayInput() != nil else { return }
            } else {
                // Mouse-down freezes the old pose until real drag intent.
                lastStep = now
                animationDeadline = nil
            }
            let rect = CGRect(origin: origin, size: engine.frame.rect.size)
            if let next = desktop.target(for: rect, cursor: cursor, current: display?.id), next.id != display?.id {
                gesture.crossedDisplay()
                invalidateScene()
                engine.resetPlay()
                display = next
                engine.bounds(desktop.flip(next.usable))
            }
            engine.drag(to: origin)
            if !finalSample { render(advancedAt: lastStep) }
        case .release(let velocity):
            refreshWindows()
            engine.release(velocity: velocity)
            checkCoverage()
            render(advancedAt: lastStep)
        }
    }

    @objc func cancelGesture() {
        let prior = engine.frame
        companion.interrupt()
        interruptChain()
        invalidateJump()
        if menuVisit?.tracking == true { cancelMenus() }
        let waiting = handVisible || hoverPoint != nil || gesture.deadline != nil
        defer {
            roamChanged()
            if proactive.active && waiting { scheduleWake() }
        }
        resetPointer()
        captureCheck?.invalidate()
        captureCheck = nil
        releaseFlash?.invalidate()
        releaseFlash = nil
        singleClick?.invalidate()
        singleClick = nil
        pet.pressed = false
        let resumeClock = gesture.isDown || resolvingHighFive
        if gesture.cancel() {
            refreshWindows()
            engine.cancelDrag()
            render()
        } else if engine.frame.poseChanged(since: prior) {
            render()
        } else if resumeClock {
            startClock()
        }
    }

    func watchCapture(_ pressed: Bool) {
        captureCheck?.invalidate()
        captureCheck = nil
        guard pressed, let timers else { return }
        missedUp = false
        let timer = Timer(timeInterval: 0.12, target: self, selector: #selector(checkCapture),
                          userInfo: engine.epoch, repeats: true)
        captureCheck = timer
        timers.schedule(timer, 0.12)
    }

    @objc private func checkCapture(_ source: Timer) {
        guard captureCheck === source, let origin = source.userInfo as? UInt64, accepts(origin) else { return }
        // Check the button only while our own view has an active capture. Two
        // misses avoid racing a pending mouse-up in the run loop.
        let up = timers?.released() == true
        if up && missedUp {
            if let drum = echo.view?.drum, drum.mouseHeld { drum.lostCapture() }
            else { cancelGesture() }
        }
        missedUp = up
    }

    private func clearPressSoon() {
        guard let timers else { pet.pressed = false; return }
        let timer = Timer(timeInterval: 0.07, target: self, selector: #selector(clearPress),
                          userInfo: engine.epoch, repeats: false)
        releaseFlash = timer
        timers.schedule(timer, 0.07)
    }

    @objc private func clearPress(_ source: Timer) {
        guard releaseFlash === source, let origin = source.userInfo as? UInt64, accepts(origin) else { return }
        pet.pressed = false
        releaseFlash = nil
    }

    private func scheduleSingleClick() {
        guard let timers, let deadline = gesture.deadline else { return }
        let wait = max(0.001, deadline - now)
        let timer = Timer(timeInterval: wait, target: self,
                          selector: #selector(singleClickDue), userInfo: engine.epoch, repeats: false)
        singleClick = timer
        timers.schedule(timer, wait)
    }

    @objc private func singleClickDue(_ source: Timer) {
        guard singleClick === source, let origin = source.userInfo as? UInt64, accepts(origin) else { return }
        settleClick(at: now)
        if gesture.deadline != nil { scheduleSingleClick() }
    }

    func settleClick(at time: TimeInterval) {
        defer { roamChanged() }
        singleClick?.invalidate()
        singleClick = nil
        // 窗沿可能刚在上次采样之后消失。即使这次双击期限更短，也要先确认落脚点。
        if let deadline = gesture.deadline, time >= deadline, engine.support != 0 {
            refreshWindows()
            if gesture.deadline == nil { render(); return }
        }
        // Absolute uptime and up + interval can differ by one floating-point
        // step at exactly the same millisecond (notably with a 0.9 s setting).
        if let press = companion.press, gesture.pendingTouch == press.ticket,
           let deadline = gesture.deadline, time.nextUp >= deadline {
            let target = now
            settleCompanion(at: target)
            if target.nextUp >= deadline, case .touch(let ticket) = gesture.settle(at: max(target, deadline)) {
                companion.commit(ticket)
            }
            render(advancedAt: target)
            return
        }
        if case .touch(let ticket) = gesture.settle(at: time) { commit(ticket) }
        else if proactive.active { scheduleWake() }
    }

    /// Withdraw just this lease. A late mouse-up cannot settle a newer
    /// ticket, and the same physical button may still become a drag.
    func withdraw(_ ticket: TouchTicket) {
        if gesture.pendingTouch == ticket {
            singleClick?.invalidate()
            singleClick = nil
        }
        gesture.withdraw(ticket)
        pet.pressed = false
    }

    private func settleCompanion(at time: TimeInterval) {
        guard safeForCompanion, time >= lastStep,
              advanceEngine(Engine.elapsed(from: lastStep, to: time), at: time) else {
            companion.interrupt()
            return
        }
        lastStep = time
        animationDeadline = nil
    }

    private func commit(_ ticket: TouchTicket) {
        if chain.pressing == ticket {
            settleChainTime()
            chain.release(ticket)
        }
        let result = engine.commit(ticket)
        render()
        if result == PV_EFFECT_HEART || result == PV_EFFECT_SPARK { sparkle(heart: result == PV_EFFECT_HEART) }
    }

    func activateIntent(_ displayed: PvFrameEx, origin: UInt64) {
        guard accepts(origin), !dormant,
              let ticket = engine.intent(displayed, accepting: displayed.awaitingHighFive, origin: origin) else { return }
        beginInput(freeze: true)
        defer { endInput() }
        bubble.close()
        echo.close()
        proactive.dismiss()
        if engine.support != 0 { refreshWindows() }
        commit(ticket)
    }

    func performMenuItem(_ index: UInt32, origin: UInt64) {
        let invited = index == 0 && art.pack.hasInvite
        let author = (engine.preview || (offscreen && engine.mode == PV_OPEN_LOCAL)) &&
            art.pack.manualIndices.contains(index)
        guard accepts(origin), !busy, proactive.panel == nil, invited || author else { return }
        beginInput()
        defer { endInput() }
        endHover()
        lastPerformance = engine.perform(index, origin: origin) ? index : nil
        render()
    }

    func trigger(_ event: PetEvent, origin: UInt64? = nil) {
        let expected = origin ?? engine.epoch
        guard accepts(expected) else { return }
        let reset: Bool
        switch event {
        case .size96, .size104, .recover, .pause, .reduceMotion: reset = true
        default: reset = false
        }
        beginInput(freeze: reset && engine.frame.sampledFlight)
        defer { endInput() }
        if reset { invalidateScene() }
        bubble.close()
        echo.close()
        endHover()
        proactive.dismiss()
        if event == .recover {
            closeInteraction()
            updateDisplays(offscreen ? desktop : .current(), recover: true)
            return
        }
        if dormant {
            switch event {
            case .pause, .resume, .size96, .size104, .reduceMotion, .normalMotion: break
            default: return
            }
        }
        engine.send(event, origin: expected)
        render()
        if (event == .resume || event == .normalMotion) && desk.enabled { checkCoverage() }
        if event == .resume && proactive.active { proactive.environmentChanged() }
    }

    func activatePet() -> Bool {
        guard !pet.withdrawn, book == nil, !dormant, !gesture.isDown, !trackingMenu, profile == nil, keyboardRequest == nil else { return false }
        let shown = pet.displayed
        if shown.awaitingHighFive {
            guard engine.frame.awaitingHighFive else { return false }
            cancelGesture()
            activateIntent(shown, origin: engine.epoch)
            return engine.frame.event == PV_EVT_INVITE_HIT
        }
        showInteraction()
        return interaction != nil || dialogue.panel != nil
    }

    private func sparkle(heart: Bool) {
        guard !dormant, let display else { return }
        if offscreen {
            feedback.view.reduced = engine.frame.reduced != 0
            feedback.view.affectionate = heart
            feedback.view.progress = 0
            return
        }
        let reduced = engine.frame.reduced != 0 || NSWorkspace.shared.accessibilityDisplayShouldReduceMotion
        feedback.play(over: panel.frame, within: display.usable, reduced: reduced, heart: heart)
    }

    // MARK: Explicitly opened windows

    private func center(_ window: NSWindow, in area: CGRect) {
        let frame = window.frame
        window.setFrameOrigin(CGPoint(x: (area.midX - frame.width / 2).rounded(),
                                      y: (area.midY - frame.height / 2).rounded()))
    }

    var canOpenBook: Bool {
        guard !dormant, desk.enabled, engine.mode == PV_OPEN_SINGLE, let area = display?.usable else { return false }
        return area.width >= 288 && area.height >= 386
    }

    func openBook(_ page: DeskBook.Page, error: String? = nil) {
        guard canOpenBook, let area = display?.usable else { return }
        beginInput()
        defer { endInput() }
        closeBook()
        proactive.dismiss()
        desk.reset()
        bubble.close()
        echo.close()
        closeInteraction()
        dismissIdentity()
        dismissProfile()
        cancelGesture()
        guard settleProactive(sync: false), let state = desk.state else { return }
        let names = [PV_DESK_STAR, PV_DESK_LEAF, PV_DESK_LETTER].map { engine.deskText(PV_DESK_ITEM_NAME, item: $0) }
        guard !names.contains("") else { return }
        let view = DeskBook(page: page, usable: area, names: names, portrait: art.portrait)
        view.refresh(state, privacyPending: desk.privacyNeedsSave, error: error)
        let window = DeskBookPanel(view: view, title: page.title, movable: true)
        book = Surface(panel: window, view: view)
        let origin = engine.epoch
        view.action = { [weak self, weak view] command in
            guard let self, let view, self.book?.view === view, self.accepts(origin), !self.dormant else { return }
            @MainActor func edit(_ op: UInt32, _ argument: UInt32 = 0) {
                let saved = self.desk.change(op, arg: argument, origin: origin)
                guard let state = self.desk.state, self.book?.view === view else { return }
                view.refresh(state, privacyPending: self.desk.privacyNeedsSave,
                             error: saved ? nil : "保存失败，请稍后重试。")
                NSAccessibility.post(element: view.status, notification: .valueChanged)
            }
            switch command {
            case .consent(let flag, let allow):
                guard view.page == .memory, let state = self.desk.state,
                      flag == PV_DESK_MEMORY || (flag == PV_DESK_SHARE && state.options & PV_DESK_MEMORY != 0)
                else { return }
                let removing = flag == PV_DESK_MEMORY ? PV_DESK_MEMORY | PV_DESK_SHARE : flag
                edit(PV_DESK_SET, allow ? state.options | flag : state.options & ~removing)
            case .correct(let preference):
                if view.page == .memory { edit(PV_DESK_CORRECT, preference) }
            case .forget:
                if view.page == .memory { edit(PV_DESK_FORGET) }
            case .close: self.closeBook(resuming: true)
            case .explore:
                self.closeBook(resuming: true)
                guard self.accepts(origin), !self.dormant else { return }
                if !self.desk.change(PV_DESK_EXPLORE, origin: origin) {
                    self.openBook(.collection, error: "这会儿还不能出门，稍后再试。")
                }
            }
        }
        window.onDismiss = { [weak view] in view?.action?(.close) }
        window.onQuit = { [weak self, weak view] in
            guard let self, let view, self.book?.view === view, self.accepts(origin) else { return }
            self.quit()
        }
        center(window, in: area)
        window.initialFirstResponder = view.controls.first(where: \.isEnabled)
        if !offscreen { window.makeKeyAndOrderFront(nil) }
        window.makeFirstResponder(window.initialFirstResponder)
        render()
    }

    func closeBook(resuming: Bool = false) {
        guard let book else { return }
        self.book = nil
        book.view.revoke()
        book.panel.onDismiss = nil
        book.panel.onQuit = nil
        book.panel.orderOut(nil)
        book.panel.contentView = nil
        if resuming && !dormant {
            _ = settleProactive()
            checkCoverage()
        }
    }

    func showIdentity() {
        closeBook()
        guard !dormant, let area = display?.usable, engine.persistent,
              let id = engine.identity, id.epoch != 0, accepts(id.epoch) else { return }
        beginInput()
        defer { endInput() }
        bubble.close()
        echo.close()
        if let identityCard {
            if !offscreen { identityCard.panel.makeKeyAndOrderFront(nil) }
            return
        }
        proactive.dismiss()
        cancelGesture()
        closeInteraction()
        if profile != nil { dismissProfile() }
        let view = IdentityCard(name: engine.name, identity: id, portrait: art.portrait, available: area.size,
                                simulated: offscreen)
        let window = ActionPanel(view: view, title: "伙伴身份卡", movable: true)
        identityCard = Surface(panel: window, view: view)
        let origin = id.epoch
        view.onClose = { [weak self, weak view] in
            guard let self, let view, self.accepts(origin), self.identityCard?.view === view else { return }
            self.dismissIdentity()
        }
        view.onCopy = { [weak self, weak view] value in
            guard let self, let view, self.accepts(origin), self.identityCard?.view === view,
                  !self.offscreen else { return false }
            let pasteboard = NSPasteboard.general
            pasteboard.clearContents()
            return pasteboard.setString(value, forType: .string)
        }
        window.onDismiss = view.onClose
        window.onQuit = { [weak self, weak view] in
            guard let self, let view, self.accepts(origin), self.identityCard?.view === view else { return }
            self.quit()
        }
        center(window, in: area)
        window.initialFirstResponder = view.copyButtons.first
        if !offscreen { window.makeKeyAndOrderFront(nil) }
        window.makeFirstResponder(view.copyButtons.first)
    }

    private func dismissIdentity() {
        guard let surface = identityCard else { return }
        identityCard = nil
        surface.view.onCopy = nil
        surface.panel.orderOut(nil)
        surface.panel.contentView = nil
        roamChanged()
        if proactive.active { scheduleWake() }
    }

    @discardableResult
    func changeCompanion(_ change: CompanionChange, origin: UInt64) -> Bool {
        guard engine.allowsMultiple, accepts(origin), !dormant, let display else { return false }
        if case .select(let id) = change, engine.identity?.instanceID == id { return true }
        // Settle the old clock before the atomic store transaction. A failed
        // switch leaves that same session, its controls and its grants intact.
        guard settleProactive(), engine.switchTo(change, origin: origin), engine.epoch != origin else {
            switchFailed = true
            render()
            return false
        }
        switchFailed = false
        stopClock()
        for timer in [captureCheck, releaseFlash, singleClick] { timer?.invalidate() }
        captureCheck = nil
        releaseFlash = nil
        singleClick = nil
        missedUp = false
        cancelMenus()
        menuVisit = nil
        trackingMenu = false
        engine.holdMenu(false)
        gesture = PetGesture(discard: engine.cancel)
        hoverPoint = nil
        updateHand(at: nil)
        feedback.stop()
        bubble.detach()
        echo.detach()
        proactive.resetForSwitch()
        interaction?.panel.onResign = nil
        interaction?.panel.orderOut(nil)
        interaction = nil
        dismissIdentity()
        profile?.panel.orderOut(nil)
        profile = nil
        lastPerformance = nil
        lastSnapshot = nil
        trackingUntil = 0
        animationDeadline = nil
        lastStep = now
        inputSince = lastStep
        // Detach old tracking areas and accessibility actions even when the
        // next companion starts on precisely the same bitmap and coordinates.
        pet.input = nil
        pet = PetView()
        configurePet()
        panel.contentView = pet
        engine.sync(hostFlags)
        engine.bounds(desktop.flip(display.usable))
        render()
        proactive.start()
        return true
    }

    func showProfile(_ mode: ProfileCard.Mode) {
        closeBook()
        guard !dormant, mode != .adoptAgain || (engine.allowsMultiple && engine.epoch != 0),
              mode != .adopt || (engine.mode != PV_OPEN_SINGLE && !engine.frame.hasPet) else { return }
        beginInput()
        defer { endInput() }
        bubble.close()
        echo.close()
        dismissIdentity()
        proactive.dismiss()
        if let profile, profile.view.mode == mode {
            if !offscreen { profile.panel.makeKeyAndOrderFront(nil) }
            return
        }
        guard let area = display?.usable else { return }
        cancelGesture()
        interruptReunion()
        closeInteraction()
        profile?.panel.orderOut(nil)
        let origin = engine.epoch
        let view = ProfileCard(mode: mode, name: engine.name, art: art, speech: engine.speech,
                               preview: engine.preview, simulated: offscreen && mode == .adoptAgain,
                               compact: area.height < 548,
                               availableWidth: floor(area.width - 12))
        let window = ActionPanel(view: view, title: mode == .help ? "手势帮助" : view.confirm.title, movable: true)
        profile = Surface(panel: window, view: view)
        center(window, in: area)
        view.onSave = { [weak self, weak view] name in
            guard let self, let view, self.profile?.view === view, self.accepts(origin), !self.dormant else { return false }
            if mode == .adoptAgain { return self.changeCompanion(.adopt(name), origin: origin) }
            guard self.engine.save(name: name, renaming: mode == .rename, origin: origin) else {
                switch self.engine.nameStatus {
                case PV_STORE_BUSY: view.saveProblem = "档案正忙，昵称未保存。请稍后再试。"
                case PV_STALE_EPOCH: view.saveProblem = "档案已更改，请重新打开应用。"
                default: break
                }
                return false
            }
            self.dismissProfile()
            self.pet.setAccessibilityLabel(self.engine.name)
            self.render()
            return true
        }
        view.onClose = { [weak self, weak view] in
            guard let self, let view, self.profile?.view === view, self.accepts(origin) else { return }
            self.dismissProfile()
        }
        window.onDismiss = view.onClose
        window.onQuit = { [weak self, weak view] in
            guard let self, let view, self.profile?.view === view, self.accepts(origin) else { return }
            self.quit()
        }
        if mode == .help {
            view.onKeyboard = { [weak self, weak view] in
                guard let view else { return }
                self?.openOperations(from: view, origin: origin)
            }
        }
        window.initialFirstResponder = mode == .help ? view.confirm : view.nameField
        if !offscreen { window.makeKeyAndOrderFront(nil) }
        if !offscreen || mode == .help { window.makeFirstResponder(window.initialFirstResponder) }
    }

    func dismissProfile() {
        guard let surface = profile else { return }
        surface.view.onKeyboard = nil
        surface.panel.orderOut(nil)
        guard profile?.view === surface.view else { return }
        profile = nil
        roamChanged()
        if proactive.active { scheduleWake() }
        if !engine.frame.hasPet { quit() }
    }

    func showInteraction(keyboard: Bool = true) {
        guard book == nil, !dormant, !pet.withdrawn, engine.frame.hasPet else { return }
        beginInput()
        defer { endInput() }
        bubble.close()
        echo.close()
        if let identityCard {
            if !offscreen { identityCard.panel.makeKeyAndOrderFront(nil) }
            return
        }
        if let profile {
            if !offscreen { profile.panel.makeKeyAndOrderFront(nil) }
            return
        }
        proactive.dismiss()
        if desk.enabled {
            guard settleProactive(sync: false) else { return }
            if desk.due(now) { sampleDesk(force: true) }
            guard !dormant, !pet.withdrawn else { render(); return }
        } else { engine.settleIdle() }
        engine.sync(hostFlags)
        if let interaction {
            interaction.view.updateStatus(engine.life, preference: desk.displayPreference)
            if !offscreen { interaction.panel.makeKeyAndOrderFront(nil) }
            return
        }
        cancelGesture()
        if dialogue.talk(keyboard: keyboard) {
            render()
            return
        }
        guard !pet.withdrawn, desk.state?.has(PV_DESK_HIDE) != true else { render(); return }
        engine.send(.openChat)
        let origin = engine.epoch
        let view = InteractionView(name: engine.name, portrait: art.portrait, copy: engine.speech)
        view.updateStatus(engine.life, preference: desk.displayPreference)
        let window = ActionPanel(view: view, title: "本地互动", movable: false)
        interaction = Surface(panel: window, view: view)
        view.onClose = { [weak self, weak view] in
            guard let self, let view, self.interaction?.view === view, self.accepts(origin) else { return }
            self.closeInteraction()
        }
        view.onReply = { [weak self, weak view] category in
            guard let self, let view, self.interaction?.view === view, self.accepts(origin),
                  !self.dormant, let message = self.engine.reply(category, origin: origin) else { return nil }
            self.engine.sync(self.hostFlags)
            self.interaction?.view.updateStatus(self.engine.life, preference: self.desk.displayPreference)
            self.render()
            return message
        }
        window.onDismiss = view.onClose
        window.onResign = view.onClose
        window.onQuit = { [weak self, weak view] in
            guard let self, let view, self.interaction?.view === view, self.accepts(origin) else { return }
            self.quit()
        }
        window.initialFirstResponder = view.choices.first
        render()
        if !offscreen {
            window.makeKeyAndOrderFront(nil)
            window.makeFirstResponder(view.choices.first)
        }
    }

    private func positionInteraction() {
        guard let interaction, let display else { return }
        let size = InteractionView.size(in: display.usable)
        let placement = Desktop.bubble(size: size, pet: panel.frame, in: display.usable)
        let view = interaction.view
        if placement.rect != interaction.panel.frame || placement.above != view.above || placement.tailX != view.tailX {
            interaction.panel.setFrame(placement.rect, display: false)
            view.position(above: placement.above, tailX: placement.tailX)
            interaction.panel.invalidateShadow()
        }
    }

    func closeInteraction() {
        guard let interaction else { return }
        self.interaction = nil
        interaction.panel.onResign = nil
        interaction.panel.orderOut(nil)
        if desk.enabled {
            interaction.view.updateStatus(nil)
            interaction.view.onReply = nil
            interaction.view.onClose = nil
            interaction.view.setAccessibilityHidden(true)
            interaction.panel.contentView = nil
        }
        engine.send(.closeChat)
        render()
    }

    func quit() {
        guard !stopped, askingToQuit == nil else { return }
        if desk.privacyNeedsSave {
            // Flush without EXIT. A cancellation must leave this same
            // session usable, including its effective revocation.
            _ = engine.sync(hostFlags)
            book?.view.sync(desk.state, privacyPending: desk.privacyNeedsSave)
            if desk.privacyNeedsSave && (!offscreen || replayQuit != nil) {
                let prompt = DeskQuitPrompt()
                askingToQuit = prompt
                let confirmed = prompt.confirm(replay: offscreen ? replayQuit : nil)
                askingToQuit = nil
                guard confirmed, !stopped else { return }
            }
        }
        stop()
        if !offscreen { NSApplication.shared.terminate(nil) }
    }

    // MARK: Display changes, sleep and passive idle

    private func observeEnvironment() {
        let system = NotificationCenter.default
        system.addObserver(self, selector: #selector(refreshDisplays),
                           name: NSApplication.didChangeScreenParametersNotification, object: nil)
        system.addObserver(self, selector: #selector(visibilityChanged),
                           name: NSWindow.didChangeOcclusionStateNotification, object: panel)
        system.addObserver(self, selector: #selector(backingChanged),
                           name: NSWindow.didChangeBackingPropertiesNotification, object: panel)
        system.addObserver(self, selector: #selector(interruptInput),
                           name: NSApplication.didResignActiveNotification, object: nil)
        system.addObserver(self, selector: #selector(interruptInput),
                           name: NSWindow.willCloseNotification, object: panel)
        for name in [NSApplication.didHideNotification, NSApplication.didUnhideNotification] {
            system.addObserver(self, selector: #selector(environmentChanged(_:)), name: name, object: nil)
        }
        let workspace = NSWorkspace.shared.notificationCenter
        if engine.persistent {
            for name in [Notification.Name.NSSystemClockDidChange, .NSSystemTimeZoneDidChange] {
                system.addObserver(self, selector: #selector(clockChanged), name: name, object: nil)
            }
            workspace.addObserver(self, selector: #selector(readerChanged),
                                  name: NSWorkspace.accessibilityDisplayOptionsDidChangeNotification, object: nil)
        }
        workspace.addObserver(self, selector: #selector(interruptInput),
                              name: NSWorkspace.didActivateApplicationNotification, object: nil)
        for name in [NSWorkspace.didActivateApplicationNotification, NSWorkspace.didHideApplicationNotification,
                     NSWorkspace.didTerminateApplicationNotification] {
            workspace.addObserver(self, selector: #selector(checkCoverage), name: name, object: nil)
        }
        for name in [NSWorkspace.screensDidSleepNotification, NSWorkspace.willSleepNotification,
                     NSWorkspace.screensDidWakeNotification, NSWorkspace.didWakeNotification,
                     NSWorkspace.sessionDidResignActiveNotification, NSWorkspace.sessionDidBecomeActiveNotification,
                     NSWorkspace.activeSpaceDidChangeNotification] {
            workspace.addObserver(self, selector: #selector(environmentChanged(_:)), name: name, object: nil)
        }
    }

    @objc private func readerChanged() { proactive.updateReading() }
    @objc func interruptInput() {
        desk.reset()
        if desk.enabled && !dormant { render(advancedAt: lastStep) }
        cancelMenus()
        bubble.close()
        echo.close()
        cancelGesture()
    }
    @objc private func clockChanged() { proactive.environmentChanged() }

    @objc private func refreshDisplays() { updateDisplays(offscreen ? desktop : .current()) }

    @objc func backingChanged() {
        if chain.pressing != nil || companion.press != nil { cancelGesture() }
        beginInput(freeze: true)
        defer { endInput() }
        proactive.dismiss()
        if !dormant { invalidateScene(); resetPlay(); sampleDesk(force: true) }
        render(keepClock: true)
        if proactive.active || desk.enabled { scheduleWake() }
    }

    @objc private func visibilityChanged() {
        // Our own orderOut is not a second reason to stay asleep. An externally
        // occluded panel stays ordered so AppKit can tell us when it reappears.
        guard panel.isVisible, !unavailable, display != nil, !fullScreen else { return }
        updateVisibility(canAnimate)
        if canAnimate {
            if desk.enabled && !dormant && !pet.withdrawn { checkCoverage() }
            proactive.environmentChanged()
        }
    }

    func updateVisibility(_ visible: Bool) {
        let obscured = !visible
        guard !stopped, occluded != obscured else { return }
        occluded = obscured
        if visible && !unavailable {
            refreshDisplays()
        } else {
            reconcileVisibility()
        }
    }

    /// Foreground, Space and display changes are independent of the animation
    /// clock. No polling, app identity, input monitoring or screen pixels.
    @objc func checkCoverage() {
        guard !stopped, !unavailable, let display else { return }
        if ledgeEnabled && !dormant && engine.support != 0 &&
            (menuVisit?.offer != nil || roam?.approach != nil) {
            // This notification already needs a screen-wide list. Reuse it
            // once, so an observed change cannot disappear before PICK.
            let start = now
            let result = coverage(desktop.flip(display.frame))
            refreshWindows(using: (start, result))
            if !dormant {
                render(keepClock: true)
                proactive.environmentChanged()
            }
            return
        }
        let covered = isCovered(display, on: desktop)
        if roam?.desktopSafe == false && !dormant && companion.state?.active == true { cancelGesture() }
        if !covered {
            roamChanged()
            if !dormant && desk.enabled { render(keepClock: false, advancedAt: lastStep) }
        }
        guard covered != fullScreen else { proactive.environmentChanged(); return }
        if covered {
            fullScreen = true
            reconcileVisibility()
        } else { refreshDisplays() }
    }

    private func reconcileVisibility() {
        let withdraw = unavailable || display == nil || fullScreen
        changeHost(to: hostFlags)
        if withdraw { panel.orderOut(nil) }
    }

    /// Settle only the interval preceding the *first* interruption. Repeated
    /// notifications and changes between overlapping reasons carry no elapsed
    /// animation time. The next visible frame revalidates bounds and support.
    private func changeHost(to flags: UInt32) {
        guard engine.hostFlags != flags else { return }
        cancelMenus()
        proactive.dismiss()
        if engine.hostFlags == 0 {
            let airborne = engine.frame.sampledFlight
            invalidateScene()
            if engine.frame.next_ms == 0 {
                engine.settleIdle()
            } else if !airborne, !poseFrozen, !trackingMenu, animationDeadline != nil {
                engine.step(Engine.elapsed(from: lastStep, to: now))
            }
            resetPlay()
            chain.reset()
            cancelGesture()
            feedback.stop()
            closeBook()
            dismissIdentity()
            closeInteraction()
        }
        stopClock()
        animationDeadline = nil
        lastStep = now
        lastSnapshot = nil
        trackingUntil = 0
        engine.sync(flags)
    }

    @objc func environmentChanged(_ note: Notification) {
        guard !stopped else { return }
        let previous = hostFlags
        let wasUnavailable = unavailable
        switch note.name {
        case NSWorkspace.screensDidSleepNotification: screensSleeping = true
        case NSWorkspace.screensDidWakeNotification: screensSleeping = false
        case NSWorkspace.willSleepNotification: sleeping = true
        case NSWorkspace.didWakeNotification: sleeping = false
        case NSWorkspace.sessionDidResignActiveNotification: inactiveSession = true
        case NSWorkspace.sessionDidBecomeActiveNotification: inactiveSession = false
        case NSApplication.didHideNotification: appHidden = true
        case NSApplication.didUnhideNotification: appHidden = false
        case NSWorkspace.activeSpaceDidChangeNotification:
            guard !unavailable else { return }
            closeInteraction()
            refreshDisplays()
            return
        default: return
        }
        guard previous != hostFlags || wasUnavailable != unavailable else { return }
        if unavailable { reconcileVisibility() }
        else { refreshDisplays() }
    }
}
