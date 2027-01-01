# 桌面陪伴 0.18.0（20）· Desktop API v1

独立扩展，见同目录 pet_core.h，无新依赖。保留 ABI 2 全部 55 符号和 102 事件；新增 pv_desktop_api_version、pv_desktop、pv_desktop_text，共 58。SINGLE 新文件 profiles-0.18.sqlite3，PV18 (0x50563138)，user_version 5（LOCAL 仍为 application_id 0）。旧库返回 -17，无迁移。结构默认 C 对齐，PvDesktopRect/Input/State 为 32/128/88 字节。未用字段清零，输入与输出分开。

1. 核对所有版本，pv_desktop_api_version()==1；原开库、领养、身份、时钟、bounds、ledge/companion 顺序不变。每个已领养 epoch 调一次 pv_desktop(ctx,epoch,PV_DESK_ENABLE,NULL,NULL,0,&s)。PREVIEW 仅离屏合成用 FIXTURE 代替，LOCAL 不启用。STATE 可先读，默认未启用，options=15，精准、记忆、展示和原主动交流都关闭。
2. 沿用 pv_life_sync 的 UTC 毫秒、领养时区和完整 host mask。每次只由 pv_step_v2(elapsed) 推进一次清醒毫秒。旧 press 必须先按原显示帧 probe。原窗口及 ledge/roam 流程不变。与原快照复用同一批有效几何，结算时间后调 SAMPLE，紧接 step(0) 与 STATE 再绘制。绝不绘制中间帧。生命周期/换屏/采样失败先 RESET；若有已知风险，在下一次绘制前必须报告。每轮输入、设置和同步后重读。s.next_ms 是独立单次截止，和帧、旧截止取非零最小值，0 等事件。需要维持样本时按下一截止刷新，不增加常驻轮询。
3. 只有 SAMPLE 接受 PvWindow 数组，0 行传 NULL。全局逻辑点，左上原点，向右向下为正，负坐标保留，Windows 与 pv_bounds 同屏一致乘 96/dpi，macOS 已翻 y；换屏/缩放先 RESET 再重建。普通窗完整、不裁剪、稳定非零唯一 ID，近到远，最多 255 行。front 为最前窗 ID 或无窗时 0。age_ms 是从开始取样到提交的单调时长，0..100 有效，采样起算满 500 ms 过期。FRESH 要求完整且可靠，READY 要求可见且无竞争 UI。gate 使用 PV_PRO_CLEAR 或确无专注能力的 PV_PRO_UNAVAILABLE（仅一般陪伴）；UNKNOWN/BLOCKED 不通过。失败、缺失、截断、变屏、过期都不得复用。明确风险 RISK，敏感 SECURE。无信息传 RESET 或全零 SAMPLE。
4. 真实两端仅提供上述信号。未知输入不作打字解释。只用已知空地，Rust 检查整帧和扫过路径与所有窗口及保护区。仅 PREVIEW FIXTURE 可送 PRECISE，要求 CLEAR、有效 editor 和其中的 caret、可选 IME 的 candidate，配 TYPING 或 PAUSE，BEAT 只随 TYPING。精确不可用不得猜测。MINIMIZED/CLOSED 只用于合成前窗变化；真实消失送几何变化。无鼠标、空闲、输入内容字段。
5. 新自主接近失效立即收回，必要时 s.flags & PV_DESK_HIDE 同步隐藏宠物、提示和命中，停止点击，不把本次临时隐去再喂为 HOST_HIDDEN。仍按截止刷新，确认安全后再恢复；保留用户拖动、原触摸/双击、五分钟保护，显式 RECOVER 可找回。禁止自行补移动、跳转或发送动作码。原帧决定坐标/动画；s.event 对应展示，phase/scene/stage 表示当前过程、情境、分步，left_ms 为剩余，quiet_ms 为原保护。无动作跳过，直接或默认绑定才可用。菜单、旧游戏、聊天、专注、全屏、暂停、减弱及主动交流互斥。STATE/RESET/ENABLE/FIXTURE/TALK/EXPLORE/FORGET 均用 NULL,NULL,0。其余非 SAMPLE 仅传零初始化 input 及所需字段，windows=NULL,count=0。
6. 双击先读 CONTEXT，有则 TALK，拒绝或无上下文沿用旧 OPEN_CHAT；不要同时开两套 UI。token 非零时按 bubble(1..6) 和 pv_desktop_text 取 LINE，CHOICES 时读 LABEL_A/B，选项在气泡内。FIRST/SECOND/DISMISS 传原 token，答复换票，消失即同步收起；仅接受原 epoch、原票。气泡自身不算竞争 UI。无主动授权不自动弹文本。原主动交流继续用原 v2 全流程和频率。
7. SET.arg 为全量 options；默认 QUIET|DAILY|ENV|TRIPS。长期 MEMORY、展示 SHARE 分开明确同意，SHARE 依赖 MEMORY。管理页展示 calm/play 计数和 preference/correction（AUTO/CALM/PLAY）；CORRECT.arg=0/1/2，FORGET 清空记忆，撤 MEMORY 同时清空并关 SHARE。EXPLORE 显式发起本地探索，PENDING 表示未结算，gift 1..3 对应 stars/leaves/letters，ITEM_NAME 按 1..3 只读取名，未回应自动收好。无网络、无真实文件。
8. 错误输出清零，重读 STATE，禁止陈旧回调换票重试。-1 参数、-7 不适用/过期、-14 代际、-9 写失败（检查 DIRTY 并提示未保存）。回放同 ABI，无设置阶段后门。合成 0,0,1200,800，领养后落地，FRESH|READY、CLEAR、无窗，每 250 ms 推进并补样。可加前窗 {1,200,50,950,680}，editor={250,100,900,660}，caret={810,635,812,655}，加 PRECISE|TYPING，再测候选、换窗、过期。真实输入、IME、桌面均未授权未实测。

