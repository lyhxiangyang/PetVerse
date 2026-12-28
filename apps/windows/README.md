# PetVerse Windows 0.3.0

Windows 10 1703 及以上版本、Windows 11，x64。运行包包含 `PetVerse.exe`、同目录下的 `pet_core.dll` 和 `starmoon/`。请整体复制，双击应用即可离线使用。运行时使用系统 GDI+、Win32 公共控件和系统中文字体，无需 Node、Rust、账号或服务。

首次领养可以留空昵称，默认叫「星月」。龙猫坐着、趴着或站着时，把鼠标移到它身上，它会竖耳抬头。悬停不会增加心情、打开对话或抢焦点。单击摸头，双击选择本地互动，按住就能拖动。透明处可点穿。按 Esc 或点「关闭」收起互动。

右键选「沿边走几步」或「小跑几步」可立即体验，地面和足够宽的窗沿都能走动。菜单也能摸头、正面坐下、站立、改名、切换 96/104 点、暂停自主活动、减弱动效、找回、查看帮助和退出。找不到龙猫时，单击任务栏通知区域的龙猫图标，或再次打开应用。档案由共享核心存储在 `%LOCALAPPDATA%\PetVerse\petverse.sqlite3`。

## 表演与击掌

右键打开「表演」，可以选「击掌」「洗脸」「伸懒腰」「打滚」「扇翅膀」或「星星喷嚏」。星月在原地演一次，地面和窗沿都能玩。打开菜单时动画暂停，选好后再开始。想换一招可重新点选，也可以直接拖走星月。如果脚下的窗口消失，它会中断表演并下落。

选「击掌」后，等星月抬起爪子，在约 2.8 秒内单击它的身体，爪边就会冒出星星。点早了就是摸头，没来得及点它会自己收爪，心情不变。双击仍会打开互动，拖动也不会误判成击掌。星月坐着或趴着时，把指针停在它身上约 1.2 秒，它也可能主动邀你击掌。手动或自动发起击掌后，至少等 45 秒，移开指针再移回，才可能再次收到主动邀请。右键仍可随时点选。

暂停自主活动或刚拖放后的五分钟内，仍可从菜单点一场表演，结束后原有的安静状态不变。开启「减弱动效」时，每项只展示一张代表姿势。移到星月身上可以打断张望、玩星星等短暂的自主动作，手动点选的表演会继续。

## 用指针逗星月

等星月正面坐下或清醒地趴着，也可以右键选「坐下来」。松开鼠标键，从同一屏幕上约三个身位外，把指针平稳移到它侧上方一到两个身位处，再晃两下。星月会盯着指针压低身体，朝那一侧跳起伸爪，收爪后落回原位。它不会追着静止指针跳。移到身体上仍是竖耳回应，跃起时也能直接抓住拖走。

想再逗一次，等上次起跳过去约六秒，将指针移到同屏远处再靠近。站立、忙着其他动作、对话、打开菜单、等待双击、按住鼠标键、暂停或减弱动效时不会启动追扑。窗口被盖住、切换前台应用或显示器时会丢弃之前的候选动作。

追扑与动画、窗沿检测共用一个计时器。仅当核心允许且观察到期时，程序才会在本机交互桌面上调用一次 `GetCursorPos`。远处通常每 180 毫秒一次，靠近后约每 60 毫秒一次，忙碌和冷却时不采样。三身位内的位置按当前屏幕缩放换算到逻辑坐标，同屏远处仅向核心报告「已离远」，其他屏幕或不可用时仅清空候选。程序不安装全局输入钩子，不记录轨迹、写入坐标或联网传输。

## 落在窗口上

将普通应用窗口移到屏幕中间，留出窗沿上方的空隙。把龙猫拖到窗沿上方，停稳再松手。脚底比窗沿低一点也可以，轻放时最多容许 8 个逻辑点的偏差。它会落在露出的上沿，跟着窗口移动。缩窄窗口、切换到其他窗口盖住脚下、最小化或关闭窗口后，如果失去支撑，龙猫会继续下落。手动放稳后的五分钟内它不会自己走开，偶尔会趴下、张望或扑星星。

拖高松手会展翅，斜向上快甩能划出弧线。在屏幕可用区的顶边轻放可以挂住，靠左边或右边轻放会先探头，再一步步爬下。暂停自主活动、减弱动效或正在对话时不会触发悬停，也不会主动贴边。

