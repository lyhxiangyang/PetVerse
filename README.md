# 星月龙猫 · macOS 双端实测

同一只星月龙猫、同一份本地动作清单、两个可以独立打开的 Release 应用。A 用 Swift、AppKit 和 SpriteKit，B 用 Tauri 2、Rust 和 PixiJS。项目由本地 Nx 管理。

[离线实测报告](reports/baseline/report.html) 可单独转交，内含原始数据下载。如果预览器不渲染 HTML，可以直接看 [中文报告](reports/baseline/report.md)、[分项统计](reports/baseline/summary.csv)、[同轮差值](reports/baseline/paired.csv)、[逐轮数据](reports/baseline/rounds.csv) 和 [逐秒数据](reports/baseline/intervals.csv)。

若仅收到 HTML，可在页面底部保存证据 ZIP。解压后，在本仓库执行 `python3 tools/report.py <解压目录>` 即可重新生成报告，无需重新启动桌宠。随附基线已通过这项往返校验。

| 静静陪伴 | 呼吸待机 | 追星跳跃 |
|:---:|:---:|:---:|
| ![静止](reports/baseline/verification/native/tile-00.png) | ![眨眼](reports/baseline/verification/tauri/tile-11.png) | ![腾空](reports/baseline/verification/native/tile-36.png) |
| 首帧后停更 | 4 FPS，4 秒一圈 | 24 FPS，2 秒一圈 |

上图来自应用内图形缓冲区。`assets/illustration.mjs` 按参考 H 分部件重新绘制了毛发、双角、月纹、眼睛、脚爪、翅膀和星尾。这套插画用于同条件测试，未附带原参考图。两个应用共用 64 张透明帧，按 8 × 8 排在一张 3072 × 3072 图集中，每帧 384 × 384 px，显示为 192 × 192 pt。

## 在本机运行

有现成产物时，直接打开 `dist/StarMoonNative.app` 或 `dist/StarMoonTauri.app`。两者各自包含所需资源，无需启动开发服务。应用在桌面右下方出现，不占用 Dock。点击播放一次追星，结束后回到原状态。拖动可换位置，右键或按住 Control 点击可切换状态、播放一次、退出。启用系统“减弱动态效果”时，常规启动默认静止。

从源代码构建需要 macOS 和图形登录会话、带 macOS SDK 的 Xcode、Node.js 与 npm、Rust 与 Cargo、Python 3。实测使用 Apple Silicon、macOS 26.7.3、Xcode 27.2、Node 24.13.0、npm 11.6.2、Rust 1.86.0、Python 3.14.3。首次安装需访问 npm 与 crates.io。Cargo 依赖和构建目录仅在项目 `.cache/` 内。无需全局 Nx、Tauri CLI、Python 第三方包或云账户。

```sh
npm ci
npm run build
```

| 操作 | 命令 | Nx target |
|---|---|---|
| 仅生成并检查图集 | `npm run assets` | `assets:generate` |
| 构建两个本地签名的应用 | `npm run build` | `native:build` 和 `tauri:build` |
| 启动 A / B | `npm run native` / `npm run tauri` | `native:start` / `tauri:start` |
| 关闭 A / B | `npm run stop:native` / `npm run stop:tauri` | `native:stop` / `tauri:stop` |
| 检查动作清单、采样校验、CSV 与离线报告内嵌证据 | `npm test` | `bench:test` |
| 两端独立真机核验 | `npm run verify` | `bench:verify` |
| 重建、核验、实测、生成新报告 | `npm run bench` | `bench:measure` |
| 用随附原始数据离线重算报告 | `npm run report` | `bench:report` |

常规启动可传动作标识，例如 `npm run native -- --scene=active` 或 `npm run tauri -- --scene=still`。常规启动第二只 Demo 时会尝试把窗口放在第一只旁边。关闭命令仅匹配本工作区产物的可执行文件路径。直接从 Finder 打开其他位置的副本时，可从副本的右键菜单退出。