## 失效、双击与调度细则

- RESET 是同步边界，不带票，立即清除样本、CONTEXT、Desktop 对话及选择、token、情境连续时间。过期和不可靠样本同样清除。关闭本层全部 UI。旧票返回 -7 且不影响新票。RESET 不清设置、收藏和未结算行，不触碰按下票、现有用户拖动、五分钟保护；原主动交流按旧协议独立 CANCEL。普通用户双击可见宠物时按旧约定撤销单点票、结算一次时间、读 STATE。若 CONTEXT 则先 TALK；没有 CONTEXT 或 TALK 已失效且仍可见才用原 OPEN_CHAT。不得补发旧 TALK；HIDE 时无命中。
- ENABLE/FIXTURE 后持有有效显示且环境可用就立即首次 SAMPLE；失焦、切屏、全屏、遮挡风险先 RESET 或 SAMPLE 风险，回来立即再取。新样本有效期 [0,500)，仅 age_ms<=100 可提交。next_ms>0 时与其他截止合用一次性计时器，到点先 step(elapsed) 再重采，最后 step(0) + STATE 才展示。默认请求不晚于采样起算 250 ms 补样；已有更早同批新鲜窗口信息可提前交，不重复取。next_ms=0 不专设定时器，下一次旧窗口刷新、可见性/环境恢复或用户输入时再交。不要用缓存更新时间。若挂起超过寿命，即使恢复当帧有新样本，也从全新资格开始。
- HIDE 只有临时退避，不停止宿主刷新，仍按 next_ms 重采（无可靠样本时 500 ms 一次，宿主休眠除外）。不以临时隐去本身判断不可见。新鲜安全重采才解除，找不到安全位置继续隐去，菜单原 RECOVER 可主动取回。暂停/减弱、宿主睡眠、退出不发起新动作。例，100ms 旧样本再过 399ms 未过期，400ms 正好过期；101ms 旧样本首次即拒；step(0) 与 STATE 不续期。
