# 桌面陪伴 0.18.0（20）· Desktop API v1

独立扩展，见同目录 pet_core.h，无新依赖。保留 ABI 2 全部 55 符号和 102 事件；新增 pv_desktop_api_version、pv_desktop、pv_desktop_text，共 58。SINGLE 新文件 profiles-0.18.sqlite3，PV18 (0x50563138)，user_version 5（LOCAL 仍为 application_id 0）。旧库返回 -17，无迁移。结构默认 C 对齐，PvDesktopRect/Input/State 为 32/128/88 字节。未用字段清零，输入与输出分开。

1. 核对所有版本，pv_desktop_api_version()==1；原开库、领养、身份、时钟、bounds、ledge/companion 顺序不变。每个已领养 epoch 调一次 pv_desktop(ctx,epoch,PV_DESK_ENABLE,NULL,NULL,0,&s)。PREVIEW 仅离屏合成用 FIXTURE 代替，LOCAL 不启用。STATE 可先读，默认未启用，options=15，精准、记忆、展示和原主动交流都关闭。
2. 沿用 pv_life_sync 的 UTC 毫秒、领养时区和完整 host mask。每次只由 pv_step_v2(elapsed) 推进一次清醒毫秒。旧 press 必须先按原显示帧 probe。原窗口及 ledge/roam 流程不变。与原快照复用同一批有效几何，结算时间后调 SAMPLE，紧接 step(0) 与 STATE 再绘制。绝不绘制中间帧。生命周期/换屏/采样失败先 RESET；若有已知风险，在下一次绘制前必须报告。每轮输入、设置和同步后重读。s.next_ms 是独立单次截止，和帧、旧截止取非零最小值，0 等事件。需要维持样本时按下一截止刷新，不增加常驻轮询。
3. 只有 SAMPLE 接受 PvWindow 数组，0 行传 NULL。全局逻辑点，左上原点，向右向下为正，负坐标保留，Windows 与 pv_bounds 同屏一致乘 96/dpi，macOS 已翻 y；换屏/缩放先 RESET 再重建。普通窗完整、不裁剪、稳定非零唯一 ID，近到远，最多 255 行。front 为最前窗 ID 或无窗时 0。age_ms 是从开始取样到提交的单调时长，0..100 有效，采样起算满 500 ms 过期。FRESH 要求完整且可靠，READY 要求可见且无竞争 UI。gate 使用 PV_PRO_CLEAR 或确无专注能力的 PV_PRO_UNAVAILABLE（仅一般陪伴）；UNKNOWN/BLOCKED 不通过。失败、缺失、截断、变屏、过期都不得复用。明确风险 RISK，敏感 SECURE。无信息传 RESET 或全零 SAMPLE。
4. 真实两端仅提供上述信号。未知输入不作打字解释。只用已知空地，Rust 检查整帧和扫过路径与所有窗口及保护区。仅 PREVIEW FIXTURE 可送 PRECISE，要求 CLEAR、有效 editor 和其中的 caret、可选 IME 的 candidate，配 TYPING 或 PAUSE，BEAT 只随 TYPING。精确不可用不得猜测。MINIMIZED/CLOSED 只用于合成前窗变化；真实消失送几何变化。无鼠标、空闲、输入内容字段。
5. 新自主接近失效立即收回，必要时 s.flags & PV_DESK_HIDE 同步隐藏宠物、提示和命中，停止点击，不把本次临时隐去再喂为 HOST_HIDDEN。仍按截止刷新，确认安全后再恢复；保留用户拖动、原触摸/双击、五分钟保护，显式 RECOVER 可找回。禁止自行补移动、跳转或发送动作码。原帧决定坐标/动画；s.event 对应展示，phase/scene/stage 表示当前过程、情境、分步，left_ms 为剩余，quiet_ms 为原保护。无动作跳过，直接或默认绑定才可用。菜单、旧游戏、聊天、专注、全屏、暂停、减弱及主动交流互斥。STATE/RESET/ENABLE/FIXTURE/TALK/EXPLORE/FORGET 均用 NULL,NULL,0。其余非 SAMPLE 仅传零初始化 input 及所需字段，windows=NULL,count=0。
6. 双击先读 CONTEXT，有则 TALK，拒绝或无上下文沿用旧 OPEN_CHAT；不要同时开两套 UI。token 非零时按 bubble(1..6) 和 pv_desktop_text 取 LINE，CHOICES 时读 LABEL_A/B，选项在气泡内。FIRST/SECOND/DISMISS 传原 token，答复换票，消失即同步收起；仅接受原 epoch、原票。气泡自身不算竞争 UI。无主动授权不自动弹文本。原主动交流继续用原 v2 全流程和频率。
7. SET.arg 为全量 options；默认 QUIET|DAILY|ENV|TRIPS。长期 MEMORY、展示 SHARE 分开明确同意，SHARE 依赖 MEMORY。管理页展示 calm/play 计数和 preference/correction（AUTO/CALM/PLAY）；CORRECT.arg=0/1/2，FORGET 清空记忆，撤 MEMORY 同时清空并关 SHARE。EXPLORE 显式发起本地探索，PENDING 表示未结算，gift 1..3 对应 stars/leaves/letters，ITEM_NAME 按 1..3 只读取名，未回应自动收好。探索不联网，不访问任何用户内容。
8. 错误输出清零，重读 STATE，禁止陈旧回调换票重试。-1 参数、-7 不适用/过期、-14 代际、-9 保存或展示前复验失败（重读状态，若 DIRTY 则提示未保存）。回放同 ABI，无设置阶段后门。合成 0,0,1200,800，领养后落地，FRESH|READY、CLEAR、无窗，每 250 ms 推进并补样。可加前窗 {1,200,50,950,680}，editor={250,100,900,660}，caret={810,635,812,655}，加 PRECISE|TYPING，再测候选、换窗、过期。真实输入、IME、桌面均未授权未实测。

