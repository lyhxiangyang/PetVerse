# PetVerse 0.13.0 构建 15 双端原生自测证据

在项目根目录使用项目指定版本的 Node。所有回放只使用隐藏的测试面板、自有窗口的离屏实绘、合成输入与临时档案。禁止截取桌面。报告和图像不得包含个人档案、领养实例编号、路径或原始输入。

- `npm run test:tools` 运行 Node 工具测试，`python3 -B -m unittest discover -s tools/tests -v` 验证双包六件、许可与里程碑防护。均使用独立临时目录或模拟调用，不启动应用。
- macOS 的 `python3 -B -m unittest -v apps/macos/preview_test.py` 仅模拟候选、签名、进程和受管记录。覆盖受管 0.12.0（14）与备份 0.11.0（13）的升级、交换失败恢复和重试，保留构建 1–13 的回归，不启动旧程序。验证旧库、新库的合成文件和修改时间均未变化。预览自检另调用仓库的 `tools/check-preview-images.mjs`，需要项目指定的 Node。验图失败、工具缺失或超时均须中止。
- `node tools/test-star-extension.mjs <PetVerse 可执行文件>` 使用本次构建的测试程序，每次只调用 `--self-test-pack DIR OUT`。原生测试脚本已接入此项。
- `node tools/check-native-report.mjs` 只读本次平台回放。先核对 `dist/pack-test/a` 与 `dist/pack-test/b`，再核对 macOS 的 `dist/mac-selftest/results.json` 或 Windows 唯一的 `dist/windows-test/*/report.json`。Windows 同目录的 `results.json` 必须与 `report.json` 逐字节相同，根目录仍为 33 张 PNG。上述合成测试不能代替原生回放。

## 乘窗、接放、摇摆与学节奏

主报告顶层 `play` 只允许以下 15 个字段。每个布尔真值须有原生回放断言。数字和字符串不能代替布尔值。数组长度、顺序和元素类型均须匹配。外部包的 `--self-test-pack` 专项报告仍按各自菜单、点区、减弱与权限契约核对。

| 字段 | 要求 |
| --- | --- |
| `api`、`events` | Echo API 1，98 个事件。宿主另须核对 ABI 2、Pack API 4、Life 1、Proactive 2、Ledge 1 与全部 49 个入口 |
| `sizes`、`packs` | 有序数组 `[96, 104]` 和 `["starmoon", "qingya"]` |
| `ride`、`brake` | 同窗平移、转向、按真实运动镜像、停稳收势与失撑抢占 |
| `catch`、`place`、`swing`、`release` | 空中接住、轻放与下降接窗、同次提起最多摇摆一次、释放速度与轨迹对照 |
| `echo`、`keyboard`、`cancel`、`reduced`、`stale` | 两组回拍、按键去重、取消与保票、减弱和旧回调拒绝。失败输出不得误关面板 |

`play/` 仅有四张原生控件离屏实绘图，额外证据放在 `play/extra/`。星月用 `star-input.png`、`star-replay.png`，晴芽用 `qingya-input.png`、`qingya-replay.png`。输入态须已收两拍，回拍态须在第二拍。每图限 8 MiB，宽 210–1280 像素、高 104–1024 像素，均含端点。目录与四图均不接受链接。与预览自检共用 PNG 解码器，校验 CRC、完整解压数据、像素和尺寸。在 96 × 64 个相对位置采样，至少一半采样点可见（α ≥ 128），可见亮度标准差至少为 10。四图两两至少 1% 的采样点可见性不同或可见 RGB 任一通道相差至少 24。只改压缩、隐藏颜色或几个像素无法通过。

独立复核可从 `tools/check-native-report.mjs` 导入 `checkPlay(report.play)` 和 `checkPlayImages(directory)`，后者传入 `play/` 目录。专项证据只覆盖这些字段与图片，不能证明完整主报告、焦点、读屏或真机输入通过。

## 自主上窗、停留与返程

主报告另须包含顶层对象 `roam`，只允许下表中的 14 个字段。十项结果各自要求布尔真值，不能用数字、字符串或空对象替代。两包两档按真实回放断言写入。

