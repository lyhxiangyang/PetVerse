import AppKit

@MainActor
final class DesktopController: NSObject, PetInput {
    struct Surface<View: NSView> {
        let panel: ActionPanel
        let view: View
    }

    let engine: Engine
    var art: Artwork { engine.art }
    let pet = PetView()
    let panel: PetPanel
    let feedback = Feedback()
    let offscreen: Bool
    private let smoke: SmokeProbe?
    private let readWindows: (CGRect) -> [PvWindow]
    private let coverage: (CGRect) -> WindowSnapshot.Result
    private func readCoverage(_ area: CGRect) -> [PvWindow] { coverage(area).windows }
    private let signals: ProactiveSignals
    let presentProactive: (ProactivePanel) -> Void
    lazy var proactive = ProactiveSession(app: self, signals: signals)

    var busy: Bool {
        dormant || interaction != nil || profile != nil || trackingMenu ||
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
    private var menuAction: (() -> Void)?
    func afterMenu(_ action: @escaping () -> Void) {
        if trackingMenu { menuAction = action } else { action() }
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
         testWindows: ((CGRect) -> [PvWindow])? = nil) {
        self.engine = engine
        gesture = PetGesture(discard: engine.cancel)
        self.smoke = smoke
        panel = PetPanel(view: pet)
        offscreen = testDesktop != nil
        // Presentation is independent of access to live observations. A temporary
        // pack may show a user-requested example with all signal sources inert.
        if offscreen || smoke != nil { presentProactive = testPresenter ?? { _ in } }
        else { presentProactive = { $0.present() } }
        if offscreen || smoke != nil || !engine.persistent {
            signals = testSignals ?? ProactiveSignals()
            readWindows = testWindows ?? { _ in [] }
            coverage = testSnapshot ?? { WindowSnapshot.Result(windows: testCoverage?($0) ?? [], reliable: true) }
        } else {
            signals = .system
            readWindows = { WindowSnapshot.current(in: $0) }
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
        pet.input = self
        pet.offerHint = art.pack.text(PV_TEXT_OFFER_HINT)
        pet.setAccessibilityHelp(art.pack.text(PV_TEXT_HELP))
        pet.setAccessibilityLabel(engine.name)
        if let smoke {
            pet.onDraw = { smoke.draws += 1 }
            panel.ignoresMouseEvents = true
            if smoke.active {
                panel.level = NSWindow.Level(Int(CGWindowLevelForKey(.minimumWindow)) + 1)
                panel.collectionBehavior = [.canJoinAllSpaces, .stationary, .fullScreenAuxiliary, .ignoresCycle]
            }
        }
    }

    func start(recover: Bool = false) {
        if !offscreen {
            if smoke?.active != true { menuBar = installStatusItem() }
            appHidden = NSApp.isHidden
            observeEnvironment()
        }
        updateDisplays(desktop, recover: recover)
        proactive.start()
    }

    func stop() {
        guard !stopped else { return }
        proactive.dismiss()
        stopped = true
        NotificationCenter.default.removeObserver(self)
        NSWorkspace.shared.notificationCenter.removeObserver(self)
        if let menuBar { NSStatusBar.system.removeStatusItem(menuBar) }
        menuBar = nil
        changeHost(to: PV_HOST_EXIT)
        profile?.panel.orderOut(nil)
        profile = nil
        panel.orderOut(nil)
    }

    func updateDisplays(_ replacement: Desktop, recover: Bool = false) {
        guard !stopped else { return }
        proactive.dismiss()
        let previous = display?.id
        let wanted = recover ? nil : previous
        var next = replacement.displays.first { $0.id == wanted } ?? replacement.displays.first
        if !unavailable {
            fullScreen = next.map { replacement.covered($0, windows: readCoverage) } ?? false
            if recover, fullScreen, let free = replacement.displays.dropFirst().first(where: {
                !replacement.covered($0, windows: readCoverage)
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
        if !engine.frame.hasPet && profile == nil { showProfile(.adopt) }
        if engine.frame.hasPet && (recover || (previous != nil && previous != next.id)) {
            engine.send(.recover)
        }
        // A Space or display change can invalidate a support while next_ms is 0.
        lastSnapshot = nil
        if let profile {
            let frame = profile.panel.frame
            if !desktop.displays.contains(where: { $0.usable.contains(frame) }) {
                center(profile.panel, in: next.usable)
            }
        }
        render()
        proactive.environmentChanged()
    }

    /// Render only changed pose/scale/position. Retain the animation timer during drags.
    func render(keepClock: Bool = false, advancedAt: TimeInterval? = nil) {
        guard !dormant, engine.frame.hasPet else { stopClock(); return }
        if windowInterval != nil {
            if lastSnapshot == nil { refreshWindows() }
        } else {
            lastSnapshot = nil
            trackingUntil = 0
        }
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
        let pixels = Int((state.size * panel.backingScaleFactor).rounded())
        guard let sprite = art.sprite(physical: state.physical, pixels: pixels) else {
            stopClock()
            return
        }
        if sprite !== pet.sprite || (state.facing_left != 0) != pet.facingLeft { smoke?.changes += 1 }
        pet.display(sprite: sprite, frame: state)
        // The ears move away from a stationary pointer while looking up.
        // Only real pointer or panel movement can change that initial hit.
        if moved { endHover() }
        if let cursorPoint { updateHand(at: cursorPoint) }
        if !offscreen, !panel.isVisible {
            panel.display()
            panel.orderFrontRegardless()
            // An already hidden Space may produce no initial occlusion edge.
            // Reconcile once after AppKit has applied the order, even if the
            // animation clock never started.
            DispatchQueue.main.async { [weak self] in self?.visibilityChanged() }
        }
        if smoke?.active == true { panel.displayIfNeeded() }
        if interaction != nil { positionInteraction() }
        proactive.checkAnchor()
        if !keepClock || !ticking { startClock(advancedAt: advancedAt) }
    }

    private func stopClock() {
        tick?.invalidate()
        tick = nil
    }

    private var canAnimate: Bool { smoke?.active == true || panel.occlusionState.contains(.visible) }

    // Resolve a tap against the pose that was clicked, even at either end
    // of the invitation. Ledge samples can still interrupt a pending tap.
    private var resolvingHighFive: Bool {
        gesture.pendingTouch?.accepting == true && engine.frame.awaitingHighFive
    }

    // Hold the pressed pose, but keep following its support while the
    // button is down and while an accepted invitation awaits confirmation.
    private var poseFrozen: Bool { (gesture.isDown && !gesture.dragging) || resolvingHighFive }

    private var windowInterval: TimeInterval? {
        if engine.frame.flying { return 0.1 }
        guard engine.support != 0 else { return nil }
        return now < trackingUntil ? 0.1 : 0.25
    }

    private func refreshWindows() {
        guard !dormant, let display else { return }
        let previous = engine.frame.rect
        let footing = engine.support
        engine.windows(readWindows(desktop.flip(display.usable)))
        lastSnapshot = now
        if (gesture.isDown || gesture.deadline != nil) && footing != 0 && engine.support != footing {
            cancelGesture()
        }
        if engine.support != 0 && previous != engine.frame.rect {
            trackingUntil = now + 0.5
            resetPointer()
        }
    }

    // Animation and window geometry keep independent deadlines.
    var nextWake: TimeInterval? {
        guard !dormant, engine.frame.hasPet, !poseFrozen || engine.support != 0 else { return nil }
        var deadline = poseFrozen ? .infinity : (animationDeadline ?? .infinity)
        if let interval = windowInterval, let lastSnapshot {
            deadline = min(deadline, lastSnapshot + interval)
        }
        if let talk = proactive.deadline { deadline = min(deadline, talk) }
        return deadline.isFinite ? max(0.001, deadline - now) : nil
    }

    private func startClock(advancedAt: TimeInterval? = nil) {
        stopClock()
        guard !dormant else { return }
        lastStep = advancedAt ?? now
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
        proactive.schedule(from: engine.stationarySince ?? lastStep)
        guard !offscreen, canAnimate, let interval = nextWake else { return }
        let timer = Timer(timeInterval: interval, target: self, selector: #selector(advance),
                          userInfo: nil, repeats: false)
        timer.tolerance = interval >= 0.2 ? 0.015 : 0.001
        tick = timer
        RunLoop.main.add(timer, forMode: .common)
    }

    @objc private func advance() {
        tick = nil
        guard !dormant else { return }
        guard canAnimate else { updateVisibility(false); return }
        smoke?.advances += 1
        advanceFrame()
    }

    func advanceFrame(allowDelivery: Bool = true) {
        guard nextWake != nil else { return }
        let time = now
        let talkDue = time + 0.0005 >= (proactive.deadline ?? .infinity)
        let prior = engine.frame
        let dt = Engine.elapsed(from: lastStep, to: time)
        // Update airborne obstacles before crossing the ledge. On a support,
        // advance the old pose first so a newly triggered fall starts at t=0.
        let due = windowInterval.map { time + 0.0005 >= (lastSnapshot ?? 0) + $0 } ?? false
        let before = engine.frame.flying
        if due && before { refreshWindows() }
        if engine.frame.next_ms > 0 && !poseFrozen {
            guard engine.step(dt) else { stopClock(); return }
        }
        if talkDue && prior.next_ms == 0 { engine.settleIdle() }
        if due && !before { refreshWindows() }
        if time + 0.0005 >= (animationDeadline ?? .infinity) || engine.frame.poseChanged(since: prior) {
            animationDeadline = nil
        }
        render(advancedAt: time)
        if talkDue && allowDelivery { proactive.service() }
    }

    // The same monotonic axis is used even when reduced motion has stopped
    // the normal animation timer. Never infer elapsed time from wall time.
    @discardableResult
    func settleProactive(sync: Bool = true) -> Bool {
        guard !dormant, !poseFrozen else { return false }
        let time = now
        if engine.stationarySince != nil { engine.settleIdle() }
        else if time > lastStep {
            guard engine.step(Engine.elapsed(from: lastStep, to: time)) else { return false }
        }
        lastStep = time
        if engine.support != 0 { refreshWindows() }
        return !sync || engine.sync(hostFlags)
    }

    private func resetPointer() {
        updateHand(at: nil)
        endHover()
    }

    func trackMenu(_ open: Bool) {
        trackingMenu = open
        if open {
            proactive.dismiss()
            cancelGesture()
            interruptReunion()
        }
        if proactive.active { scheduleWake() }
        if !open, let action = menuAction {
            menuAction = nil
            action()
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
        if let point, !dormant, !trackingMenu, profile == nil, interaction == nil, !gesture.dragging,
           panel.frame.contains(point),
           offscreen || (canAnimate && panel.isVisible && panel.isOnActiveSpace && !NSApp.isHidden) {
            cursorPoint = point
            if pet.containsBody(localPoint(point)) {
                // 非激活窗口也能显示小手。仅在取得光标时确认顶层命中，隔离自测不碰系统指针。
                if handVisible { return }
                if offscreen || NSWindow.windowNumber(at: point, belowWindowWithWindowNumber: 0) == panel.windowNumber {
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
        guard proactive.view == nil, hoverPoint != screenPoint, !gesture.isDown, gesture.deadline == nil,
              interaction == nil, profile == nil, !trackingMenu, !occluded else { return }
        let hit = pet.containsBody(localPoint(screenPoint))
        if hit, hoverPoint != nil {
            hoverPoint = screenPoint
            return
        }
        if !hit && hoverPoint == nil { return }
        // Settle the previous pose at the event time. The first 200 ms do
        // not change the pose, but they can shorten the very next deadline.
        if now > lastStep { advanceFrame(allowDelivery: false) }
        if hit, handVisible, engine.frame.has(PV_FLAG_HOVER_ELIGIBLE),
           pet.containsBody(localPoint(screenPoint)) {
            hoverPoint = screenPoint
            engine.send(.pointerEnter)
        } else {
            endHover()
        }
        render(advancedAt: now)
    }

    func petMouse(_ event: NSEvent, at screenPoint: CGPoint) {
        guard !dormant, engine.frame.hasPet else { return }
        guard desktop.displays.contains(where: { $0.frame.contains(screenPoint) }) else {
            cancelGesture()
            return
        }
        let point = desktop.flip(screenPoint)
        let hadHand = handVisible
        defer {
            // With reduced motion the body still receives hits, but the core
            // has no dwell animation to wake us when the pointer moves away.
            if proactive.active && hadHand != handVisible { scheduleWake() }
        }
        switch event.type {
        case .mouseEntered, .cursorUpdate: updateHand(at: screenPoint)
        case .mouseMoved:
            updateHand(at: screenPoint)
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
            guard !trackingMenu, profile == nil, pet.containsBody(local) else { return }
            // Snapshot the displayed pixels before leaving hover or changing time.
            // Even a press without a single-click ticket may start a drag.
            let touch = pet.touch(at: local, engine: engine)
            proactive.dismiss()
            endHover()
            if gesture.isDown { cancelGesture() }
            singleClick?.invalidate()
            singleClick = nil
            releaseFlash?.invalidate()
            stopClock()
            let result = gesture.down(at: point, origin: desktop.flip(panel.frame).origin, time: event.timestamp,
                                      clickCount: event.clickCount, limits: offscreen ? .synthetic : .system(), touch: touch)
            perform(result, cursor: point)
            guard gesture.isDown else { return }
            pet.pressed = true
            pet.displayIfNeeded()
            if engine.support != 0 { startClock() }
            if !offscreen {
                missedUp = false
                let timer = Timer(timeInterval: 0.12, target: self, selector: #selector(checkCapture),
                                  userInfo: nil, repeats: true)
                captureCheck = timer
                RunLoop.main.add(timer, forMode: .common)
            }
        case .leftMouseDragged:
            perform(gesture.move(to: point, time: event.timestamp), cursor: point)
        case .leftMouseUp:
            guard gesture.isDown else { return }
            captureCheck?.invalidate()
            captureCheck = nil
            // Include a coalesced final movement even if no drag was delivered.
            perform(gesture.move(to: point, time: event.timestamp), cursor: point)
            let result = gesture.up(at: point, time: event.timestamp)
            if result == .none {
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

    private func perform(_ result: PetGesture.Result, cursor: CGPoint) {
        switch result {
        case .none: break
        case .touch(let ticket):
            // An independent new down can also settle a previous single tap.
            if engine.support != 0 { refreshWindows() }
            commit(ticket)
        case .chat: showInteraction()
        case .drag(let origin):
            updateHand(at: nil)
            pet.pressed = false
            feedback.stop()
            if interaction != nil { closeInteraction() }
            let rect = CGRect(origin: origin, size: engine.frame.rect.size)
            if let next = desktop.target(for: rect, cursor: cursor, current: display?.id), next.id != display?.id {
                gesture.crossedDisplay()
                display = next
                engine.bounds(desktop.flip(next.usable))
            }
            let continuing = engine.frame.has(PV_FLAG_HELD)
            engine.drag(to: origin)
            render(keepClock: continuing)
        case .release(let velocity):
            refreshWindows()
            engine.release(velocity: velocity)
            checkCoverage()
            render()
        }
    }

    @objc func cancelGesture() {
        let waiting = handVisible || hoverPoint != nil || gesture.deadline != nil
        defer { if proactive.active && waiting { scheduleWake() } }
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
        } else if resumeClock {
            startClock()
        }
    }

    @objc private func checkCapture() {
        // Check the button only while our own view has an active capture. Two
        // misses avoid racing a pending mouse-up in the run loop.
        let up = NSEvent.pressedMouseButtons & 1 == 0
        if up && missedUp { cancelGesture() }
        missedUp = up
    }

    private func clearPressSoon() {
        guard !offscreen else { pet.pressed = false; return }
        let timer = Timer(timeInterval: 0.07, target: self, selector: #selector(clearPress),
                          userInfo: nil, repeats: false)
        releaseFlash = timer
        RunLoop.main.add(timer, forMode: .common)
    }

    @objc private func clearPress() {
        pet.pressed = false
        releaseFlash = nil
    }

    private func scheduleSingleClick() {
        guard !offscreen, let deadline = gesture.deadline else { return }
        let timer = Timer(timeInterval: max(0.001, deadline - now), target: self,
                          selector: #selector(singleClickDue), userInfo: nil, repeats: false)
        singleClick = timer
        RunLoop.main.add(timer, forMode: .common)
    }

    @objc private func singleClickDue() {
        settleClick(at: now)
        if gesture.deadline != nil { scheduleSingleClick() }
    }

    func settleClick(at time: TimeInterval) {
        singleClick?.invalidate()
        singleClick = nil
        // 窗沿可能刚在上次采样之后消失。即使这次双击期限更短，也要先确认落脚点。
        if let deadline = gesture.deadline, time >= deadline, engine.support != 0 {
            refreshWindows()
            if gesture.deadline == nil { render(); return }
        }
        if case .touch(let ticket) = gesture.settle(at: time) { commit(ticket) }
        else if proactive.active { scheduleWake() }
    }

    private func commit(_ ticket: TouchTicket) {
        let result = engine.commit(ticket)
        render()
        if result == PV_TOUCH_PAT_EFFECT { sparkle(heart: true) }
    }

    func performMenuItem(_ index: UInt32) {
        guard !dormant else { return }
        endHover()
        proactive.dismiss()
        lastPerformance = engine.perform(index) ? index : nil
        render()
    }

    func trigger(_ event: PetEvent) {
        guard !stopped else { return }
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
        let highFive = engine.frame.awaitingHighFive
        engine.send(event)
        render()
        if event == .resume && proactive.active { proactive.environmentChanged() }
        if event == .pat && !highFive && engine.frame.has(PV_FLAG_PAT) { sparkle(heart: true) }
    }

    func activatePet() {
        guard !dormant, !gesture.isDown else { return }
        if engine.frame.awaitingHighFive {
            cancelGesture()
            trigger(.pat)
        } else {
            showInteraction()
        }
    }

    private func sparkle(heart: Bool) {
        guard !offscreen, !dormant, let display else { return }
        let reduced = engine.frame.reduced != 0 || NSWorkspace.shared.accessibilityDisplayShouldReduceMotion
        feedback.play(over: panel.frame, within: display.usable, reduced: reduced, heart: heart)
    }

    // MARK: Explicitly opened windows

    private func center(_ window: NSWindow, in area: CGRect) {
        let frame = window.frame
        window.setFrameOrigin(CGPoint(x: (area.midX - frame.width / 2).rounded(),
                                      y: (area.midY - frame.height / 2).rounded()))
    }

    func showProfile(_ mode: ProfileCard.Mode) {
        guard !dormant else { return }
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
        let view = ProfileCard(mode: mode, name: engine.name, art: art, compact: area.height < 548,
                               availableWidth: floor(area.width - 12))
        let window = ActionPanel(view: view, title: mode == .help ? "手势帮助" : view.confirm.title, movable: true)
        profile = Surface(panel: window, view: view)
        center(window, in: area)
        view.onSave = { [weak self] name in
            guard let self, self.engine.save(name: name, renaming: mode == .rename) else { return false }
            self.dismissProfile()
            self.pet.setAccessibilityLabel(self.engine.name)
            self.render()
            return true
        }
        view.onClose = { [weak self] in self?.dismissProfile() }
        window.onDismiss = view.onClose
        window.onQuit = { [weak self] in self?.quit() }
        window.initialFirstResponder = mode == .help ? view.confirm : view.nameField
        if !offscreen {
            window.makeKeyAndOrderFront(nil)
            window.makeFirstResponder(window.initialFirstResponder)
        }
    }

    private func dismissProfile() {
        profile?.panel.orderOut(nil)
        profile = nil
        if proactive.active { scheduleWake() }
        if !engine.frame.hasPet { quit() }
    }

    func showInteraction() {
        guard !dormant, engine.frame.hasPet else { return }
        if let profile {
            if !offscreen { profile.panel.makeKeyAndOrderFront(nil) }
            return
        }
        proactive.dismiss()
        engine.settleIdle()
        engine.sync(hostFlags)
        if let interaction {
            interaction.view.updateStatus(engine.life)
            if !offscreen { interaction.panel.makeKeyAndOrderFront(nil) }
            return
        }
        cancelGesture()
        engine.send(.openChat)
        let welcome = Dialogue(text: art.pack.text(PV_TEXT_WELCOME), style: art.pack.welcomeStyle)
        let view = InteractionView(name: engine.name, portrait: art.portrait, welcome: welcome)
        view.updateStatus(engine.life)
        let window = ActionPanel(view: view, title: "本地互动", movable: false)
        interaction = Surface(panel: window, view: view)
        view.onClose = { [weak self] in self?.closeInteraction() }
        view.onReply = { [weak self] category in
            guard let self, !self.dormant, let message = self.engine.reply(category) else { return nil }
            self.engine.sync(self.hostFlags)
            self.interaction?.view.updateStatus(self.engine.life)
            self.render()
            self.sparkle(heart: category == .cuddle)
            return message
        }
        window.onDismiss = view.onClose
        window.onResign = view.onClose
        window.onQuit = { [weak self] in self?.quit() }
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
        engine.send(.closeChat)
        render()
    }

    func quit() {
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
        system.addObserver(self, selector: #selector(cancelGesture),
                           name: NSApplication.didResignActiveNotification, object: nil)
        system.addObserver(self, selector: #selector(cancelGesture),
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
        workspace.addObserver(self, selector: #selector(cancelGesture),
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
    @objc private func clockChanged() { proactive.environmentChanged() }

    @objc private func refreshDisplays() { updateDisplays(offscreen ? desktop : .current()) }

    @objc private func backingChanged() {
        proactive.dismiss()
        render(keepClock: true)
        if proactive.active { scheduleWake() }
    }

    @objc private func visibilityChanged() {
        // Our own orderOut is not a second reason to stay asleep. An externally
        // occluded panel stays ordered so AppKit can tell us when it reappears.
        guard panel.isVisible, !unavailable, display != nil, !fullScreen else { return }
        updateVisibility(canAnimate)
        if canAnimate { proactive.environmentChanged() }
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
        let covered = desktop.covered(display, windows: readCoverage)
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
        proactive.dismiss()
        if engine.hostFlags == 0 {
            if engine.frame.next_ms == 0 {
                engine.settleIdle()
            } else if !poseFrozen, animationDeadline != nil {
                engine.step(Engine.elapsed(from: lastStep, to: now))
            }
            cancelGesture()
            feedback.stop()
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
