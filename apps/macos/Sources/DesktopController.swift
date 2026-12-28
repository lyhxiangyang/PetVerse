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
    private var trackingMenu = false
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
    private var inactiveSession = false
    private var occluded = false
    private var stopped = false
    private var dormant: Bool { sleeping || inactiveSession || stopped || display == nil }
    var ticking: Bool { tick?.isValid == true }
    private var now: TimeInterval { engine.uptime() }

    /// The test harness supplies a synthetic desktop and never presents a surface.
    init(engine: Engine, testDesktop: Desktop? = nil, smoke: SmokeProbe? = nil,
         testWindows: ((CGRect) -> [PvWindow])? = nil) {
        self.engine = engine
        gesture = PetGesture(discard: engine.cancel)
        self.smoke = smoke
        panel = PetPanel(view: pet)
        offscreen = testDesktop != nil
        if offscreen || smoke != nil {
            readWindows = testWindows ?? { _ in [] }
        } else {
            readWindows = { WindowSnapshot.current(in: $0) }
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
            observeEnvironment()
        }
        updateDisplays(desktop, recover: recover)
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
        resetPointer()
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
        }
        if smoke?.active == true { panel.displayIfNeeded() }
        if interaction != nil { positionInteraction() }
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
        guard !dormant, !occluded, engine.frame.hasPet, !poseFrozen || engine.support != 0 else { return nil }
        var deadline = poseFrozen ? .infinity : (animationDeadline ?? .infinity)
        if let interval = windowInterval, let lastSnapshot {
            deadline = min(deadline, lastSnapshot + interval)
        }
        return deadline.isFinite ? max(0.001, deadline - now) : nil
    }

    private func startClock(advancedAt: TimeInterval? = nil) {
        stopClock()
        lastStep = advancedAt ?? now
        if advancedAt == nil { animationDeadline = nil }
        if engine.frame.next_ms == 0 || poseFrozen {
            animationDeadline = nil
        } else {
            let next = lastStep + Double(engine.frame.next_ms) / 1000
            animationDeadline = min(animationDeadline ?? .infinity, next)
        }
        guard !offscreen, canAnimate, let interval = nextWake else { return }
        let timer = Timer(timeInterval: interval, target: self, selector: #selector(advance),
                          userInfo: nil, repeats: false)
        timer.tolerance = interval >= 0.2 ? 0.015 : 0.001
        tick = timer
        RunLoop.main.add(timer, forMode: .common)
    }

    @objc private func advance() {
        tick = nil
        guard !dormant, canAnimate else { resetPointer(); return }
        smoke?.advances += 1
        advanceFrame()
    }

    func advanceFrame() {
        guard nextWake != nil else { return }
        let time = now
        let prior = engine.frame
        let dt = max(0, min((time - lastStep) * 1000, Double(UInt32.max)))
        // Update airborne obstacles before crossing the ledge. On a support,
        // advance the old pose first so a newly triggered fall starts at t=0.
        let due = windowInterval.map { time + 0.0005 >= (lastSnapshot ?? 0) + $0 } ?? false
        let before = engine.frame.flying
        if due && before { refreshWindows() }
        if engine.frame.next_ms > 0 && !poseFrozen {
            guard engine.step(UInt32(dt.rounded())) else { stopClock(); return }
        }
        if due && !before { refreshWindows() }
        if time + 0.0005 >= (animationDeadline ?? .infinity) || engine.frame.poseChanged(since: prior) {
            animationDeadline = nil
        }
        render(advancedAt: time)
    }

    private func resetPointer() {
        updateHand(at: nil)
        endHover()
    }

    func trackMenu(_ open: Bool) {
        trackingMenu = open
        if open { cancelGesture() }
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
        guard hoverPoint != screenPoint, !gesture.isDown, gesture.deadline == nil,
              interaction == nil, profile == nil, !trackingMenu, !occluded else { return }
        let hit = pet.containsBody(localPoint(screenPoint))
        if hit, hoverPoint != nil {
            hoverPoint = screenPoint
            return
        }
        if !hit && hoverPoint == nil { return }
        // Settle the previous pose at the event time. The first 200 ms do
        // not change the pose, but they can shorten the very next deadline.
        if now > lastStep { advanceFrame() }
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
        switch event.type {
        case .mouseEntered, .cursorUpdate: updateHand(at: screenPoint)
        case .mouseMoved:
            updateHand(at: screenPoint)
            mouseMoved(to: screenPoint)
        case .mouseExited:
            updateHand(at: nil)
            if hoverPoint != nil {
                if now > lastStep { advanceFrame() }
                endHover()
                render(advancedAt: now)
            }
        case .leftMouseDown:
            let local = localPoint(screenPoint)
            guard !trackingMenu, profile == nil, pet.containsBody(local) else { return }
            // Snapshot the displayed pixels before leaving hover or changing time.
            // Even a press without a single-click ticket may start a drag.
            let touch = pet.touch(at: local, engine: engine)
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
            render()
        }
    }

    @objc func cancelGesture() {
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
    }

    private func commit(_ ticket: TouchTicket) {
        let result = engine.commit(ticket)
        render()
        if result == PV_TOUCH_PAT_EFFECT { sparkle(heart: true) }
    }

    func performMenuItem(_ index: UInt32) {
        endHover()
        lastPerformance = engine.perform(index) ? index : nil
        render()
    }

    func trigger(_ event: PetEvent) {
        endHover()
        if event == .recover {
            closeInteraction()
            updateDisplays(offscreen ? desktop : .current(), recover: true)
            return
        }
        let highFive = engine.frame.awaitingHighFive
        engine.send(event)
        render()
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
        if let profile, profile.view.mode == mode {
            if !offscreen { profile.panel.makeKeyAndOrderFront(nil) }
            return
        }
        guard let area = display?.usable else { return }
        cancelGesture()
        closeInteraction()
        profile?.panel.orderOut(nil)
        let view = ProfileCard(mode: mode, name: engine.name, art: art, compact: area.height < 548)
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
        let view = InteractionView(name: engine.name, portrait: art.portrait, welcome: art.pack.text(PV_TEXT_WELCOME))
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
        system.addObserver(self, selector: #selector(cancelGesture),
                           name: NSApplication.didResignActiveNotification, object: nil)
        system.addObserver(self, selector: #selector(cancelGesture),
                           name: NSWindow.willCloseNotification, object: panel)
        let workspace = NSWorkspace.shared.notificationCenter
        workspace.addObserver(self, selector: #selector(cancelGesture),
                              name: NSWorkspace.didActivateApplicationNotification, object: nil)
        for name in [NSWorkspace.screensDidSleepNotification, NSWorkspace.willSleepNotification,
                     NSWorkspace.screensDidWakeNotification, NSWorkspace.didWakeNotification,
                     NSWorkspace.sessionDidResignActiveNotification, NSWorkspace.sessionDidBecomeActiveNotification,
                     NSWorkspace.activeSpaceDidChangeNotification] {
            workspace.addObserver(self, selector: #selector(environmentChanged(_:)), name: name, object: nil)
        }
    }

    @objc private func refreshDisplays() { updateDisplays(offscreen ? desktop : .current()) }

    @objc private func backingChanged() { render(keepClock: true) }

    @objc private func visibilityChanged() {
        updateVisibility(canAnimate)
    }

    func updateVisibility(_ visible: Bool) {
        occluded = !visible
        if visible {
            startClock()
        } else {
            cancelGesture()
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

    @objc func environmentChanged(_ note: Notification) {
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