## 失效、双击与调度细则

- RESET 是同步边界，不带票，立即清除样本、CONTEXT、Desktop 对话及选择、token、情境连续时间。过期和不可靠样本同样清除。关闭本层全部 UI。旧票返回 -7 且不影响新票。RESET 不清设置、收藏和未结算行，不触碰按下票、现有用户拖动、五分钟保护；原主动交流按旧协议独立 CANCEL。普通用户双击可见宠物时按旧约定撤销单点票、结算一次时间、读 STATE。若 CONTEXT 则先 TALK；没有 CONTEXT 或 TALK 已失效且仍可见才用原 OPEN_CHAT。不得补发旧 TALK；HIDE 时无命中。
- ENABLE/FIXTURE 后持有有效显示且环境可用就立即首次 SAMPLE；失焦、切屏、全屏、遮挡风险先 RESET 或 SAMPLE 风险，回来立即再取。新样本有效期 [0,500)，仅 age_ms<=100 可提交。next_ms>0 时与其他截止合用一次性计时器，到点先 step(elapsed) 再重采，最后 step(0) + STATE 才展示。默认请求不晚于采样起算 250 ms 补样；已有更早同批新鲜窗口信息可提前交，不重复取。next_ms=0 不专设定时器，下一次旧窗口刷新、可见性/环境恢复或用户输入时再交。不要用缓存更新时间。若挂起超过寿命，即使恢复当帧有新样本，也从全新资格开始。
- HIDE 只有临时退避，不停止宿主刷新，仍按 next_ms 重采（无可靠样本时 500 ms 一次，宿主休眠除外）。不以临时隐去本身判断不可见。新鲜安全重采才解除，找不到安全位置继续隐去，菜单原 RECOVER 可主动取回。暂停/减弱、宿主睡眠、退出不发起新动作。例，100ms 旧样本再过 399ms 未过期，400ms 正好过期；101ms 旧样本首次即拒；step(0) 与 STATE 不续期。

## 行为与反例

