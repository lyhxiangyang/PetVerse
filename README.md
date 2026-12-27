<p align="center">
  <img src="docs/images/starmoon.png" width="116" alt="星月龙猫被摸头后眯起眼睛，翘起星星尾巴">
</p>

<h1 align="center">PetVerse · 星月龙猫</h1>

<p align="center">
  <strong>借我一小块桌面，陪你一起看月亮吧。</strong><br>
  甩一甩，它能飞。轻轻放在桌边，它会和你捉迷藏。离线可玩，无需账号或 API Key。
</p>

<p align="center">
  <a href="https://github.com/lyhxiangyang/PetVerse/releases/latest"><strong>下载试玩版</strong></a>　·　
  <a href="https://github.com/lyhxiangyang/PetVerse/actions/workflows/desktop.yml">最新构建</a>　·　
  <a href="LICENSE">许可条款</a>　·　
  <a href="https://github.com/lyhxiangyang/PetVerse/issues/new?title=商业授权咨询">商业授权咨询</a>
</p>

> **个人免费试玩官方原版。** 未经书面许可禁止二次开发、改版分发及素材复用，商业使用须事先签约并付费。公开仓库未授予开源许可。

## 四种新玩法

<p align="center">
  <img src="docs/images/idle.look.png" width="96" alt="星月站在底边，抬头张望">
  <img src="docs/images/h.starplay.png" width="96" alt="星月用爪子拨弄尾巴上的星星">
  <img src="docs/images/idle.rest.png" width="96" alt="星月清醒地趴在自己的爪子上">
  <img src="docs/images/edge.peek-left.png" width="96" alt="星月藏起半个身子，从左侧探头">
  <img src="docs/images/edge.climb.png" width="96" alt="星月交替伸爪沿侧边往下爬">
  <img src="docs/images/edge.hang.png" width="96" alt="星月两爪抓住顶边，旁边亮起两颗小星星">
</p>

| 在哪儿玩 | 你来试试 | 星月的反应 |
| --- | --- | --- |
| 空中 | 向斜上方一甩，手还在动时松开鼠标 | 沿抛物线先升再降，横向最多一个身位。停稳后从空中轻放则直落。 |
| 底边 | 放稳后等几秒 | 它会张望、拨弄星尾或趴下休息。被你挪开后，5 分钟内只在原地活动。 |
| 左右两侧 | 拖到侧边中段，停一下再松手 | 它会藏起一部分身体，探头看你约 2 秒。下方空间足够时，它会一阶一阶往下爬。 |
| 顶边 | 轻放在屏幕可用区最上方 | 它会伸爪抓住顶边，闪出星光，挂约 4 秒再松爪。 |

贴边时让星月的外框距屏幕可用区边缘不超过 10 个逻辑点。角落优先挂顶。随时可以抓住看得见的身体把它抱回来。暂停自主活动、减弱动效或打开互动气泡时，贴边玩法会暂时关闭。

<details>
<summary>看动图 · 星月怎样在边缘捉迷藏</summary>

<p align="center">
  <img src="docs/images/edges.gif" width="480" alt="左、右两侧的星月分别探头爬下，中间的星月抓住顶边，再展翅落地">
</p>

三段动作并排回放，方便对照两侧的爪子和顶边的星光。试玩时桌面上只有一只星月。

</details>

## 第一次见面

给它取个名字，或留空叫它「星月」。平时它只占桌面一小角，身边没有常驻按钮。想听它说话，就双击它。

<p align="center">
  <img src="docs/images/adoption-dark.png" width="236" alt="macOS 深色领养界面，可以填写昵称，也可以直接领养星月龙猫">
  　
  <img src="docs/images/interaction.png" width="367" alt="双击后的本地互动气泡，星月说它咬了一口月亮，月牙就出现了">
</p>

<p align="center"><sub>macOS 试玩版原生程序导出 · 领养与本地互动</sub></p>

| 想做什么 | 试试这个动作 |
| --- | --- |
| 摸摸它 | 单击身体，它会眯眼蹭蹭你。 |
| 挪开它 | 按住身体拖动，再松开。想点下方的按钮，移开星月后再点一次。 |
| 陪它聊两句 | 双击后选「打招呼」「撒个娇」或「讲笑话」。按 Esc 收起气泡。 |
| 让它安静一会儿 | 右键选「暂停自主活动」。同一菜单还能改名、调整大小、减弱动效或退出。 |

<details>
<summary>看看 Windows 版的领养和打招呼</summary>

<p align="center">
  <img src="docs/images/windows-adoption.png" width="248" alt="Windows 领养卡中给宠物取名为小星团">
  　
  <img src="docs/images/windows-chat.png" width="340" alt="Windows 互动气泡中，小星团用新昵称打招呼">
</p>

这两张图取自 v0.1.0 的 Windows 客户端，运行于 Wine 11 兼容环境，使用测试昵称「小星团」。

</details>

## 14 个动作，95 帧动画

![星月在浅色和深色背景下的十四个动作，含站立、坐下、散步、被抚摸、被拎起、下落、展翼、落地、张望、拨星、趴卧、探头、攀爬和挂顶](docs/images/actions.png)