构建图为 `assets:generate → {native:build, tauri:build} → bench:{verify, measure}`。npm 入口设置 `NX_DAEMON=false` 和 `NX_NO_CLOUD=true`，所有任务关闭 Nx 结果缓存，启动、停止、核验及测试还显式使用 `--skip-nx-cache`。没有脚手架生成的开发服务器。Cargo 仍可复用已编译的依赖。`package-lock.json` 和 `apps/tauri/Cargo.lock` 锁定版本。

## 复测

1. 先关掉本工作区已打开的 Demo。保持 2× 主屏亮起、桌面可见。避免切屏、锁屏、重编译、密集负载或在应用上方打开其他置顶窗口。工具不修改电源、显示、安全或隐私设置。
2. 运行 `npm run bench`。先做两个应用的交互与像素核验，再按计划逐个启动 Release 包。正式采样中窗口置顶且鼠标穿透，不会因点到桌宠更换场景。保持终端打开约 30 分钟，冷构建另需下载和编译时间。
3. 日志开头列出 `out/results/<UTC时间>/`。打开其中的 `report.html`，或用 `python3 tools/report.py out/results/<UTC时间>` 从证据重新生成统计。基准不会覆盖 `reports/baseline/`。`npm run verify` 的独立核验文件写到 `out/verify-<UTC时间>/`。
4. 若中断，运行两个 `stop` 命令核对退出。启动失败、非 2× 屏、窗口不可见、进程归属不全等均不会以零值填补。发现异常先检查当次终端日志和 `rejected.json`，保留原始证据。系统版本不支持探针时，仍可单独构建、启动两个 Demo。

`tools/probe.c` 用应用独立的资源组和责任 PID 识别由 launchd 启动的辅助进程，不读取屏幕、窗口标题或其他应用的命令行。相关接口含非公开的 macOS 实现，Tauri 透明效果也启用 macOS 私有 API。两端只做本机 ad hoc 签名，没有公证或发布。详细方法、差值和局限见报告。

基线的 `context.jsonl` 是第 14 次启动起额外记录的全机内存压力，仅作背景说明，不参与筛选或汇总。需要对照时可在另一终端用 `sysctl -n kern.memorystatus_vm_pressure_level` 读取同一指标，默认复测不启动这个额外的抽查。要核对本地执行文件，可运行 `shasum -a 256 dist/*.app/Contents/MacOS/*`，与 `reports/baseline/meta.json` 中的 `executables` 比较。其他环境重编译后，二进制摘要可能不同。

## 本地动作定义

`assets/pack.json` 是 v1 源清单。图集生成器写入内容摘要并输出 `out/frames/manifest.json`，同时复制进两个应用。`shared/PetPack.m` 校验并解析它，`shared/PetHost.m` 根据解析出的动作构建原生菜单。Swift 和 PixiJS 各自执行同样的帧序列和节奏。A 从应用资源读取相对路径中的 PNG，B 从 Tauri 内嵌资源读取同一个相对路径，不经过网络。

| 字段 | 约定 |
|---|---|
| `formatVersion`、`petId` | 当前版本为 1，本地宠物标识为 `xingyue` |
| `atlas`、`points`、`pixels`、`columns` | 包内相对 PNG 路径、逻辑边长、像素边长、正方形图集列数 |
| `actions[].id`、`title` | 稳定的语义标识和本地菜单标题。ID 仅用小写字母、数字、短横线、下划线 |
| `actions[].scope` | `common` 使用公共标识，帧映射由当前宠物提供。`pet` 必须指定与当前宠物匹配的 `petId`，访问名为 `petId/id` |
| `frames`、`fps` | 自左上角开始逐行、零基的显式帧号，可跳号、倒序或复用。整数帧率 1–120，单帧可用 0 停更 |
| `interaction` | 点击时播放一次的动作。本包为 `active`。公共 `idle` 必须存在，未知动作和其他宠物的专属标识回退至它 |

加入动作只需扩展清单的 `actions` 并重建，不需要给每个播放器增加分支。核验模式额外传入 [测试夹具](tools/fixtures/actions.json)，真实播放 `xingyue/test-spark` 的非连续序列，并请求 `foreign/test-spark` 与未知标识确认回退。夹具仅在测试时载入，日常运行及正式计量均不启用。当前不含商城、下载、第二只宠物或额外正式动作。