| 字段 | 要求 |
| --- | --- |
| `api`、`events` | 数字 1、98 |
| `sizes`、`packs` | 有序数组 `[96, 104]` 和 `["starmoon", "qingya"]` |
| `flight`、`hop` | 普通窗自主升空、近低窗自主短跳 |
| `stay`、`depart` | 接窗停留、原地活动与安全返程 |
| `fallback`、`stale` | 目标失效安全下落，过期样本不得支持旧目标着陆 |
| `blocked`、`privacy` | 保护与打断、预览实窗隔离 |
| `edges`、`answers` | 左右攀爬、顶边悬挂与确认邀请后的应答动作 |

主报告校验和预览守卫共用 `checkRoamImages(directory)`。传入的 `roam/` 目录只收八张普通 PNG，不收链接。每位角色按 `star-` 或 `qingya-` 前缀分别提交 `rise.png`（自主上升）、`climb.png`（抓墙攀爬）、`hang.png`（挂顶）和 `rest.png`（上窗落稳后的原地自主活动）。以完整透明方格实绘，边长至少 96 像素，支持高分屏和水平镜像。单图上限 8 MiB，使用项目 PNG 解码器验证尺寸、格式、CRC 和完整数据。

校验器按对应角色和动作，将实绘与正式图集的可选原格逐张比对。以 32 × 32 个区域平均预乘 RGBA，按原格的透明度总和归一化，轮廓绝对误差不超过 6%，三色通道平均绝对误差不超过 7.5%。在符合两项误差上限的原格中，当前动作和其镜像的最小绝对误差总和必须严格小于任一其他原格。替换角色、错用动作、留白、只改透明像素均不能作为正确画面。图像比对只能确认画面相符，实际触发、时刻和持续时间仍由原生回放与独立的逐码取证确认。合成裁片仅供校验器测试。

内置包的 98 个直接绑定由 `tools/builtin-events.mjs` 逐项对照 1 起动作号。四部位按参数、菜单按项目顺序核对。作者包仍可只声明基础姿态。自主飞行和短跳分别要求三段直绑，准备非循环恰 620 毫秒，上升循环，下降非循环且至多 2000 毫秒。仅 `events` 的九个 `idle.*` 可用片段字符串数组。按事件码再按作者顺序展开，同一意图最多八段，四种玩耍共用上限。被遮蔽的默认绑定仍须校验角色和引用，仅可达自主片段参与去重。

## 窗沿、角落与跨窗

主报告顶层的 `ledge` 必须恰有以下 18 个字段。可单独调用 `checkLedge(report.ledge)`。只有对应的原生回放断言通过，才可写入布尔真值。

| 字段 | 要求 |
| --- | --- |
| `api`、`events` | 数字 1、98 |
| `sizes`、`packs` | 有序数组 `[96, 104]` 和 `["starmoon", "qingya"]` |
| `fish`、`nap`、`nest` | 安静停留、精力差异和底角场景 |
| `hide`、`reveal`、`balance` | 收窄、重新打开和双侧稳定窄沿 |
| `point`、`jump`、`catch` | 单向指向、显式跨窗、失约后的低窗接落 |
| `menu`、`stale`、`protected` | 按方向选择、过期拒绝、手放保护 |
| `quiet`、`privacy` | 静默与外包实源隔离 |

从 `tools/check-native-report.mjs` 导入 `checkLedgeImages(directory)`，传入 `ledge/` 子目录。每位角色提交 `star-` 或 `qingya-` 加 `hide`、`reveal`、`balance`、`fish`、`nap`、`nest`、`point`、`ready`、`air`、`land` 和 `.png`，合计正好 20 张。必须取自非过渡、正时长的实际显示帧。沿用上文八图的透明整格、尺寸、文件与最邻近原画规则。藏脸和探头可以分别选用共享格，但两张证据不能使用同一物理格。两组验图均在 `native_store` 之前完成。

新码 1701–1706、1711–1714 只接受独立、非循环、随朝向镜像的直绑片段。前两拍须映射到不同物理格，首拍 40–100 毫秒，第二拍至少 40 毫秒。宿主在两档尺寸解码验证实际可见差异。藏脸与探头成对，跨窗的准备、空中与落地成套，指向依赖整套。其余四个场景可独立声明。工具测试穷举 1,024 种绑定子集，另验时长、错绑、非法复用和别名同格。使用 `node tools/event-coverage.mjs verify <证据目录>` 独立复查双包双尺寸、双向和两种时钟的 1,856 个必测项。

