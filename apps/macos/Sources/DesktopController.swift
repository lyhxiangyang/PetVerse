import AppKit

@MainActor
final class DesktopController: NSObject, PetInput {
    struct Surface<View: NSView> {
        let panel: ActionPanel
        let view: View
    }

    struct PointerInput {
        let buttonDown: () -> Bool
        let location: () -> CGPoint?
    }

    let engine: Engine
    let art: Artwork
    let pet = PetView()
    let panel: PetPanel
    let feedback = Feedback()
    let offscreen: Bool
    private let smoke: SmokeProbe?
    private let readWindows: (CGRect) -> [PvWindow]
    private let pointerInput: PointerInput?
    // Anchor the next observation to the last read, even across a change
    // of pace. Moving the panel or drawing a faster frame must not defer it.
    private var pointerAnchor: TimeInterval?
    private var pointerDeadline: TimeInterval? {
        guard let pointerAnchor else { return nil }
        let delay = engine.pointerDelay
        return delay == 0 ? nil : pointerAnchor + Double(delay) / 1000
    }
    private var sentPoint = false
    private var trackingMenu = false
    private var animationDeadline: TimeInterval?
    private var lastSnapshot: TimeInterval?
    private var trackingUntil: TimeInterval = 0
    private(set) var desktop: Desktop
    private(set) var display: Desktop.Display?
    private(set) var interaction: Surface<InteractionView>?
    private(set) var profile: Surface<ProfileCard>?
    private(set) var gesture = PetGesture()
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
    init(engine: Engine, art: Artwork, testDesktop: Desktop? = nil, smoke: SmokeProbe? = nil,
         testPointer: PointerInput? = nil,
         testWindows: ((CGRect) -> [PvWindow])? = nil) {
        self.engine = engine
        self.art = art
        self.smoke = smoke
        panel = PetPanel(view: pet)
        offscreen = testDesktop != nil
        if offscreen || smoke != nil {
            readWindows = testWindows ?? { _ in [] }
            // Only the isolated run-loop probe supplies both a smoke panel and
            // synthetic observations. Neither smoke mode has a system source.
            pointerInput = testPointer
        } else {
            readWindows = { WindowSnapshot.current(in: $0) }
            pointerInput = PointerInput(buttonDown: { NSEvent.pressedMouseButtons != 0 },
                                        location: { NSEvent.mouseLocation })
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
        if let tile = Artwork.tile(for: state), let sprite = art.sprite(tile: tile, pixels: pixels) {
            if sprite !== pet.sprite || (state.facing_left != 0) != pet.facingLeft { smoke?.changes += 1 }
            pet.display(sprite: sprite, tile: UInt32(tile), left: state.facing_left != 0)
        }
        // The ears move away from a stationary pointer while looking up.
        // Only real pointer or panel movement can change that initial hit.
        if moved { endHover() }
        if let cursorPoint { updateHand(at: cursorPoint) }
        pet.awaitingHighFive = state.awaitingHighFive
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
    private var resolvingHighFive: Bool { gesture.pendingTouch == .pat && engine.frame.awaitingHighFive }

    // A leap can leave a support before switching to fall/glide. Keep the
    // same snapshot clock from the wind-up through the first unsupported frame.
    private var checkBeforeStep: Bool { engine.frame.flying || engine.frame.action == 20 }

    private var windowInterval: TimeInterval? {
        if checkBeforeStep { return 0.1 }
        guard engine.support != 0 else { return nil }
        return now < trackingUntil ? 0.1 : 0.25
    }

    private func refreshWindows() {
        guard !dormant, let display else { return }
        let previous = engine.frame.rect
        let footing = engine.support
        engine.windows(readWindows(desktop.flip(display.usable)))
        lastSnapshot = now
        if gesture.deadline != nil && footing != 0 && engine.support != footing { cancelGesture() }
        if engine.support != 0 && previous != engine.frame.rect {
            trackingUntil = now + 0.5
            resetPointer()
        }
    }

    // All three deadlines are independent. A nearby pointer must not restart
    // a slow animation or defer a support check, and vice versa.
    var nextWake: TimeInterval? {
        guard !dormant, !occluded, engine.frame.hasPet, !gesture.isDown || gesture.dragging else { return nil }
        var deadline = min(animationDeadline ?? .infinity, pointerDeadline ?? .infinity)
        if let interval = windowInterval, let lastSnapshot {
            deadline = min(deadline, lastSnapshot + interval)
        }
        return deadline.isFinite ? max(0.001, deadline - now) : nil
    }

    private func startClock(advancedAt: TimeInterval? = nil) {
        stopClock()
        lastStep = advancedAt ?? now
        if advancedAt == nil { animationDeadline = nil }
        if engine.frame.next_ms == 0 || resolvingHighFive {
            animationDeadline = nil
        } else {
            let next = lastStep + Double(engine.frame.next_ms) / 1000
            animationDeadline = min(animationDeadline ?? .infinity, next)
        }
        schedulePointer(at: lastStep)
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
        // A button can go down between observations, even during the last
        // wind-up frame. Cancel before charging the elapsed time to that leap.
        if sentPoint && !pointerAllowed { clearCandidate() }
        let dt = max(0, min((time - lastStep) * 1000, Double(UInt32.max)))
        // Update airborne obstacles before crossing the ledge. On a support,
        // advance the old pose first so a newly triggered fall starts at t=0.
        let due = windowInterval.map { time + 0.0005 >= (lastSnapshot ?? 0) + $0 } ?? false
        let pointerDue = time + 0.0005 >= (pointerDeadline ?? .infinity)
        let before = checkBeforeStep
        if due && before { refreshWindows() }
        if (engine.frame.next_ms > 0 && !resolvingHighFive) || pointerDue {
            guard engine.step(UInt32(dt.rounded())) else { stopClock(); return }
        }
        if due && !before { refreshWindows() }
        if time + 0.0005 >= (pointerDeadline ?? .infinity) { samplePointer() }
        if time + 0.0005 >= (animationDeadline ?? .infinity) || engine.frame.poseChanged(since: prior) {
            animationDeadline = nil
        }
        render(advancedAt: time)
    }

    // MARK: Nearby movement

    private var pointerAllowed: Bool {
        guard let pointerInput, !dormant, !occluded, !trackingMenu, profile == nil, interaction == nil,
              hoverPoint == nil, !gesture.isDown, gesture.deadline == nil,
              engine.pointerDelay != 0 else { return false }
        // The pet never needs to activate its application. Visibility in the
        // current Space matters, as do buttons held outside the pet panel.
        guard offscreen || smoke?.active == true || (canAnimate && panel.isVisible && panel.isOnActiveSpace &&
                            !NSApp.isHidden && NSApp.modalWindow == nil) else { return false }
        return !pointerInput.buttonDown()
    }

    private func schedulePointer(at time: TimeInterval) {
        guard pointerAllowed else { clearCandidate(); return }
        if pointerAnchor == nil { pointerAnchor = time }
    }

    private func samplePointer() {
        pointerAnchor = nil
        guard pointerAllowed, let display, let point = pointerInput?.location(),
              display.usable.contains(point) else { clearCandidate(); return }
        let current = desktop.flip(point)
        let rect = engine.frame.rect
        // Inside the sprite frame the local view owns hover/click semantics.
        // Sampling a clear corner must not turn it into a chase target.
        guard !rect.contains(current), !panel.frame.contains(point) else { clearCandidate(); return }
        let body = rect.width * 5 / 6
        guard hypot(current.x - rect.midX, current.y - rect.midY) <= 4 * body else {
            // 只报告已离远，不传递远处的实际坐标。
            engine.pointer(.far)
            sentPoint = false
            return
        }
        engine.pointer(.nearby(current))
        sentPoint = engine.pointerDelay != 0
    }

    private func clearCandidate() {
        pointerAnchor = nil
        if sentPoint { engine.pointer(.unavailable); sentPoint = false }
    }

    private func resetPointer() {
        updateHand(at: nil)
        clearCandidate()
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
        guard hoverPoint != screenPoint else { return }
        let local = localPoint(screenPoint)
        if pet.bounds.contains(local) { clearCandidate() }
        guard !gesture.isDown, gesture.deadline == nil, interaction == nil, profile == nil,
              !trackingMenu, ![2, 18, 20].contains(engine.frame.action),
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
            if hoverPoint != screenPoint { endHover() }
        case .leftMouseDown:
            guard !trackingMenu, profile == nil, let touch = pet.touch(at: localPoint(screenPoint)) else { return }
            // 过早点击不能在等待双击时变成击掌，飞行和贴边时按下也不能等落地再摸。
            let frame = engine.frame
            let ignoreTap = frame.flying || (12...14).contains(frame.action) ||
                (frame.action == 21 && !frame.awaitingHighFive)
            clearCandidate()
            endHover()
            if gesture.isDown { cancelGesture() }
            singleClick?.invalidate()
            singleClick = nil
            releaseFlash?.invalidate()
            stopClock()
            let result = gesture.down(at: point, origin: desktop.flip(panel.frame).origin, time: event.timestamp,
                                      clickCount: event.clickCount, limits: .system(), touch: ignoreTap ? nil : touch)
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
        case .touch(let event): trigger(event)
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
            let continuing = engine.frame.action == 5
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
        if case .touch(let event) = gesture.settle(at: time) { trigger(event) }
    }

    func trigger(_ event: PetEvent) {
        clearCandidate()
        endHover()
        if event == .recover {
            closeInteraction()
            updateDisplays(offscreen ? desktop : .current(), recover: true)
            return
        }
        let highFive = engine.frame.awaitingHighFive
        engine.send(event)
        render()
        if event == .pat && !highFive && engine.frame.action == 4 { sparkle(heart: true) }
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