程序按当前显示器工作区和缩放比例换算坐标，保留跨屏窗口的完整矩形。通过 `EnumWindows` 及 DWM 读取前后顺序、可见边框和筛选所需的窗口属性，跳过自身、桌面、任务栏、工具浮层、不可见或已最小化的窗口。最多向核心传递前 256 个相交窗口的标识和几何信息，只存内存。程序不读取其他应用的标题、内容或屏幕像素，无需管理员或辅助功能权限。

松手前立即刷新，飞行中约每 96 毫秒、停在窗沿时约每 200 毫秒复核。地面上不为窗口检测启动计时器。暂停、减弱动效或对话中的静止龙猫在地面上停止动画计时，停在窗沿时仍会跟随支撑窗口。

## 构建和运行

在仓库根目录执行。需要 PowerShell 7、Visual Studio 2022 或更新版本的「使用 C++ 的桌面开发」工作负载（x64 MSVC、Windows 10/11 SDK）、Rust MSVC 工具链和根项目指定的 Node。建议使用 x64 开发者命令行。普通 PowerShell 中脚本也会尝试通过 vswhere 加载当前进程的 x64 编译环境。

```powershell
npm ci
npx nx run windows:build
npx nx run windows:test
npx nx run windows:start
```

Nx 先构建核心并校验资源。也可以直接执行以下命令。

```powershell
cargo build --release -p pet_core
npx nx run assets:verify
pwsh -NoProfile -File apps/windows/build.ps1
pwsh -NoProfile -File apps/windows/test.ps1
pwsh -NoProfile -File apps/windows/start.ps1
```

`build.ps1` 使用 `libs/contracts/pet_core.h`、`target/release/pet_core.dll` 和 `assets/starmoon/`，输出 `dist/win/`。构建时用 Node 标准库将现有的方形 RGBA8 头像打包成 16 到 256 像素的六档应用图标。采用静态 C++ 运行库、UTF-8 源码、Unicode Win32 API 和 Per-Monitor V2 清单。程序按自身绝对路径载入 DLL，核对全部 v1 入口和版本。开发期可将 `PV_EXCHANGE` 指向含正式头文件、`starmoon/` 和可选正式 DLL 的独立交换目录。常规构建不需要该变量。

## 无人值守验证

`test.ps1` 等待 GUI 进程退出，超时 90 秒。每次默认写入新的 `dist/windows-test/<运行编号>/`。要指定输出位置，可执行下列命令。

```powershell
pwsh -NoProfile -File apps/windows/test.ps1 -OutputDirectory 'dist/Windows 体验证据'
```

也可直接调用 `PetVerse.exe --self-test [输出目录]` 或等价的 `--smoke`。成功退出码为 0，运行失败为 1，参数错误为 2。省略目录时证据写入系统临时目录的新子目录。自测分支在访问正常档案之前执行，使用实际 DLL、正式图集和独立的临时中文数据库，结束后移除临时档案。自测不显示窗口、不注册托盘、不抢焦点，不读取真实指针或向系统注入输入。确定性指针坐标与合成消息只交给本进程创建的隐藏窗口。

测试逐格检查 8 列 28 行图集中的 223 个有效分格及其镜像，并检查最后一格全透明。26 个动作均须由实际核心帧触发，覆盖悬停进入与离开、走过静止指针、单击与双击互斥、高低落地、捕获丢失、斜甩顶点与落点、左右贴边、爬降、挂顶、手动放稳后 299 秒内禁止自主走动、聊天和暂停时的静止计时。另测 12 句轮换回复、中文领养与改名、三次重开、默认昵称、设置、找回和退出。

追扑测试按实际唤醒间隔逐步推进，要求完整经过 16 格、667 毫秒后回到原位且心情不变。测试还会检查冷却期间停止采样、跨屏无效点不会冒充离远、同屏离远后再次靠近能向另一侧起跳，以及按下和拖动可以接管动作。`report.json` 中的 `chaseTiles` 应为 16。

表演测试读取程序自己创建的 Win32 二级菜单，核对六项名称、顺序与命令，再用相同的命令处理路径触发实际 DLL。测试要求按顺序看到全部 72 格，验证长悬停与冷却、提前和临近超时的单击、等待判定时随窗移动、无人回应时收爪、双击开对话、暂停时手动表演、减弱动效定格、中途切换和拖走。报告中的 `performanceTiles` 应为 72。