## 正式领养

两端 `--self-test` 的主报告必须包含顶层对象 `adoption`，其中只允许以下 14 个字段。宿主 `package.json` 的 `version`、`package-lock.json` 的 `version` 和 `packages[""].version` 均为 0.13.0。两个角色包沿用各自独立的版本号。

| 字段 | 取值与实测要求 |
| --- | --- |
| `mode` | 数字 3，对应正式单伙伴模式 `PV_OPEN_SINGLE` |
| `packs` | 两个字符串组成的有序数组。第一项为星月 0.12.0 的 `fb6c7cf4-b606-4283-8bf0-b0661dcdba05`，第二项为晴芽 1.3.0 的 `75e07656-3743-44e9-9d76-f0a1153be1d3` |
| `initial_empty`、`cancel_clean`、`can_repick`、`keyboard` | 空档初始未选，取消不领养，确认前可改选，未选时回车无效 |
| `default_names`、`custom_names`、`reopened`、`preferences` | 两位伙伴分库验证默认名与自定义名。同版重启直接恢复原包、实例、昵称和偏好，核对 96 / 104 两档大小及主动交流默认关闭和授权开关 |
| `single_only`、`wrong_pack_rejected`、`preview_isolated`、`silent_start` | 正式菜单、直接命令和核心均禁止二领与切换，拒绝调包和错包重开，同素材外部预览隔离，全屏或锁定时安静等待 |

最后三行的十二项须由原生断言逐项验证并写入布尔值 `true`。缺项、数字 1、字符串 `"true"`、重复或调换编号、冒名 UUID、附加实例信息均不通过。

主报告旁的 `adoption/` 目录只放四张 PNG。常规窗口的 `welcome.png`（未选）、`starmoon.png`（选星月）、`qingya.png`（选晴芽）必须同宽同高。`compact.png` 展示窄窗选晴芽，宽度和宽高比均应小于常规图。暗色等附图另放子目录。原有根图 `adoption.png` 仍须保留。

主报告和预览自检共用 `checkAdoptionImages(directory)`，也可单独传入上述四图所在目录。目录和图片均不接受符号链接。工具解码完整 PNG，要求至少 240 × 300 像素，长边不超过短边的两倍。在 96 × 64 个相对位置采样，至少 75% 的点要可见（透明度通道值 ≥ 128），可见区域亮度标准差至少为 10。四图两两比较，至少 1% 的采样点要有可见差异。只改压缩方式、透明边缘的隐藏颜色或少量像素不能通过。原生控件断言和人工复核仍需确认头像、勾选、按钮文案与实际选项一致。

## 身份与原生存储

同一报告的 `companions` 只含下表中的十个字段。它保留 `PV_OPEN_LOCAL` 的独立多实例回归，使用同包同名的两次模拟领养，实测菜单、切换、重开和旧票据。`menu_switch` 与 `companions/new.png` 仅用于该回归，正式单伙伴模式另验 `adoption.single_only`。

| 字段 | 实测要求 |
| --- | --- |
| `schema`、`store_version` | 数字 6、4。SINGLE 使用 PV13 的 `profiles-0.13.sqlite3`，与 PV12、LOCAL 隔离。同版重开须恢复，错版返回 −17，不改旧档 |
| `distinct_instances`、`same_pack`、`reopened_active` | 两个独立且稳定的领养身份，重开恢复当前伙伴，均为布尔真 |
| `state_isolated`、`stale_input_rejected`、`preview_isolated` | 个人状态隔离、拒绝旧输入、临时预览隔离，均为布尔真 |
| `menu_switch`、`framework_speech` | 通过真实菜单切换，实显取自框架，均为布尔真 |

`companions/identity.png`、`companions/new.png`、`companions/effects/heart.png`、`companions/effects/spark.png` 必须齐全、有可见内容且能相互区分。身份图只用明确标注的模拟身份。

