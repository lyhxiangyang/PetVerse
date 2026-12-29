# PetVerse 0.10.0 构建 12 双端原生自测证据

在项目根目录使用项目指定版本的 Node。所有回放只使用隐藏的测试面板、自有窗口的离屏实绘、合成输入与临时档案。禁止截取桌面。报告和图像不得包含个人档案、领养实例编号、路径或原始输入。

- `node --test tools/tests/check-native-report.test.mjs tools/tests/test-star-extension.test.mjs tools/tests/pack-progress.test.mjs` 在独立临时目录做合成正反例，测试结束自动清理。它们只验证工具，不能代替原生回放。
- `node tools/test-star-extension.mjs <PetVerse 可执行文件>` 使用本次构建的测试程序，每次只调用 `--self-test-pack DIR OUT`。原生测试脚本已接入此项。
- `node tools/check-native-report.mjs` 只读本次平台回放。先核对 `dist/pack-test/a` 与 `dist/pack-test/b`，再核对 macOS 的 `dist/mac-selftest/results.json` 或 Windows 唯一的 `dist/windows-test/*/report.json`。Windows 根目录仍为 33 张 PNG。

## 正式领养

两端 `--self-test` 的主报告必须包含顶层对象 `adoption`，其中只允许以下 14 个字段。宿主 `package.json` 的 `version`、`package-lock.json` 的 `version` 和 `packages[""].version` 均为 0.10.0，两个角色包各自保留原版。

| 字段 | 取值与实测要求 |
| --- | --- |
| `mode` | 数字 3，对应正式单伙伴模式 `PV_OPEN_SINGLE` |
| `packs` | 两个字符串组成的有序数组。第一项为星月 0.9.0 的 `fb6c7cf4-b606-4283-8bf0-b0661dcdba05`，第二项为晴芽 1.0.0 的 `75e07656-3743-44e9-9d76-f0a1153be1d3` |
| `initial_empty`、`cancel_clean`、`can_repick`、`keyboard` | 空档初始未选，取消不领养，确认前可改选，未选时回车无效 |
| `default_names`、`custom_names`、`reopened`、`preferences` | 两位伙伴分库验证默认名与自定义名。同版重启直接恢复原包、实例、昵称和偏好，核对 96 / 104 两档大小及主动交流默认关闭和授权开关 |
| `single_only`、`wrong_pack_rejected`、`preview_isolated`、`silent_start` | 正式菜单、直接命令和核心均禁止二领与切换，拒绝调包和错包重开，同素材外部预览隔离，全屏或锁定时安静等待 |

最后三行的十二项须由原生断言逐项验证并写入布尔值 `true`。缺项、数字 1、字符串 `"true"`、重复或调换编号、冒名 UUID、附加实例信息均不通过。

主报告旁的 `adoption/` 目录只放四张 PNG。常规窗口的 `welcome.png`（未选）、`starmoon.png`（选星月）、`qingya.png`（选晴芽）必须同宽同高。`compact.png` 展示窄窗选晴芽，宽度和宽高比均应小于常规图。暗色等附图另放子目录。原有根图 `adoption.png` 仍须保留。

可单独调用 `checkAdoptionImages(directory)`，传入上述四图所在目录。目录和图片均不接受符号链接。工具解码完整 PNG，要求至少 240 × 300 像素，长边不超过短边的两倍。在 96 × 64 个相对位置采样，至少 75% 的点要可见（透明度通道值 ≥ 128），可见区域亮度标准差至少为 10。四图两两比较，至少 1% 的采样点要有可见差异。只改压缩方式、透明边缘的隐藏颜色或少量像素不能通过。原生控件断言和人工复核仍需确认头像、勾选、按钮文案与实际选项一致。

## 身份与原生存储

同一报告的 `companions` 只含下表中的十个字段。它保留 `PV_OPEN_LOCAL` 的独立多实例回归，使用同包同名的两次模拟领养，实测菜单、切换、重开和旧票据。`menu_switch` 与 `companions/new.png` 仅用于该回归，正式单伙伴模式另验 `adoption.single_only`。

