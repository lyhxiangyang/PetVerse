import AppKit

@MainActor
final class DesktopController: NSObject, PetInput {
    struct Surface<View: NSView> {
        let panel: ActionPanel
        let view: View
    }

    let engine: Engine
    let art: Artwork
    let pet = PetView()
    let panel: PetPanel
    let feedback = Feedback()
    let offscreen: Bool
    private let smoke: SmokeProbe?
    private let readWindows: (CGRect) -> [PvWindow]
    private var lastSnapshot: TimeInterval?
    private var trackingUntil: TimeInterval = 0
    private(set) var desktop: Desktop
    private(set) var display: Desktop.Display?
    private(set) var interaction: Surface<InteractionView>?
    private(set) var profile: Surface<ProfileCard>?
    private(set) var gesture = PetGesture()
    private(set) var hoverPoint: CGPoint?
    private var menuBar: NSStatusItem?
    private var tick: Timer?
    private var singleClick: Timer?
    private var captureCheck: Timer?
    private var releaseFlash: Timer?
    private var lastStep: TimeInterval = 0
    private var missedUp = false
    private var sleeping = false
    private var inactiveSession = false
    private var stopped = false
    private var dormant: Bool { sleeping || inactiveSession || stopped || display == nil }
    var ticking: Bool { tick?.isValid == true }
    private var now: TimeInterval { engine.uptime() }

    /// The test harness supplies a synthetic desktop and never presents a surface.
    init(engine: Engine, art: Artwork, testDesktop: Desktop? = nil, smoke: SmokeProbe? = nil,
         testWindows: ((CGRect) -> [PvWindow])? = nil) {
        self.engine = engine
        self.art = art
        self.smoke = smoke
        panel = PetPanel(view: pet)
        offscreen = testDesktop != nil
        if offscreen || smoke != nil {
            readWindows = testWindows ?? { _ in [] }
        } else {
            readWindows = { WindowSnapshot.current(in: $0) }
        }
        desktop = testDesktop ?? .current()
        super.init()
        pet.input = self
        panel.acceptsMouseMovedEvents = true
        pet.setAccessibilityLabel(engine.name)
        if let smoke {
            pet.onDraw = { smoke.draws += 1 }
            if smoke.active {
                panel.level = NSWindow.Level(Int(CGWindowLevelForKey(.minimumWindow)) + 1)
                panel.ignoresMouseEvents = true
                panel.collectionBehavior = [.canJoinAllSpaces, .stationary, .fullScreenAuxiliary, .ignoresCycle]
            }
        }
    }

    func start() {
        if !offscreen {
            if smoke?.active != true { menuBar = installStatusItem() }
            observeEnvironment()
        }
        updateDisplays(desktop)
        if !engine.frame.hasPet { showProfile(.adopt) }
    }

    func stop() {
        guard !stopped else { return }
        stopped = true
        NotificationCenter.default.removeObserver(self)
        NSWorkspace.shared.notificationCenter.removeObserver(self)
        if let menuBar { NSStatusBar.system.removeStatusItem(menuBar) }
        menuBar = nil
        cancelGesture()
        stopClock()
        feedback.stop()
        closeInteraction()
        profile?.panel.orderOut(nil)
        profile = nil
        panel.orderOut(nil)
    }

    func updateDisplays(_ replacement: Desktop, recover: Bool = false) {
        let previous = display?.id
        let wanted = recover ? nil : previous
        let next = replacement.displays.first { $0.id == wanted } ?? replacement.displays.first
        if gesture.isDown || gesture.deadline != nil { cancelGesture() }
        desktop = replacement
        display = next
        guard let next, !dormant else {
            suspend()
            return
        }
        engine.bounds(desktop.flip(next.usable))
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
    }

    /// Render only changed pose/scale/position. Retain the animation timer during drags.
    func render(keepClock: Bool = false) {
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
        if target.size != panel.frame.size {
            panel.setFrame(target, display: false)
        } else if target.origin != panel.frame.origin {
            panel.setFrameOrigin(target.origin)
        }
        let pixels = Int((state.size * panel.backingScaleFactor).rounded())
        let tile = Artwork.tile(for: state)
        if let sprite = art.sprite(tile: tile, pixels: pixels) {
            if sprite !== pet.sprite || (state.facing_left != 0) != pet.facingLeft { smoke?.changes += 1 }
            pet.display(sprite: sprite, left: state.facing_left != 0)
        }
        // A moving panel or a new silhouette can leave the pointer without
        // receiving a mouseExited. Never initiate a hover from a render.
        if let hoverPoint {
            let point = offscreen ? panel.convertPoint(fromScreen: hoverPoint) : panel.mouseLocationOutsideOfEventStream
            if !pet.containsBody(pet.convert(point, from: nil)) { endHover() }
        }
        if !offscreen, !panel.isVisible {
            panel.display()
            panel.orderFrontRegardless()
        }
        if smoke?.active == true { panel.displayIfNeeded() }
        if interaction != nil { positionInteraction() }
        if !keepClock || !ticking { startClock() }
    }