Windows 的 `abi` 为数字 2。两端都使用全新的 v4 测试库，拒绝旧的 `upgraded` 字段。最后一步要求根字段 `native_store` 严格等于布尔值 `true`。宿主需通过原生系统 SQLite 打开核心创建的合成库，检查双实例关联、持锁时撤权与切换保护、解锁恢复以及旧库和损坏库拒绝。Wine 缺少系统 SQLite 时保留原始 `false`，校验器会在其它证据检查完后报错。兼容层回放不能据此声称原生 Windows 通过。

## 角色包回放

星月、晴芽和两组几何清单均为 schema 6，`id` 取对应清单的 `packId`。四个固定 UUID 各不相同。按清单先解析专属绑定、命名反应与显式默认，再核对物理格。星月 80 段动作按清单索引加一编号，原序 26 段中的邀请和回应分别为 20、21，27–32 仍复用原图格，33–43 核对接放、乘窗、摇摆与回演，44–64 补齐旧事件，65–70 为自主升空和短跳，71–80 为窗沿、角落和跨窗。击掌由框架插入首项，再接包内五个表演短名。

星月 11 × 23，共 259 个逻辑格、253 个有画面的物理格。升空与短跳的准备复用 211–214，轻放仍复用 213、214。动作及减弱用到的逻辑格去重后为 0–206 与 211–258，共 255 格，对应 macOS 的 `atlas_frames` 和 Windows 的 `tiles`。`transition_seen` 仍需独立实测 207–214 全部八格。晴芽 14 × 15，无 `cellMap`。92 段动作与过渡共用 202 个物理格，尾部八格为空。

两包内置摇摆均为 460 毫秒。三拍均为 85 + 75 毫秒，静止收势保持在星月 225、晴芽 134，直至下一拍或 READY。核对拍数以 `replay_count` 为准。网格和单姿态包可不提供整组三拍，提供部分绑定必须拒绝。

所有包的 `welcome_text` 和 `greet_reply` 逐字对照 `libs/pet-core/src/speech/zh-CN.json` 的欢迎与首句招呼。两项气泡编号均为 1。`proactive_available` 为布尔假，`proactive_options`、`proactive_wake` 均为数字零，`examples_drawn` 为正整数。只读示例不需要开启自动投递。

| 回放 | 脸部 (0.43, 0.42) | 身体 (0.32, 0.72) | 末项表演 |
| --- | --- | --- | --- |
| 几何 A | blink | 普通 tap | blink |
| 几何 B | flash | 显式默认 flash | flash |
| 星月 | h.sneeze | 普通 touch.pat | h.sneeze |
| 星月追加动作 | h.sneeze | h.wave | h.wave |
| 改名换序的短跳包 | h.sneeze | 普通 touch.pat | h.sneeze |
| 晴芽 | tease | rain | stomp |

每组从 0 到 400 毫秒采样 15 次，核对菜单、点区、脸部与减弱帧。几何包另验 96 × 96 离屏图、抓取格 0 / 7 与窗沿误差。macOS 再验镜像、另一侧、各段截止与自主动作。扩展只修改临时清单，在 `actions`、`events`、`zones.front` 和 `manual` 中加入同一个挥手动作。二进制、Windows DLL、图集与头像的 SHA-256 必须不变。

macOS 网格在同一被动场景每次推进 100 毫秒，前 25 秒的 `autonomous_starts` 仍须恰好两项。继续同一场景直至第三次启动，累计上限 60 秒，不重启补抽。`autonomous_coverage` 恰好三项且前两项逐一匹配 `autonomous_starts`，全程 `autonomous_moved` 为假。A 三项均为 `tap`。B 的两个意图允许连中两次，第三次禁止三连，三项集合必须恰为 `tap` 和 `flash`。Windows 保留原网格报告约定。

