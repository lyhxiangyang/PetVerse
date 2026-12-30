import AppKit

extension SelfTest {
    /// A left-facing, untrusted PREVIEW pack. Both named parts share one
    /// finite reaction. Only the first paw's *closed* right edge wins at
    /// the marker. The other paw can also finish it.
    func testChainPacks(in temp: URL) throws {
        typealias Object = [String: Any]
        let source = try require(Bundle.main.resourceURL, "缺少星月资源").appendingPathComponent("starmoon")
        let directory = temp.appendingPathComponent("synthetic-chain")
        try FileManager.default.copyItem(at: source, to: directory)
        let file = directory.appendingPathComponent("manifest.json")
        let old = try require(JSONSerialization.jsonObject(with: Data(contentsOf: file)) as? Object, "清单不可读")
        let at: [Double] = [95.0/256, 223.0/256]
        let zones: [Object] = [
            ["part": "fin", "rect": [0.16,0.50,0.32,0.67]],
            ["part": "foot", "rect": [0.25,0.78,at[0],0.98], "closed": [true,true,true,false]],
            ["part": "foot", "rect": [0.59,0.78,0.72,0.98]],
            ["part": "nose", "rect": [0.4,0.32,0.62,0.54]]
        ]
        let actions: [Object] = [
            ["id":"perch", "frames":[94,95], "fps":4, "loop":true, "zones":"body", "reduced":99],
            ["id":"tap", "frames":[4,5,6,7], "fps":10],
            ["id":"closer", "frames":[112,253,94], "ms":[160,650,110], "reduced":253],
            ["id":"again", "frames":[148,254,94], "ms":[120,520,100], "reduced":254]
        ]
        let events: Object = [
            "pose.base": "perch", "touch.part.fin": ["reaction":"hello"], "touch.part.foot": ["reaction":"hello"],
            "touch.part.nose": "tap", "chain.pair": "closer", "chain.repeat": "again", "hover.greet": "tap"
        ]
        let rules: [Object] = [
            ["from":"fin", "to":"foot", "mark":"ring", "at":at],
            ["from":"foot", "to":"foot", "mark":"star", "at":at]
        ]
        let pack: Object = [
            "schema":7, "packId":"651abe04-9731-4871-846e-3acf63701b7a", "version":"1.0.0",
            "displayName":"合成", "defaultName":"合成", "cell":256, "columns":16, "rows":16,
            "baseline":250, "facing":"left", "hit":"alpha", "sha256":old["sha256"] as Any,
            "actions":actions, "zones":["body":zones], "events":events, "chains":rules,
            "reactions":["hello":["clip":"tap", "fx":"heart"]]
        ]
        func load(_ manifest: Object) throws -> SelfTest {
            try JSONSerialization.data(withJSONObject: manifest).write(to: file, options: .atomic)
            return SelfTest(art: try Artwork(directory: directory), output: output)
        }
        func invalid(_ label: String, _ change: (inout Object) -> Void) throws {
            var copy = pack
            change(&copy)
            do {
                _ = try load(copy)
                throw PetError.test("接龙坏包未拒绝 \(label)")
            } catch PetError.pack {}
        }
        let suite = try load(pack)
        let foot = CGPoint(x: 95, y: 223), fin = CGPoint(x: 65, y: 156), other = CGPoint(x: 162.5, y: 221.5)
        for size in [96,104] {
            for left in [false,true] {
                let run = try ChainRun(suite, role: .starmoon, size: size, left: left, nativeLeft: true)
                defer { run.app.stop() }
                try run.check(run.engine.preview && !run.engine.speech.help.contains("翅膀") &&
                              !run.engine.speech.help.contains("雨靴"), "外包错误套用内置玩法")
                for (start, mark, target, event) in [(fin, PV_CHAIN_MARK_RING, foot, PV_EVT_CHAIN_PAIR),
                                                     (fin, PV_CHAIN_MARK_RING, other, PV_EVT_CHAIN_PAIR),
                                                     (other, PV_CHAIN_MARK_STAR, foot, PV_EVT_CHAIN_REPEAT)] {
                    run.app.trigger(.sit)
                    let mood = run.frame.mood
                    try run.confirm(run.press(start))
                    try run.check(run.frame.action == 2 && run.app.feedback.view.affectionate, "命名反应没有保留触摸特效")
                    try run.advance(400)
                    try run.check(run.state?.mark == mark && run.state?.event == event && run.app.chain.visible &&
                                  run.state?.u == (left ? 1-at[0] : at[0]), "共享动作推错部位或二次翻转")
                    _ = try suite.chainImage(run.app, at: run.point(foot))
                    try run.confirm(run.press(target))
                    try run.check(run.frame.event == event && run.app.feedback.view.affectionate &&
                                  run.frame.mood <= mood+5, "闭边界或同名二区失效、重复结算")
                }
                run.app.trigger(.sit)
                try run.confirm(run.press(CGPoint(x: 129, y: 112)))
                try run.advance(400)
                try run.check(!run.app.chain.visible && run.state?.phase == 0, "共用动作的非发起部位触发接龙")
                try run.privacy()
            }
        }
        includeAssertions(from: suite)
        var repeatOnly = pack, repeatEvents = events
        repeatEvents.removeValue(forKey: "chain.pair")
        repeatOnly["events"] = repeatEvents
        repeatOnly["chains"] = [rules[1]]
        do {
            let single = try load(repeatOnly)
            let run = try ChainRun(single, role: .starmoon, size: 96, left: false, nativeLeft: true)
            defer { run.app.stop() }
            try run.confirm(run.press(fin))
            try run.advance(400)
            try run.check(!run.app.chain.visible, "只有 repeat 却亮起 pair")
            try run.confirm(run.press(foot))
            try run.advance(400)
            try run.confirm(run.press(other))
            try run.check(run.frame.event == PV_EVT_CHAIN_REPEAT, "只有 repeat 时未接上")
            includeAssertions(from: single)
        }
        for schema in [6,7] {
            var bare = repeatOnly
            bare.removeValue(forKey: "chains")
            bare["schema"] = schema
            bare["events"] = repeatEvents.filter { $0.key != "chain.repeat" }
            let old = try load(bare)
            let run = try ChainRun(old, role: .starmoon, size: 96, left: false, nativeLeft: true)
            defer { run.app.stop() }
            try run.check(old.art.pack.info.schema == schema && old.art.pack.chainArt == nil &&
                          run.engine.chain(PV_CHAIN_ENABLE)?.phase == 0, "不含规则的兼容包未按实际版本加载")
            run.app.trigger(.pause)
            try run.confirm(run.press(foot))
            try run.advance(400)
            try run.check(!run.app.chain.visible && run.app.nextWake == nil && run.frame.next_ms == 0 &&
                          run.app.chain.panel == nil, "无规则包创建了提示层或额外唤醒")
            includeAssertions(from: old)
        }

        try invalid("旧版声明新事件") { $0["schema"] = 6 }
        try invalid("无对应规则") { $0["chains"] = [rules[0]] }
        try invalid("首选区遮挡") { copy in
            var changed = zones
            changed.insert(["part":"fin", "rect":[0.3,0.8,0.4,0.9]], at: 0)
            copy["zones"] = ["body":changed]
        }
        try invalid("右边界开") { copy in
            var changed = zones
            changed[1].removeValue(forKey: "closed")
            copy["zones"] = ["body":changed]
        }
        for p in [[0.03,0.03], [0.11,0.11]] {
            try invalid("越界或透明主体") { copy in
                var changed = zones, anchors = rules
                changed[1]["rect"] = [0,0,0.15,0.15]
                for i in anchors.indices { anchors[i]["at"] = p }
                copy["zones"] = ["body":changed]
                copy["chains"] = anchors
            }
        }
        for field in ["frames","reduced"] {
            try invalid("局部透明 \(field)") { copy in
                var changed = actions
                if field == "frames" { changed[0][field] = [94,71] } else { changed[0][field] = 71 }
                copy["actions"] = changed
            }
        }
    }
}