    private func stopClock() {
        tick?.invalidate()
        tick = nil
    }

    private var canAnimate: Bool { smoke?.active == true || panel.occlusionState.contains(.visible) }

    // Share one wakeup with animation. Flat ground adds no timer. While riding
    // a window, briefly sample faster after it actually moved under the pet.
    private var windowInterval: TimeInterval? {
        if engine.frame.flying { return 0.1 }
        guard engine.support != 0 else { return nil }
        return now < trackingUntil ? 0.1 : 0.25
    }

    private func refreshWindows() {
        guard !dormant, let display else { return }
        let previous = engine.frame.rect
        engine.windows(readWindows(desktop.flip(display.usable)))
        lastSnapshot = now
        if engine.support != 0 && previous != engine.frame.rect { trackingUntil = now + 0.5 }
    }

    var nextWake: TimeInterval? {
        guard !dormant, engine.frame.hasPet, !gesture.isDown || gesture.dragging else { return nil }
        let animation = engine.frame.next_ms == 0 ? nil : Double(engine.frame.next_ms) / 1000
        guard let interval = windowInterval, let lastSnapshot else { return animation }
        let remaining = max(0.001, lastSnapshot + interval - now)
        return min(animation ?? remaining, remaining)
    }

    private func startClock() {
        stopClock()
        lastStep = now
        guard !offscreen, canAnimate, let interval = nextWake else { return }
        let timer = Timer(timeInterval: interval, target: self, selector: #selector(advance),
                          userInfo: nil, repeats: false)
        timer.tolerance = interval >= 0.2 ? 0.015 : 0.001
        tick = timer
        RunLoop.main.add(timer, forMode: .common)
    }

    @objc private func advance() {
        tick = nil
        guard !dormant, canAnimate else { return }
        smoke?.advances += 1
        advanceFrame()
    }

    func advanceFrame() {
        guard nextWake != nil else { return }
        let dt = max(0, min((now - lastStep) * 1000, Double(UInt32.max)))
        // Update airborne obstacles before crossing the ledge. On a support,
        // advance the old pose first so a newly triggered fall starts at t=0.
        let due = windowInterval.map { now + 0.0005 >= (lastSnapshot ?? 0) + $0 } ?? false
        let airborne = engine.frame.flying
        if due && airborne { refreshWindows() }
        if engine.frame.next_ms > 0 { engine.step(UInt32(dt.rounded())) }
        if due && !airborne { refreshWindows() }
        render()
    }

    // MARK: Gestures

    private func endHover() {
        guard hoverPoint != nil else { return }
        hoverPoint = nil
        engine.send(.pointerLeave)
    }

    private func mouseMoved(to screenPoint: CGPoint) {
        let local = pet.convert(panel.convertPoint(fromScreen: screenPoint), from: nil)
        guard !gesture.isDown, gesture.deadline == nil, interaction == nil, profile == nil,
              engine.frame.paused == 0, engine.frame.reduced == 0, pet.containsBody(local) else {
            endHover()
            return
        }
        let entering = hoverPoint == nil
        hoverPoint = screenPoint
        guard entering else { return }
        let previous = engine.frame.action
        engine.send(.pointerEnter)
        if engine.frame.action != previous { render() }
    }

    func petMouse(_ event: NSEvent, at screenPoint: CGPoint) {
        guard !dormant, engine.frame.hasPet else { return }
        let point = desktop.flip(screenPoint)
        switch event.type {
        case .mouseMoved: mouseMoved(to: screenPoint)
        case .mouseExited: endHover()
        case .leftMouseDown:
            endHover()
            if gesture.isDown { cancelGesture() }
            singleClick?.invalidate()
            singleClick = nil
            releaseFlash?.invalidate()
            stopClock()
            let result = gesture.down(at: point, origin: desktop.flip(panel.frame).origin, time: event.timestamp,
                                      clickCount: event.clickCount, limits: .system())
            perform(result, cursor: point)
            pet.pressed = true
            pet.displayIfNeeded()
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
        case .pat: trigger(.pat)
        case .chat: showInteraction()
        case .drag(let origin):
            pet.pressed = false
            feedback.stop()
            if interaction != nil { closeInteraction() }
            let rect = CGRect(origin: origin, size: engine.frame.rect.size)
            if let next = desktop.target(for: rect, cursor: cursor, current: display?.id), next.id != display?.id {
                display = next
                engine.bounds(desktop.flip(next.usable))
            }
            let continuing = engine.frame.action == 5
            engine.drag(to: origin)
            render(keepClock: continuing)
        case .release(let velocity):
            refreshWindows()
            engine.release(velocity: velocity)
            render()
        }
    }