扩展脚本另验独立身份的短跳包，重排动作、改名、提供两个 `idle.play` 变体，保留飞行和窗边素材但不绑定自主升空及十个新码，并移除 `answer.spark`。单帧包也用新身份，仅保留单帧基础姿态，无表演或回复动作，仍须读取相同的话语与示例。分别向这个已通过的包注入欢迎、样式、回复、主动语料、权限、行为策略、奖励、性格和领养身份，并测试错误图集摘要和旧 schema 4、5。另从原包分别移除第三拍绑定、缩短摇摆至 299 毫秒，验证飞跳缺段、准备时间 619 毫秒、上升不循环、下降循环或超长、坏引用、重复变体、数组内对象和被遮蔽的冲突默认绑定。每例必须退出 1 且不能写出报告。单次上限 90 秒，诊断只保留已知阶段、用时、退出信息与文件是否存在。

星月另验藏探缺段、跨窗缺段、隐藏默认、共用片段、逻辑别名、准备 421 毫秒、空中循环及第二拍 39 毫秒。合成色块包分别只提供钓星、无指向的三段跨窗。两份图像反例保留正确摘要和不同物理格，分别用相同画面、水平镜像替换第二拍，宿主都须拒绝。

扩展脚本还调用 `tools/test-qingya.mjs`，独立核对晴芽的菜单、实体触摸、减弱动效、透明边角与外包预览权限。再以新身份重排动作、改名并省略指向，重复同样的回放。两种角色的外包回放都不能代替主报告的正式领养断言。

## 框架语料与图片

校验器从框架语料核对欢迎、三组各四句聊天、B01–B36 及 16 个邀请的 `answer.*` 事件，按原文摘要核验正文、按钮与短答，再独立核对两包各 12 种应答片段的用途与时长。`bubbles/` 分别保留六个主题与 13 张逐句图。两端默认报告的 `proactive` 必须有实测的 `variants`、`lines`、`invitations`，并逐项通过以下检查。

| 场景 | 要求 |
| --- | --- |
| 默认、设置示例、焦点与双击回复 | `default_off`、`preview_clean`、`focus_kept`、`manual_untouched` 均为布尔真 |
| 阅读、中断、重开、答复、撤权与隐藏 | `paused_reading`、`interrupted`、`cooldown_reopened`、`reply_once`、`signals_revoked`、`hidden_clean` 均为布尔真 |
| 合成空闲信号 | 未授权的 `disabled_idle_reads` 等于 0，正向对照 `idle_reads` 为正整数 |
| 实际展示时长 | `durations_ms` 依次为 6000、15000 |
| 两次完整无人回应的邀请之间插入普通句，重开后再互动 | `unanswered` 依次为 1、1、2、0，`intervals_ms` 依次为 3600000、10800000、3600000 |

六款示例与按编号实绘分别核验。样式试看固定选首日、无动作及特定姿态依赖的独白。B01 和 B06 的样式改为星夜和漫画，话题仍是日常。按编号实绘必须保留每句实际样式与按钮。

| 来源 | cloud | ears | night | note | burst | mist |
| --- | --- | --- | --- | --- | --- | --- |
| 按样式试看 | B03 | B10 | B01 | B24 | B06 | B33 |
| 按编号实绘代表图 | B03 | B07 | B13 | B19 | B26 | B33 |

`proactive/` 必须有六张以样式命名的代表图、实际肯定后的 `accept.png` 和设置入口的 `preview.png`。`proactive/lines/` 仅放 36 张主句与 16 张真实短答，例如 `B07.png` 与 `B07-yes.png`。缩放、窄屏、暗底和倒尾等专项图另放子目录。工具解码 PNG，检查尺寸、透明边角、轮廓、对比度、可见像素差异和代表图与指定主句的对应关系。肯定图可复用相应的逐句短答，示例要能与正式图区分。

macOS 的 `proactive/geometry.json` 和 Windows 的 `proactive/layout.json` 必须覆盖全部 52 个逐句画面。工具把实测控件位置按比例映射到 PNG，拒绝越界、重叠、按钮内部透明或没有可见内容。邀请的肯定键在左，稍后键在右，单句和短答只有关闭键。逐句文字、断行、按钮命中和真实交互顺序仍由原生控件断言及实图复核。

单独复核主动图和坐标时，可导入 `checkProactiveImages(directory, mac)`，传入 `proactive/` 目录和平台标记（macOS 为 `true`，Windows 为 `false`）。完整检查还会与原有双击气泡比对，并验收报告、根目录图、身份与特效图以及两份几何包回放。