窗口用例在负坐标、150% 缩放的合成工作区内运行，验证窗沿落点、暂停和对话时随窗移动、走动和小跑，以及缩小、表演中被遮挡和移除后的三次下落。自测不枚举真实桌面。`report.json` 记录动作数、分格数、`windowLosses`、`flightTicks`、`flightSamples` 和 `floorSamples`，失败详情见 `failure.txt`。30 张 PNG 来自分层窗口的预乘 BGRA 位图、自有控件的 `WM_PRINTCLIENT` 或与合成场景的叠加，编码后重新解码校验颜色和透明度。独立精灵需保留透明和半透明像素，合成场景另核对实际落点的精灵像素。

0.3.0 本地验证使用 LLVM-MinGW x64 和隔离的 Wine 11，加载实际 DLL 与正式图集。`--self-test` 和 `--smoke` 均通过 26 个动作、223 个分格、16 格追扑和 72 格表演的检查，各导出 30 张 PNG。窗沿用例的 204 个飞行帧共刷新 33 次窗口快照，回到地面后刷新次数为零。数据来自合成场景，实际桌面遮挡、鼠标手感及系统计时精度仍需在 Windows 实机确认。

| 输出 | 检查内容 |
| --- | --- |
| `adoption.png`、`rename.png` | 首次领养与修改昵称 |
| `pet.png`、`pet-150.png` | 96 点常规比例与 104 点、150% 模拟缩放 |
| `pat.png`、`glide.png` | 抚摸反馈与高处展翼 |
| `look.png`、`starplay.png`、`rest.png` | 底边张望、拨星星和休息 |
| `front.png`、`loaf.png`、`hover.png`、`run.png`、`pounce.png` | 正面坐、清醒趴、悬停回应、小跑和扑星星 |
| `chase.png` | 指针靠近触发的跃起伸爪，取自真实追扑动作第 144 格 |
| `highfive.png`、`wash.png`、`yawn.png` | 击掌成功的星星、洗脸、伸懒腰 |
| `roll.png`、`flutter.png`、`sneeze.png` | 原地打滚、扇翅膀、星星喷嚏 |
| `window-landing.png`、`window-moved.png`、`window-occluded.png` | 落到窗沿、跟随移动及被遮挡后下落 |
| `peek-left.png`、`peek-right.png`、`climb.png`、`hang.png` | 两侧探头、沿边爬降和挂顶 |
| `chat.png`、`help.png` | 本地选项、台词和手势帮助 |

## 非 Windows 开发机

交叉编译需 LLVM-MinGW（含 windres），把工具链的 `bin` 放入 PATH。下列命令只编译 Windows x64 GUI 和内嵌测试，不会编译或替换 DLL。若使用 GNU MinGW-w64，可设置 `CXX=x86_64-w64-mingw32-g++` 和相应的 `WINDRES`。

```sh
bash apps/windows/cross-build.sh dist/win-cross
clang++ -std=c++17 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -Ilibs/contracts -DPV_PORTABLE_TEST apps/windows/tests/portable.cpp -o dist/win-cross/input-test
dist/win-cross/input-test
```

上述可移植测试覆盖输入、坐标、气泡定位、像素、窗口几何与排程。在 macOS 上还可以链接共享核心静态库，使用内存档案运行同一组窗口、追扑与表演场景，并要求帧流实际出现 26 个动作。

```sh
cargo build --release -p pet_core
mkdir -p dist/win-cross
clang++ -std=c++17 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -Ilibs/contracts apps/windows/tests/stream/main.cpp target/release/libpet_core.a \
  -liconv -o dist/win-cross/stream
dist/win-cross/stream
```

完整自测需将对应 x64 DLL 和 `starmoon/` 放到交叉编译产物旁并在 Windows 运行。实机复核时，让其他应用保持编辑焦点，检查悬停、单击和透明边角的穿透，再试中文输入法、托盘找回与退出。在不同缩放的屏幕间拖放，分别验证任务栏上方及窗口上沿的落点，并移动、遮挡和最小化支撑窗口。窗口碰撞按矩形处理，异形窗口的透明孔洞无法从边框推断。