| 字段 | 实测要求 |
| --- | --- |
| `schema`、`store_version` | 数字 4、3 |
| `distinct_instances`、`same_pack`、`reopened_active` | 两个独立且稳定的领养身份，重开恢复当前伙伴，均为布尔真 |
| `state_isolated`、`stale_input_rejected`、`preview_isolated` | 个人状态隔离、拒绝旧输入、临时预览隔离，均为布尔真 |
| `menu_switch`、`framework_speech` | 通过真实菜单切换，实显取自框架，均为布尔真 |

`companions/identity.png`、`companions/new.png`、`companions/effects/heart.png`、`companions/effects/spark.png` 必须齐全、有可见内容且能相互区分。身份图只用明确标注的模拟身份。

Windows 的 `abi` 为数字 2。两端都使用全新的 v3 测试库，拒绝旧的 `upgraded` 字段。最后一步要求根字段 `native_store` 严格等于布尔值 `true`。宿主需通过原生系统 SQLite 打开核心创建的合成库，检查双实例关联、持锁时撤权与切换保护、解锁恢复以及旧库和损坏库拒绝。Wine 缺少系统 SQLite 时保留原始 `false`，校验器会在其它证据检查完后报错。兼容层回放不能据此声称原生 Windows 通过。

## 角色包回放

星月、晴芽和两组几何清单均为 schema 4，`id` 取对应清单的 `packId`。四个固定 UUID 各不相同。按清单先解析专属绑定、命名反应与显式默认，再核对物理格。星月 32 段动作按清单索引加一编号，原序 26 段中的邀请和回应分别为 20、21，新增 6 段复用原图格。击掌由框架插入首项，再接包内五个表演短名。

所有包的 `welcome_text` 和 `greet_reply` 逐字对照 `libs/pet-core/src/speech/zh-CN.json` 的欢迎与首句招呼。两项气泡编号均为 1。`proactive_available` 为布尔假，`proactive_options`、`proactive_wake` 均为数字零，`examples_drawn` 为正整数。只读示例不需要开启自动投递。

| 回放 | 脸部 (0.43, 0.42) | 身体 (0.32, 0.72) | 末项表演 |
| --- | --- | --- | --- |
| 几何 A | blink | 普通 tap | blink |
| 几何 B | flash | 显式默认 flash | flash |
| 星月 | h.sneeze | 普通 touch.pat | h.sneeze |
| 星月追加动作 | h.sneeze | h.wave | h.wave |

每组从 0 到 400 毫秒采样 15 次，核对菜单、点区、脸部与减弱帧。几何包另验 96 × 96 离屏图、抓取格 0 / 7 与窗沿误差。macOS 再验镜像、另一侧、各段截止与自主动作。扩展只修改临时清单，在 `actions`、`events`、`zones.front` 和 `manual` 中加入同一个挥手动作。二进制、Windows DLL、图集与头像的 SHA-256 必须不变。

扩展脚本另建一个新身份，仅保留单帧基础姿态，无表演或回复动作，仍须读取相同的话语与示例。分别向这个已通过的包注入欢迎、样式、回复、主动语料、权限、行为策略、奖励、性格和领养身份，并测试错误图集摘要。每例必须退出 1 且不能写出报告。单次上限 90 秒，诊断只保留已知阶段、用时、退出信息与文件是否存在。

扩展脚本还调用 `tools/test-qingya.mjs`，独立核对晴芽的菜单、实体触摸、减弱动效、透明边角与外包预览权限。两种角色的外包回放都不能代替主报告的正式领养断言。

## 框架语料与图片

校验器从框架语料核对欢迎、三组各四句聊天、B01–B36 及 16 个邀请的 `answer.*` 事件，再核对星月每个应答片段的用途与时长。`bubbles/` 分别保留六个主题与 13 张逐句图。两端默认报告的 `proactive` 必须有实测的 `variants`、`lines`、`invitations`，并逐项通过以下检查。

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
