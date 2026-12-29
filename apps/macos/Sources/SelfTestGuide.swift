import AppKit

extension SelfTest {
    /// Send a navigation key only to this test's hidden, nonactivating panel.
    func pageKey(_ key: UInt16, in panel: NSWindow) throws {
        let event = try require(NSEvent.keyEvent(with: .keyDown, location: .zero,
                                                modifierFlags: [.function], timestamp: 0,
                                                windowNumber: panel.windowNumber, context: nil,
                                                characters: "", charactersIgnoringModifiers: "",
                                                isARepeat: false, keyCode: key), "无法构造本地阅读按键")
        try expect(!panel.isVisible && panel.performKeyEquivalent(with: event), "阅读按键没有被本地面板接收")
    }

    func testGuideNavigation() throws {
        let engine = try makeEngine(storage: .memory, uptime: { 0 })
        let card = ProfileCard(mode: .help, name: "", art: art, speech: engine.speech, compact: true, availableWidth: 308)
        let panel = ActionPanel(view: card, title: "手势帮助", movable: false)
        defer { panel.close() }
        let scroll = try require(card.guide, "手势图鉴缺失")
        let page = try require(scroll.documentView, "手势图鉴没有正文")
        let copy = engine.speech.help.replacingOccurrences(of: "\n", with: "")
        let article = try require(page.subviews.compactMap { $0 as? NSTextField }.first {
            $0.stringValue.replacingOccurrences(of: "\n", with: "").contains(copy)
        }, "窄屏帮助丢失了框架说明")
        try expect(scroll.documentVisibleRect.minY == 0 && page.bounds.height > scroll.contentSize.height &&
                   card.subviews.contains(where: { $0 is ReadingMargin }), "首次打开未显示首行或滚动提示")
        try export(card, "bubbles/forms/help-narrow", scale: 1)
        try pageKey(121, in: panel)
        try expect(scroll.documentVisibleRect.minY > 0, "向下翻页没有移动")
        try pageKey(119, in: panel)
        try expect(scroll.documentVisibleRect.maxY >= article.frame.maxY-1 &&
                   article.stringValue.contains("找回桌宠"), "无法读到帮助末段")
        try export(card, "bubbles/forms/help-end", scale: 1)
        try pageKey(115, in: panel)
        try expect(scroll.documentVisibleRect.minY == 0, "未能回到首行")
    }
}
