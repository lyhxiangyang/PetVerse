import AppKit

extension SelfTest {
    func testWindowFilter() throws {
        let area = CGRect(x: -1200, y: -990, width: 1200, height: 960)
        let rect = CGRect(x: -1300, y: -700, width: 900, height: 620)
        let owner = getpid() + 1
        func row(_ id: Int, pid: pid_t = owner, layer: Int = 0, visible: Bool = true,
                 alpha: Double = 1, frame: CGRect = rect) -> NSDictionary {
            [kCGWindowOwnerPID: pid, kCGWindowNumber: id, kCGWindowLayer: layer,
             kCGWindowIsOnscreen: visible, kCGWindowAlpha: alpha,
             kCGWindowBounds: frame.dictionaryRepresentation]
        }
        let rows = [row(0), row(1, pid: getpid()), row(2, layer: -1), row(3, layer: 3),
                    row(4, visible: false), row(5, alpha: 0), row(6, pid: owner + 1),
                    row(7, frame: rect.offsetBy(dx: 1500, dy: 0)), row(9), row(8)]
        let selected = WindowSnapshot.select(rows, in: area) { $0 == owner }
        try expect(selected.map(\.id) == [9, 8], "窗口过滤或层叠顺序错误")
        try expect(selected[0].left == rect.minX && selected[0].right == rect.maxX &&
                   selected[0].top == rect.minY && selected[0].bottom == rect.maxY,
                   "跨屏窗口被裁剪、重复翻转或缩放")
        let owned = WindowSnapshot.select(rows, in: area, fixtures: [1, 9]) { _ in true }
        try expect(owned.map(\.id) == [1], "自测夹具混入其他应用的窗口")
        let full = WindowSnapshot.select((1...270).map { row($0) }, in: area) { _ in true }
        try expect(full.count == 256 && full.last?.id == 256, "窗口采样未保留最前面的 256 项")
    }
}
