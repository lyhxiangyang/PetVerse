# PetVerse for macOS 0.3.0

适用于 Apple Silicon 和 macOS 14 及以上版本。使用 Xcode 或 Command Line Tools 中的 Swift、AppKit、iconutil 和 codesign，在仓库根目录执行以下命令。

```sh
cargo build --release -p pet_core
bash apps/macos/build.sh
bash apps/macos/test.sh --built
open dist/mac/PetVerse.app
```

Nx 提供 `macos:build`、`macos:test` 和 `macos:start`。直接运行 `bash apps/macos/test.sh` 会先重建客户端。应用使用本地 ad hoc 签名，开发机无需登录签名账户。默认构建读取 `libs/contracts/pet_core.h`、`target/release/libpet_core.a` 和 `assets/starmoon/`。仅在分离工作区联调时可通过 `PV_EXCHANGE` 指向同时包含正式头文件、静态库和资源目录的路径。

## 玩法

- 首次启动可以直接领养，昵称留空时使用「星月」。右键「改名」能修改昵称。
- 将鼠标移到星月身上，它会竖耳抬头。移入透明区仍可操作下面的窗口。短时间重复移入只回应一次，悬停不会改变心情、打开互动或切换焦点。
- 单击抚摸，双击打开本地互动。选择「打招呼」「撒个娇」「讲笑话」获取离线回应。按 Esc、⌘W 或点关闭按钮收起。
- 按住身体拖动，拖高松手会展翅。斜向上快甩能划出弧线，停稳再松手会直落。随时可以抓住它重新拖动。
- 让普通应用窗口上方留出足够空间，把星月拖到露出的窗沿上方再松手。它会落到窗沿上，跟随窗口移动。支撑点被遮住、移出可用区，或窗口缩得太窄、最小化、切到其他空间、关闭时，它会继续下落。
- 靠近可用区顶边轻放，它会抓住上沿。靠近左边或右边轻放，它会先探头，再一步步爬下。透明区域可以点穿。开启暂停或减弱动效时不贴边。
- 手动放稳后五分钟内它会留在原处，偶尔趴下、张望、扑星星。想马上试试移动，可以在地面或窗沿右键选择「走几步」或「小跑几步」。坐下或趴着时可以选「站起来」。
- 右键菜单和菜单栏月亮图标还能暂停自主活动、调整大小与动效、查看手势帮助、找回龙猫或完全退出。暂停、减弱动效和打开本地互动期间不会触发悬停回应。
- 正常存档在 `~/Library/Application Support/PetVerse/pet.sqlite3`。应用不联网，不读取其他应用的窗口内容，不需要录屏或辅助功能权限。

## 窗沿与隐私

通过 `CGWindowListCopyWindowInfo` 获取屏幕上按从前到后排列的窗口。只检查窗口编号、所属进程是否为可见普通应用、层级、可见性、透明度和矩形，排除自身、桌面、系统层、隐藏及最小化窗口。向核心传递与当前显示器可用区相交的前 256 个合格窗口的编号与完整矩形，仅在内存使用。无可用信息时清空承托。窗口标题、应用名称、界面内容和屏幕像素都不参与判断。

坐标使用逻辑点。AppKit 的可用区绕主屏上沿翻转一次，Core Graphics 的窗口矩形直接使用原始坐标，保留跨屏部分和负原点。判断基于矩形，带透明留白、圆角或异形边缘的窗口可能出现视觉偏差。

松手前立即刷新，飞行时约每 100 毫秒更新。站在窗沿时约每 250 毫秒检查一次，检测到移动后短暂加快。窗口采样与动画共用一个单次计时器，暂停或聊天时仍能发现支撑丢失。地面上没有额外的窗口采样或唤醒。屏幕休眠时停止计时，恢复或切换空间后重新确认承托。

## 隔离验证

```sh
app=dist/mac/PetVerse.app/Contents/MacOS/PetVerse
"$app" --self-test dist/mac-selftest
"$app" --self-test-windows dist/mac-selftest
"$app" --smoke-active
"$app" --smoke-idle
```

两个自测入口都禁止应用激活，只使用内存或临时中文路径数据库，结束时清理。合成输入只派发给自建窗口。导出的 PNG 来自自有视图的离屏重绘和合成场景，全程不截屏。

- `--self-test` 是现有 Nx 与 CI 入口。多屏和窗沿使用隔离模拟，真实核心处理落脚、行走、跟随、遮挡、缩窄和关闭。原有透明穿透测试仍需 macOS 图形会话，在桌面层下方通过自有对照窗口检查 WindowServer 的命中结果。自测还验证单击、双击、拖动、斜抛、贴边、爬降、挂顶、存档重开与退出。通过 `PV_TEST_OUTPUT` 可指定脚本的输出目录。
- `results.json` 记录实际触发的 19 个动作和 135 个有效分格的检查结果。所有分格均对比正向与镜像下的绘制和命中。运行时实际播放的新动作 95 至 134 格汇总在 `live-actions.png`，单独预览见 `idle.front.png`、`idle.loaf.png`、`touch.hover.png`、`run.edge.png` 和 `h.pounce.png`。合成窗沿示例见 `window-*.png`。
- `--self-test-windows` 是可单独运行的真实 WindowServer 探针，需要本机图形会话。它只接纳当前测试进程创建的两个透明、点击穿透且不激活的普通层窗口，验证前后顺序、落脚、行走、移动、遮挡、缩窄和关闭。另用真实运行循环检查暂停时隐藏窗口会触发下落，落地后停止唤醒。仅将测试结论与计数写入 `windowserver.json`。其他应用、真实混合倍率多屏和真人鼠标手感仍需人工复核。

两个试玩开关均使用独立的内存数据库，50 秒后输出可见性、计时器推进次数、换帧和绘制次数，随后自动退出。`--smoke-active` 将面板放到屏幕外，允许遮挡时继续计时和绘制。`--smoke-idle` 在桌面显示 96 点宠物，沿用正常的遮挡停表逻辑。两种试玩均不会打开真实存档。

## 在本机试玩新版

PetVerse 在本机验收通过后，用 `macos:preview` 将已验证的应用交付到 `~/Applications/PetVerse.app`。默认复用 `dist/mac/PetVerse.app`。这个步骤只在本机执行，独立于 GitHub 分发流程。它不会重新编译、制作 ZIP 或开启后台服务。

```sh
# 预览本机更新
npx nx run macos:preview --args="--dry-run"

# 安装已验收的应用
npx nx run macos:preview

# 也可以指定其他已核验的同版副本
npx nx run macos:preview --args="--app=/path/to/PetVerse.app"
```

安装器会核对应用标识、版本、素材摘要与签名，并用临时档案运行自测。领养档案仍在 `~/Library/Application Support/PetVerse/pet.sqlite3`，安装器不会改动它。

首次遇到已手动安装的同名应用，只有内容完全一致才会登记。相同内容会跳过更新。遇到陌生应用、符号链接、意外改动或降级时，安装器会停止。星月正在运行时先保留当前版本，正常退出后再执行更新。

升级成功后，上一版备份位于 `~/Library/Application Support/PetVerse-Preview/PetVerse.previous.bak`。替换失败时安装器会尝试恢复。若恢复也失败，按错误提示保留旧应用的路径，核对后再处理。

用 `python3 -B -m unittest -v apps/macos/preview_test.py` 运行临时目录内的安装测试。
