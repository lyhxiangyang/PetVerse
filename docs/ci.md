# 桌面检查与里程碑验包

[Desktop checks](https://github.com/lyhxiangyang/PetVerse/actions/workflows/checks.yml) 使用 GitHub 标准托管运行器和只读仓库权限。日常检查不打包、不上传分发文件，也不创建 Release。正式版本见 [GitHub Releases](https://github.com/lyhxiangyang/PetVerse/releases)。

分支推送（包括合并到 `master`）在 `macos-15` 和 `windows-2025` 上分别执行 `npm ci`、`npm run build` 和 `npm test`，并检查各自的原生自测报告。Windows 使用 x64 VS 开发者环境。两个平台均使用 Node.js 24 和 Rust 1.86.0。

0.15 的原生报告要通过[同一份校验器](../tools/check-native-report.mjs)。`adoption` 检查空档、改选、取消、两位伙伴各自领养与重启、偏好、禁止切换、错包拒绝和预览隔离。两端同时提供未选、选星月、选晴芽和紧凑布局的实绘。原有 `companions` 是独立测试库的多实例回归，不代表正式菜单可以换人。双编号、触摸效果、主动交流与两套临时包回放也须通过。`native_store` 必须为布尔值 `true`，缺少系统 SQLite 的兼容层只能帮助定位问题。

报告中的 `play` 必须精确给出 15 项。核对 API 1、沿用的 98 个事件、星月与晴芽、96 和 104 两档，以及乘窗、刹停、接住、轻放、摇摆、松手、回拍、键盘、取消、减弱动效和过期回调。每端的 `play/` 都须提供两位伙伴输入和回拍的四张原生图，另附的材料放在子目录。Mac 的星月 86 段动作按 16 列分成六组，两档大小成对排列，整图保持在解码上限以内。参见[图片维护](images/README.md#0110-的窗边游戏)。

`roam`、`ledge`、`chain` 和 `bubble` 的 `events` 都是 102。接龙与泡泡均不改变 `play` 的历史计数。

另核对 `roam` 的 14 项和两位伙伴的八张原生图。上升、贴墙下爬、挂顶、窗沿原地活动分别与各自图集比对。两种简单几何角色包各保留初始 25 秒内的两次独立记录，原会话继续计到第三次，核对首次两条一致且所有可用种类确实出现。双端均要实测两种尺寸，按[公开接口取证](../tools/event-coverage.mjs)复查事件是否出现和首拍是否可见。

`ledge` 覆盖两种尺寸和两个内置角色。各端 `ledge/` 提供两包各十张原生图，覆盖躲藏、探头、平衡、钓星、打盹、小窝、指向、准备、跨窗和落稳。检查菜单过期、取消、失约后的接住、减弱动效和输入优先。

`chain` 检查异部位与同部位接龙、提示落点、方向、截止、画面命中、悬停、打断、共享冷却、重逢、邀请、减弱和隐私。两端各出八张实绘图，见[部位接龙](images/README.md#0140-的部位接龙)。在闭边界、翻转、透明孔或减弱帧上错过实体时，不能用提示外圈替代真实命中。

`bubble` 的 18 个字段覆盖 API 1、两包两档、菜单、按住、固定大小、送风、滚轮、破泡、时序、过期输入、中断、焦点、减弱、镜像、隐私和互斥。两端各在 `bubble/` 给出八张图。按角色与结局对照前两拍，检查透明底、朝向、实格与局部误差。面板图单独核对。

共享核心的公开接口另以两包、两尺寸、两种步进共八组回放。每组核对 102 个事件、201 个事件与方向组合，逐项检查部位、邀请、接龙和两种开吹路径。星月每组 237 项，晴芽每组 243 项，共 1920 项。常规轨迹含额外对照，共 2400 条记录。减弱动效另验 64 条泡泡结局及原有邀请和接龙，保留自主重逢的抑制规则。

公开 PR 的合并预览和标签只做素材检查与离线策略测试，避免同一次提交在 push 和 PR 两边重复编译。删除引用及内部预留分支 `petverse-release-reservation` 不运行原生检查。PR 或标签检查不能替代 `master` 最新提交的双端验收。

素材检查的入口 `atlas.test.mjs` 一并加载图格、制包工具、框架语料和晴芽的离线重建测试。两端原生检查在星月扩展回放后用同一可执行文件按外部预览方式[加载晴芽](../tools/test-qingya.mjs)，另运行一组需要本机动态库、Python 3 和 C 编译器的制包实测。要在本地复验，构建核心后运行 `node --test assets/tests/author-core.test.mjs`。

## 唯一分发入口

**本机验收和独立复核通过后即可交付。** 日常的双端编译和测试在后台运行，本机试玩不等待远端排队。已知失败仍须复核，合并遵循原有检查要求，排队和跳过均不计通过。

**只按仓库所有者当次明确要求申请指定候选包。** 日常提交、合并、里程碑和本机试玩都不会触发分发打包。上一次授权不沿用到新版本。正式发布仍暂停，标签和 Release 另需明确授权。仅 PetVerse 发布负责人可执行下述流程。

公开仓库 `lyhxiangyang/PetVerse` 的候选包只能由 PetVerse 通过[里程碑工具](../tools/milestone.py)申请。工具和 [Milestone candidates](../.github/workflows/milestone.yml) 都不会自动创建标签或 Release。

在可信的仓库根目录使用 Python 3.10+ 和主人已经授权的 [GitHub CLI](https://cli.github.com/manual/gh_api)。本地命令核验登录账号、仓库所有者和管理员权限，使用现有权限写入预留记录并派发工作流。权限不足时停止。Actions 只使用默认令牌的 `contents: read` 和 `actions: read`，不保存 checkout 凭证，无需另设密钥。

1. 先让版本变更合入 `master`。确认 `VERSION` 是与该提交的 `package.json` 完全一致的 `vX.Y.Z`，`SHA` 是最新提交的 40 位小写十六进制值。已发版本、同提交的标签、Release 或草稿都会阻止申请。
2. 等待该 SHA 的 `checks.yml` 主线 push 运行通过。工具核对工作流 ID、文件路径、来源、最新运行及同一次尝试的两台原生运行器。安装、Nx 构建和测试、原生报告检查必须全部执行成功。跳过、取消或只有一个平台成功都不能放行。
3. 设置好 `VERSION` 和 `SHA` 后，只执行一次下方申请命令。工具会输出预留提交和 GitHub 运行链接。请勿用网页的 **Run workflow** 或 **Re-run jobs** 代替。

```sh
python3 tools/milestone.py start "$VERSION" "$SHA"
```

工具在派发前核对在途任务、历史记录和现有产物，然后首次原子创建固定预留分支，后续只允许以旧记录为父提交[快进更新](https://docs.github.com/en/rest/git/refs#update-a-reference)。并发请求只有一个能取得预留。取得后再次检查，再将 GitHub [派发回执](https://docs.github.com/en/rest/actions/workflows?apiVersion=2026-03-10#create-a-workflow-dispatch-event)中的运行 ID 绑定到预留。回执缺失时不会猜测运行 ID 或自动重试。

里程碑流程只响应 `workflow_dispatch`。准入、每个平台构建前和打包前都核验当前授权、首轮运行 ID 与主线 SHA。固定并发组禁止取消进行中的批次，平台矩阵每次只运行一个任务。两个候选 ZIP 均包含版本、平台、完整提交 SHA、项目许可、第三方声明和两个内置包各自的清单、图集与肖像。macOS 应用在写入许可后临时重签。两端都要通过解压自测和上传摘要比对。候选件在 Actions 中保留 14 天，公开仓库的产物不要放入私人资料。

## 验包与关闭预留

运行结束后、创建正式标签前执行以下只读命令。`verify` 检查原始运行和平台任务，读取候选文件，核对大小与 SHA-256，并输出下载链接。已验证的候选件会直接复用。请同时在对应系统检查试玩体验和许可内容。

```sh
python3 tools/milestone.py status
python3 tools/milestone.py verify "$VERSION" "$SHA"
```

人工核对完成后，将 `LOCK` 设为 `status` 显示的当前预留提交 SHA。负责人显式关闭预留，保留派发历史。仍在排队、运行状态不明或预留提交已经变更时，命令会拒绝关闭。不要删除、强推或手工移动预留分支。

```sh
python3 tools/milestone.py close "$LOCK"
```

## 失败处置

- 若只缺 Windows，先查明失败原因、核对已成功的 macOS 文件并关闭原预留。将 `RUN_ID` 设为已审查的最近一次失败运行编号，再执行下方命令。只有实际缺失的平台能获得授权。缺 macOS 时用 `macOS-arm64`，两端均未产出才可用 `both`。
- 若申请中断，先用 `status` 查看预留，再核对 GitHub 实际运行。只有确认未派发或已绑定的运行结束后，才能按当前预留 SHA 执行 `close`。发现尚未绑定的派发时，按下节核查。
- 发现来源不明的运行、历史缺失、文件已过期、摘要不符、主线移动、权限不足或 API 异常时一律停止。已完成的包不会因记录消失而自动重建。需要改代码时，先重新合入主线并选择未使用的新版本。

```sh
python3 tools/milestone.py start "$VERSION" "$SHA" --repair Windows-x64 --reviewed-run "$RUN_ID"
```

## 回执丢失与误操作

若 GitHub 已收到派发但工具没有拿到回执，流程会因缺少运行 ID 绑定而停止。PetVerse 人工核对运行和预留后，设置 `RUN_ID` 为该运行编号，`LOCK` 为待认领提交的完整 SHA，再执行下方命令。

```sh
python3 tools/milestone.py recover "$RUN_ID" --reservation "$LOCK"
```

恢复只登记未获准入的终态，并关闭该次待认领预留。工具核对唯一申请、主线提交、所有者、运行编号、各次尝试的任务和产物清单。只要进入过打包任务、出现产物或证据矛盾，就会拒绝恢复。恢复本身不会派发新任务。核查完毕后可重新执行原申请。

若误用网页派发且不存在活动或待认领预留，人工核实未获准入后可执行 `python3 tools/milestone.py recover "$RUN_ID"` 单独记录该运行。网页派发和旧任务重跑均不能取得打包权限。核验历史包时，只有后续尝试都能证明未进入打包，才会沿用首次运行的结果。其他版本已结束的跳过或启动失败不会占用当前批次。

## 离线复核

执行 `python3 -B -m unittest discover -s tools/tests -v`。这组[离线用例](../tools/tests/test_milestone.py)模拟 GitHub API、并发认领、异常回执、失败补包、重派和摘要错误，不需要账号、网络、真实档案或分发包。双端运行器与 GitHub 的实际派发、上传将在下一次符合条件的里程碑验证。