| 阶段 | 启动与呈现 | 拒绝或结束 |
| --- | --- | --- |
| 安静陪伴 | 只有地面静止、无其他任务且安全时借用原帧。默认连续合格 1800 ms 可原地张望 800 ms，再休息 3500 ms。仅合成精确输入默认连续 1200 ms 张望，最多走 1000 ms，再安静 12000 ms。 | 身体整框与沿途保护边距 8 点。没有合适路段就留在原地。换行、短停、节奏变化不改目标。已位移时即使处在停笔、问答或已结束休息，失效也先隐去。重新输入收起尚未接受的自主邀请，保留手动点播和已加入的游戏。 |
| 日常 | 清醒满 7000 ms 且连续安全至少 600 ms 才尝试。整理、学习、游戏、小憩、小意外各有开场、主体、收尾。性格、精力与记忆参与选择，后续间隔 90 至 140 秒。 | 主体缺失跳过该故事。辅助动作缺失可略过开场或回基础姿势。按下、拖动、开面板、暂停与失效都可打断。 |
| 环境 | 连续有效前窗移动至少 4 点可反应，停止满 200 ms 才收势。任一尺寸缩小超过 8 点可作缩小反应。已提交身体触摸在 2 秒内连续发生可有后续反应。 | 窗口消失只描述消失。2 秒内再次切换，额外安静 6 秒。失效后首个有效窗重新建立比较起点。 |
| 对话 | 在最近情境仍有效时双击，问题 12000 ms，回答 4000 ms。问题票只能用一次，两个答案分别对应本地台词和动作。 | 任一必要能力缺失无 CONTEXT。没有同意展示时不会引用偏好。RESET、按下、风险或到期均收票。原主动交流仍使用独立授权、日历、频率和实显回执。 |
| 探索 | 用户显式发起或清醒约 20 至 30 分钟且精力充足时尝试。出发前同一事务写入物品和 UTC 到期时间。12000 ms 后同一事务清除待结算并把一项收藏加一。成功后有机会演归来 1200 ms、赠礼 3500 ms、收好 1300 ms。 | 未提交不出发。持续写锁下结算等待 2000 ms 后重试。修订冲突需重开核实。自动出发或纪念日写入失败后至少等 30 秒。失效、关闭表演、未回答、时钟回拨和异常重开不会重新发放同一件物品。 |
| 个体成长 | MEMORY 只记录本宠已确认的安抚或玩耍，按 5000 ms 合并，各上限 20，净差至少 3 才推断。显式纠正优先。偏好影响安静陪伴、日常和重逢。另授 SHARE 后才可提及记忆并在第 7、30、90 天和整 365 天纪念。 | 从 15 直接到 63 拒绝，分两次设 31、63。设回 31 关闭展示，保留获得同意的记忆。FORGET 清计数、更正和纪念进度，保留授权。撤 MEMORY 时同样清空并关闭 SHARE。不影响独立收藏。 |

安静陪伴从发起时计算冷却，按好奇心从 120 到 220 秒，未形成偏好再加 30 秒，偏爱安静再加 60 秒。中断、切换、RESET 和重新取样都不重置冷却。一次连续的精确输入至多选一个落点。未发生位移时不会声称走过来。

本地档案按实例绑定。事务复核当前绑定、桌面记录和修订号。含记忆的台词在发起、答复或取文时再次验证。授权增加和纠正以提交为准，撤销与删除即便遇到写锁也先在本会话生效，DIRTY 时由后续 life_sync 或退出重试。写入成功前如果进程异常终止，重开只能恢复上次已提交的值。宿主不得把待保存显示为成功。

## 离屏复现

仓库根目录运行以下命令。每个场景使用独立临时库或内存库。K01 至 K09 可靠、未知、失效三组均用合成信号。cadence 的每组 1 小时按 200 ms 取样，记录一般张望、位置未变时长、休息时间、日常、旧玩法和走动。C 与 C++ 各自运行完整旧契约和 Desktop v1 流程。

```sh
cargo test --offline --locked -p pet_core tests::profile::desktop -- --nocapture --test-threads=1
cargo test --offline --locked -p pet_core store::tests::single
cargo build --offline --locked --release -p pet_core
node tools/abi.mjs
```
