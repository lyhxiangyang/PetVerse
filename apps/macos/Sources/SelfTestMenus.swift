import AppKit

extension DesktopController {
    /// No direct entry into the operations menu, including in the test host.
    /// Replace only the synchronous system popup with a driver of its real items.
    func withKeyboard(inMenuBar bar: Bool, _ track: (NSMenu) throws -> Void) throws {
        guard offscreen && replayOperations == nil else { throw PetError.test("键盘回放需要独立的离屏宿主") }
        try withMenu(inMenuBar: bar) { menu in
            guard let help = menu.item(withTitle: "手势帮助"), help.isEnabled, help.target === self,
                  let action = help.action, NSApp.sendAction(action, to: self, from: help), profile == nil else {
                throw PetError.test("管理菜单未派发帮助或抢先打开面板")
            }
        }
        guard let help = profile, let button = help.view.keyboard, help.view.mode == .help,
              !help.panel.isVisible, help.panel.firstResponder === help.view.confirm else {
            throw PetError.test("帮助未取得本窗口初始焦点")
        }
        try withoutActuallyEscaping(track) { body in
            var result: Result<Void, Error>?
            replayOperations = { [unowned self] menu in
                result = Result {
                    guard self.profile == nil, !help.panel.isVisible, self.menuVisit?.keyboard == true,
                          self.menuVisit?.root === menu, menu.delegate === self, self.busy else {
                        throw PetError.test("键盘列表与帮助重叠或未跟踪")
                    }
                    try body(menu)
                }
            }
            defer { replayOperations = nil }
            guard button.accessibilityPerformPress(), let result else { throw PetError.test("键盘按钮未开启独立会话") }
            try result.get()
        }
    }
}

extension SelfTest {
    func keyboardItem(_ title: String, on app: DesktopController, bar: Bool = false) throws {
        try app.withKeyboard(inMenuBar: bar) { menu in
            let i = menu.indexOfItem(withTitle: title)
            try expect(i >= 0 && menu.items[i].isEnabled, "键盘操作缺少「\(title)」")
            menu.performActionForItem(at: i)
        }
        try observe(app.engine.frame)
    }

    /// Legacy movement and pose remain callable via the public API only.
    func legacy(_ event: PetEvent, on app: DesktopController) throws {
        app.trigger(event)
        try observe(app.engine.frame)
    }
}