    func cancelGesture() {
        endHover()
        captureCheck?.invalidate()
        captureCheck = nil
        releaseFlash?.invalidate()
        releaseFlash = nil
        singleClick?.invalidate()
        singleClick = nil
        pet.pressed = false
        let wasDown = gesture.isDown
        if gesture.cancel() {
            refreshWindows()
            engine.cancelDrag()
            render()
        } else if wasDown {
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
        if gesture.settle(at: time) == .pat { trigger(.pat) }
    }

    func trigger(_ event: PetEvent) {
        endHover()
        if event == .recover {
            closeInteraction()
            updateDisplays(offscreen ? desktop : .current(), recover: true)
            return
        }
        engine.send(event)
        render()
        if event == .pat { sparkle(heart: true) }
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
        if let profile, profile.view.mode == mode {
            if !offscreen { profile.panel.makeKeyAndOrderFront(nil) }
            return
        }
        guard let area = display?.usable else { return }
        cancelGesture()
        closeInteraction()
        profile?.panel.orderOut(nil)
        let view = ProfileCard(mode: mode, name: engine.name, portrait: art.portrait, compact: area.height < 548)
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
        if !engine.frame.hasPet { quit() }
    }

    func showInteraction() {
        guard !dormant, engine.frame.hasPet else { return }
        if let profile {
            if !offscreen { profile.panel.makeKeyAndOrderFront(nil) }
            return
        }
        if let interaction {
            if !offscreen { interaction.panel.makeKeyAndOrderFront(nil) }
            return
        }
        cancelGesture()
        engine.send(.openChat)
        let view = InteractionView(name: engine.name, portrait: art.portrait)
        let window = ActionPanel(view: view, title: "本地互动", movable: false)
        interaction = Surface(panel: window, view: view)
        view.onClose = { [weak self] in self?.closeInteraction() }
        view.onReply = { [weak self] category in
            guard let self else { return "" }
            let message = self.engine.reply(category)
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
        let placement = Desktop.bubble(size: InteractionView.panelSize, pet: panel.frame, in: display.usable)
        if placement.rect != interaction.panel.frame {
            interaction.view.position(above: placement.above, tailX: placement.tailX)
            interaction.panel.setFrame(placement.rect, display: false)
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
        let workspace = NSWorkspace.shared.notificationCenter
        for name in [NSWorkspace.screensDidSleepNotification, NSWorkspace.willSleepNotification,
                     NSWorkspace.screensDidWakeNotification, NSWorkspace.didWakeNotification,
                     NSWorkspace.sessionDidResignActiveNotification, NSWorkspace.sessionDidBecomeActiveNotification,
                     NSWorkspace.activeSpaceDidChangeNotification] {
            workspace.addObserver(self, selector: #selector(environmentChanged(_:)), name: name, object: nil)
        }
    }

    @objc private func refreshDisplays() { updateDisplays(.current()) }

    @objc private func backingChanged() { render(keepClock: true) }

    @objc private func visibilityChanged() {
        if canAnimate {
            startClock()
        } else {
            endHover()
            stopClock()
            feedback.stop()
        }
    }

    private func suspend() {
        cancelGesture()
        feedback.stop()
        stopClock()
        closeInteraction()
        panel.orderOut(nil)
    }

    @objc private func environmentChanged(_ note: Notification) {
        switch note.name {
        case NSWorkspace.screensDidSleepNotification, NSWorkspace.willSleepNotification: sleeping = true
        case NSWorkspace.screensDidWakeNotification, NSWorkspace.didWakeNotification: sleeping = false
        case NSWorkspace.sessionDidResignActiveNotification: inactiveSession = true
        case NSWorkspace.sessionDidBecomeActiveNotification: inactiveSession = false
        default: closeInteraction()
        }
        if sleeping || inactiveSession {
            suspend()
        } else {
            // Reset the monotonic clock rather than replaying sleep or a space change.
            refreshDisplays()
        }
    }
}