浅色一排为默认的 96 × 96 逻辑点，深色一排为可选的 104 × 104。想先看运动效果，下载[桌边剧场预览包](https://github.com/lyhxiangyang/PetVerse/releases/download/v0.2.0/PetVerse-0.2.0-Guide.zip)，完整解压后打开 `星月的桌边剧场.html`。回放使用真实动作帧和程序轨迹，桌面背景为示意，底边片段省去了等待时间。

## 下载与启动

| v0.2.0 试玩版 | 启动方法 |
| --- | --- |
| [macOS 14+ · Apple Silicon](https://github.com/lyhxiangyang/PetVerse/releases/download/v0.2.0/PetVerse-0.2.0-macOS-arm64.zip) | 解压后打开 `PetVerse.app`。应用采用临时签名，未经公证。 |
| [Windows · x64](https://github.com/lyhxiangyang/PetVerse/releases/download/v0.2.0/PetVerse-0.2.0-Windows-x64.zip) | 完整解压后双击 `PetVerse.exe`。请保留同目录的 `pet_core.dll` 和 `starmoon`。程序未做发行签名。 |

[发布说明和校验值](https://github.com/lyhxiangyang/PetVerse/releases/tag/v0.2.0)中列出了验证范围。系统可能限制运行，请保留系统安全设置。想体验新提交，可登录 GitHub，按[构建下载指南](docs/ci.md)从最近一次成功运行下载对应平台的 ZIP。

**找不到星月了？** 点 Mac 菜单栏的月亮或 Windows 通知区域的龙猫图标，也可以重新打开应用。昵称和互动状态保存在本机，两台电脑各自领养。

**这版能做什么？** 星月在屏幕可用区的四条边活动，双击可听 12 句本地预设回应。停靠应用窗口上沿、成长、模型自由对话和长期记忆仍在规划中。

## 授权与维护

[专有许可](LICENSE)保留适用法律和 GitHub 服务条款授予的权利。[第三方组件](THIRD_PARTY_NOTICES.md)遵循各自许可。咨询商业授权可提交[公开 Issue](https://github.com/lyhxiangyang/PetVerse/issues/new?title=商业授权咨询)，只需简述用途，请勿填写联系方式或保密信息。

[macOS 客户端](apps/macos/README.md) · [Windows 客户端](apps/windows/README.md) · [美术与动作](assets/README.md) · [更新首页图片](docs/images/README.md)

<details>
<summary>展开查看本地构建、Nx 命令与 Rust 接口</summary>

### 构建和运行

以下为项目维护者和已获相应授权者提供复现说明。构建步骤本身不授予二次开发或分发权。

从仓库根目录执行。准备 Node.js 22.12+（22.x）或 24.x、npm 和 Rust 1.86.0。首次安装与编译需要下载已锁定的依赖。运行成品无需 Node.js 或 Rust。

| 平台 | 本机工具 | 构建产物 |
| --- | --- | --- |
| macOS 14+，Apple Silicon | Xcode 或命令行工具，含 Swift、Clang | `dist/mac/PetVerse.app`，本地临时签名 |
| Windows x64 | Visual Studio 2022 C++ 桌面开发工具、Windows SDK、PowerShell 7、MSVC x64 Rust 工具链，在 x64 开发者终端执行 | `dist/win/PetVerse.exe`，保留同目录的 `pet_core.dll` 和 `starmoon/` |

```sh
npm ci
npm run build
npm test
npm start
```

Nx 按当前主机选择客户端。构建先编译核心并核验素材，测试只运行共享用例与本机应用用例。也可以按模块执行。

| 目的 | 命令 |
| --- | --- |
| 共享核心 | `npm run build:core`、`npm run test:core` |
| 素材校验 | `npm run verify:assets` |
| macOS | `npm run build:macos`、`npm run test:macos`、`npm run start:macos` |
| Windows | `npm run build:windows`、`npm run test:windows`、`npm run start:windows` |

### 共享核心

`cargo build --locked --release -p pet_core` 生成 `target/release/libpet_core.a` 或 `target/release/pet_core.dll`。macOS 静态链接带上 `-liconv`，最低部署版本由 `.cargo/config.toml` 设为 14.0。SQLite 随核心编译，无需单独安装。档案由原生端提供本地路径，保存唯一身份、领养时间、随机种子、昵称、心情、习惯及暂停、尺寸、减弱动效设置。改名保留原身份。

接口见 [pet_core.h](libs/contracts/pet_core.h)。同一会话串行调用，以绝对逻辑点传入可用区和拖动位置。宿主采样松手前约 100 毫秒的二维速度，向右、向下为正，停稳时传零。通过 `pv_release_2d` 松手。事件后调用 `pv_step` 取帧，增量时间用毫秒。`next_ms` 为零时等下一次事件，休眠恢复后重新同步屏幕。

`cargo test --locked -p pet_core` 检查合成轨迹、档案升级和动作契约。存在 `assets/starmoon/` 时还会逐项比对实际清单。`npm run test:core` 另用 C 程序链接发布库，检查 ABI、14 个动作和本地回复。原生打包始终需要真实素材。

</details>
