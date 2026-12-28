# PetVerse Windows 0.2.0

Windows 10 1703 及以上版本、Windows 11，x64。运行包包含 `PetVerse.exe`、同目录下的 `pet_core.dll` 和 `starmoon/`。请整体复制，双击应用即可离线使用。运行时使用系统 GDI+、Win32 公共控件和系统中文字体，无需 Node、Rust、账号或服务。

首次领养可以留空昵称，默认叫「星月」。单击摸头，双击选择本地互动，按住拖动后松手，右键打开菜单。菜单可直接摸头、散步、坐下、站立、改名、切换 96/104 点、暂停自主活动、减弱动效、找回、查看帮助和退出。按 Esc 或点「关闭」收起互动。找不到龙猫时，单击任务栏通知区域的龙猫图标，或再次打开应用。档案由共享核心存储在 `%LOCALAPPDATA%\PetVerse\petverse.sqlite3`。

拖高松手会展翅，斜向上快甩能划出弧线，停稳再松手会直落。在屏幕可用区的顶边轻放可以挂住，靠左边或右边轻放会先探头，再一步步爬下。透明区域可点穿，抓住身体就能重新拖动。手动放稳后的五分钟内它会留在原处，偶尔张望、拨星星或休息。开启暂停或减弱动效时不贴边。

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

也可直接调用 `PetVerse.exe --self-test [输出目录]`。成功退出码为 0，运行失败为 1，参数错误为 2。省略目录时证据写入系统临时目录的新子目录。自测分支在访问正常档案之前执行，使用实际 DLL、正式图集和独立的临时中文数据库，结束后移除临时档案。自测不显示窗口、不注册托盘、不抢焦点，不向系统注入鼠标或键盘输入。合成消息只发给本进程创建的隐藏窗口。

测试覆盖 95 个有效分格及其镜像、实际触发的 14 个动作、12 句轮换回复、单击与双击互斥、高低落地、捕获丢失、斜甩顶点与落点、左右贴边、爬降、挂顶、手动移动后 299 秒内禁止自主走动、聊天和暂停时的静止计时、中文领养与改名、三次重开、默认昵称、设置、找回和退出。结果见 `report.json`，失败详情见 `failure.txt`。PNG 来自提交给分层窗口的预乘 BGRA 位图或自有控件的 `WM_PRINTCLIENT`，编码后重新解码校验透明度、颜色和内容，无桌面截图。

| 输出 | 检查内容 |
| --- | --- |
| `adoption.png`、`rename.png` | 首次领养与修改昵称 |
| `pet.png`、`pet-150.png` | 96 点常规比例与 104 点、150% 模拟缩放 |
| `pat.png`、`glide.png` | 抚摸反馈与高处展翼 |
| `look.png`、`starplay.png`、`rest.png` | 底边张望、拨星星和休息 |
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

可移植测试只覆盖输入判定、屏幕换算、气泡定位和像素运算。完整自测需将对应 x64 DLL 和 `starmoon/` 放到交叉编译产物旁并在 Windows 运行。隐藏窗口测试不能代替实机确认鼠标穿透、输入焦点、托盘、中文输入法和多屏缩放。人工复核时，在其他应用保持编辑焦点，轻点宠物和透明边角，确认键盘焦点未变。在不同缩放的屏幕间拖放，确认落到任务栏上方；再试托盘找回和退出。当前只使用显示器可用区作为地面，尚未实现其他应用的窗口上沿停靠、屏间自主漫步和自由输入聊天。
