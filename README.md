<p align="center">
  <img src="docs/images/starmoon.png" width="116" alt="星月龙猫被摸头后眯起眼睛，翘起星星尾巴">
</p>

<h1 align="center">PetVerse · 星月龙猫</h1>

<p align="center">
  <strong>借我一小块桌面，陪你一起看月亮吧。</strong><br>
  在爪边轻晃鼠标，星月会伸爪试探。往高处一挑，它就追着光标扑过来。斜甩松手，它会展翼滑翔。离线可玩，无需账号或 API Key。
</p>

<p align="center">
  <a href="https://github.com/lyhxiangyang/PetVerse/releases/latest"><strong>下载试玩版</strong></a>　·　
  <a href="docs/ci.md">检查与发版说明</a>　·　
  <a href="LICENSE">许可条款</a>　·　
  <a href="https://github.com/lyhxiangyang/PetVerse/issues/new?title=商业授权咨询">商业授权咨询</a>
</p>

> **个人免费试玩官方原版。** 未经书面许可禁止二次开发、改版分发及素材复用，商业使用须事先签约并付费。公开仓库未授予开源许可。

## 星月，接招！ · v0.5.0

等星月坐稳，松开鼠标按键。试着把光标当成逗猫棒。

| 试试这样逗它 | 看星月怎么接 |
| --- | --- |
| 在爪边轻轻来回晃 | 它会压低身子、摆动尾巴，再伸爪拨一拨。 |
| 贴地隔两个身位晃一下，再朝斜上方挑 | 它会迈开腿追，蹬地跃起，落在靠近光标的新位置。 |
| 在它旁边约三个身位处向上挑 | 给它留点起跳空间。默认大小下，光标在侧面 256 点处上挑，星月能扑出约 194 点。最远能扑约 224 点。 |
| 画大弧线引它掉头，随后停住 | 它能转身再追。停住后让它收好爪子，不用把鼠标移出屏幕才能再玩。 |

<p align="center">
  <img src="docs/images/chase.gif" width="680" alt="星月先贴地追着鼠标跑，向上跳起，再随左右移动的光标转身连扑">
</p>

### 站在窗角，扑空了怎么办？

找一扇上方和侧面都留有空位的普通窗口。把星月放在左上角，在窗口左侧向上挑，右上角则往右侧引。它扑出窗沿后会伸爪、展翼，顺势滑到底边。如果下方有一段露出来、足够站稳的窗沿，它就在那里落脚。

<p align="center">
  <img src="docs/images/miss.gif" width="680" alt="同样从左窗角向外扑，第一回星月滑落到底边，第二回在下层窗口站稳">
</p>

前面的窗口挡住去路、已经靠到屏幕边界，或头顶空间不足时，星月会收短动作或留在原地伸爪。刚手动挪过它的五分钟内也能逗它玩，追逗不会重新开始这五分钟。暂停自主活动、打开互动气泡或开启减弱动效时暂停追逐。

动画依据程序算出的轨迹绘制，指针和空白窗口为演示。下载前请到[正式发布页](https://github.com/lyhxiangyang/PetVerse/releases/latest)核对版本。

<details>
<summary>半速看星月怎样从趴卧起身、举爪击掌</summary>

<p align="center">
  <img src="docs/images/transition.gif" width="640" alt="半速对照。左边 0.4.0 直接趴下，举爪前短暂趴回去。右边 0.4.1 先伸前爪再伏低，起身后坐稳接住击掌。">
</p>

两段回放用相同的模拟操作。0.5.0 保留了右侧的起身和转身姿势。勾选减弱动效后会跳过中间姿势。

</details>

### 小手出现时，试试摸不同的地方

鼠标碰到星月时会变成小手，移到透明处就能直接操作下面的窗口。等它正面坐好，单击想摸的部位。

| 摸摸这里 | 头顶和耳朵 | 脸颊和鼻尖 | 肚皮 | 小翅膀 | 脚垫和前爪 |
| --- | --- | --- | --- | --- | --- |
| 星月会 | 眯眼蹭蹭 | 打出星星喷嚏 | 翻身打滚 | 扇翅膀 | 伸爪轻拨 |

趴着时它藏起了肚皮，下巴底下露出的是前爪。想看翻肚皮，等它坐起来，或右键选「表演 → 打滚」。[看五个部位的触摸回放](docs/images/zones.gif)

<p align="center">
  <img src="docs/images/idle.front.png" width="96" alt="正面坐着，露出两只脚掌">
  <img src="docs/images/idle.loaf.png" width="96" alt="面向你趴下，把下巴放在爪子上">
  <img src="docs/images/touch.hover.png" width="96" alt="星月好奇地抬头看你">
  <img src="docs/images/h.pounce.png" width="96" alt="星月跳起扑向一颗星">
  <img src="docs/images/run.edge.png" width="96" alt="星月伸展身体向前跑">
</p>

### 伸出小爪子，等你击掌

让指针在星月身上停一会儿。它抬头后，有时会举起小爪子。趁它还举着，单击身体就能拍出星星。它会等你约 2.8 秒，没接住就轻轻收爪。双击依然打开对话，按住依然能把它抱走。

右键点星月，打开 **「表演」** 就能选一个节目。除了击掌，另外五种小动作平时也会自己出现。它会避开刚表演过的两种，给你换换花样。

<p align="center">
  <img src="docs/images/show.gif" width="640" alt="星月依次伸爪击掌、抹脸、伸懒腰、打滚、扇翅膀和打出一个带星光的喷嚏">
</p>

暂停自主活动时仍可以手动点播。开启「减弱动效」后，星月用一张关键姿势回应。

### 留一段窗沿给它

打开一个比星月宽的普通窗口，给上方留出一个身位。把星月拖到窗沿上方，手停稳再松开。它会落到露出来的上沿，后面窗口没被遮住的那一段也能站。试试右键让它走几步，再拖动窗口。

<p align="center">
  <img src="docs/images/window.gif" width="640" alt="星月落到窗口上沿开始散步，随窗口一起移动，窗口关闭后向下飘落">
</p>

- **窗沿被挡住**时，它会先在同一扇窗上左右一个身位内找空位。找不到位置、窗口被最小化或关闭时，它会落到下方的窗沿或桌面。
- **你刚挪过它**，它会暂停自主走跑 5 分钟。这期间用鼠标逗它，仍可以引它往前扑。想马上看它跑，右键选「小跑几步」。安静期结束后，它会在底边或能站稳的窗沿自主散步、偶尔小跑。

### 让星月飞一段

同一处松手，先慢后快和先快后慢，会飞出不同的弧线。试着向斜上方甩，**手还在动时松开**。星月会借着惯性上升，到了最高处展开翅膀，缓缓滑下来。停稳再松手就会直落。

<p align="center">
  <img src="docs/images/toss.gif" width="640" alt="从同一位置向右上方轻甩、中速甩和快甩，依次横移约 122、289 和 362 个逻辑点">
</p>

在半空靠近左右边缘试一次。星月撞到侧边且下面还有至少半个身位时，会立刻抓稳，像下楼梯一样一阶一阶往下爬。若先遇到足够宽的可见窗沿，就在那里收翅落脚。靠近底边时会顺势落地。[看滑翔接下爬](docs/images/catch.gif)

| 在哪儿玩 | 你来试试 | 星月的反应 |
| --- | --- | --- |
| 空中 | 斜向上甩，手还在动时松开 | 先升后降，空旷处横向最多飞出五个身位。碰到屏幕边缘或可落脚的窗沿时，距离会缩短。 |
| 底边 | 刚打开时留它自己玩一会儿 | 它会正面坐着或趴着，偶尔张望、拨星、跳起来扑星，散步后转回正面。 |
| 左右两侧 | 拖到侧边中段，停一下再松手 | 藏起半个身子，探头看你约 2 秒。下方空间足够时，一阶一阶往下爬。 |
| 顶边 | 轻放在屏幕可用区最上方 | 伸爪抓住顶边，闪出星光，挂约 4 秒再松爪。 |

贴边时让星月的外框距屏幕可用区边缘不超过 10 个逻辑点。角落优先挂顶。随时可以抓住看得见的身体把它抱回来。暂停自主活动、减弱动效或打开互动气泡时，追扑和贴边玩法会暂时关闭。

<details>
<summary>看动图 · 星月怎样在边缘捉迷藏</summary>

<p align="center">
  <img src="docs/images/edges.gif" width="510" alt="左、右两侧的星月分别探头爬下，中间的星月抓住顶边，再展翅落地">
</p>

三段动作并排回放。试玩时桌面上只有一只星月。

</details>

动图使用星月的动作帧和本地核心算出的轨迹。背景、指针、标注和窗口是演示场景。

## 第一次见面

给它取个名字，或留空叫它「星月」。平时它只占桌面一小角，身边没有常驻按钮。想听它说话，就双击它。

<p align="center">
  <img src="docs/images/adoption-dark.png" width="236" alt="macOS 深色领养界面，可以填写昵称，也可以直接领养星月龙猫">
  　
  <img src="docs/images/interaction.png" width="367" alt="双击后的本地互动气泡，星月说它咬了一口月亮，月牙就出现了">
</p>

<p align="center"><sub>macOS 试玩版原生程序导出 · 领养与本地互动</sub></p>

| 想做什么 | 试试这个动作 |
| --- | --- |
| 摸摸它 | 单击耳朵，它会眯眼蹭蹭你。 |
| 挪开它 | 按住身体拖动，再松开。想点下方的按钮，移开星月后再点一次。 |
| 陪它聊两句 | 双击后选「打招呼」「撒个娇」或「讲笑话」。按 Esc 收起气泡。 |
| 让它安静一会儿 | 右键选「暂停自主活动」。同一菜单还能改名、调整大小、减弱动效或退出。 |

<details>
<summary>看看 Windows 版的领养和打招呼</summary>

<p align="center">
  <img src="docs/images/windows-adoption.png" width="248" alt="Windows 领养卡中给宠物取名为小星团">
  　
  <img src="docs/images/windows-chat.png" width="340" alt="Windows 互动气泡中，小星团用新昵称打招呼">
</p>

这两张图来自 Windows x64 客户端在 Wine 11 下的自测，使用测试昵称「小星团」。

</details>

## 26 个动作和 16 张过渡姿势

![星月的二十六个动作对照，含正面坐趴、单爪轻拨、悬停抬头、向前追扑和六种表演](docs/images/actions.png)

浅色一排为默认的 96 × 96 逻辑点，深色一排为可选的 104 × 104。点击图片可放大。223 帧动作共用 216 个图格。另外 16 格用于坐趴、转身、伏低摆尾和扑空伸爪，整张图集共 232 格。更多手势与边界情况见[桌面试玩清单](docs/desktop-playtest.md)。

## 下载与启动

| 正式试玩版 | 启动方法 |
| --- | --- |
| [macOS 14+ · Apple Silicon](https://github.com/lyhxiangyang/PetVerse/releases/latest) | 下载文件名中含 `macOS-arm64` 的 ZIP，解压后打开 `PetVerse.app`。应用采用临时签名，未经公证。 |
| [Windows · x64](https://github.com/lyhxiangyang/PetVerse/releases/latest) | 下载文件名中含 `Windows-x64` 的 ZIP，完整解压后双击 `PetVerse.exe`。请保留同目录的 `pet_core.dll` 和 `starmoon`。程序未做发行签名。 |

在[正式发布页](https://github.com/lyhxiangyang/PetVerse/releases/latest)核对版本、验证范围和 `SHA256SUMS`。系统可能限制运行，请保留系统安全设置。平时提交只做检查，达到重要里程碑并通过双端验收后才提供新版下载。

**找不到星月了？** 点 Mac 菜单栏的月亮或 Windows 通知区域的龙猫图标，也可以重新打开应用。昵称和互动状态保存在本机，两台电脑各自领养。

**星月怎样判断你在逗它？** 为了接住它和陪你玩，客户端会在本机判断指针位置，以及普通窗口的位置、大小和前后顺序。追玩只用同一屏幕、四个身位内的短时指针位置。它不截屏，不保存窗口标题或指针轨迹，不把这些信息传到网上。窗口按矩形估算，圆角、异形或透明窗口可能有偏差。无法得到可用窗沿时仍可在桌面底边玩。

这个版本有 12 句本地预设回应。成长、模型自由对话和长期记忆仍在规划中。下载前请核对正式发布页的版本号。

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
| 本机试玩交付 | 验收后运行 `npx nx run macos:preview`，详见 [Mac 安装与更新](apps/macos/README.md)。 |
| Windows | `npm run build:windows`、`npm run test:windows`、`npm run start:windows` |

### 共享核心

`cargo build --locked --release -p pet_core` 生成 `target/release/libpet_core.a` 或 `target/release/pet_core.dll`。macOS 静态链接带上 `-liconv`，最低部署版本由 `.cargo/config.toml` 设为 14.0。SQLite 随核心编译，无需单独安装。档案由原生端提供本地路径，保存唯一身份、领养时间、随机种子、昵称、心情、习惯及暂停、尺寸、减弱动效设置。改名保留原身份。

接口见 [pet_core.h](libs/contracts/pet_core.h)。同一会话串行调用，以绝对逻辑点传入可用区和拖动位置。宿主按松手前 48 毫秒的指针位置差计算双轴速度，短甩用实际有效跨度。向右、向下为正，停稳 50 毫秒传零。通过 `pv_release_2d` 松手。`pv_windows` 提交前后有序的窗口矩形，`pv_support` 返回当前落脚窗口。`pv_pointer_delay` 给出下次指针观察的间隔，返回 0 时停止观察。通过 `pv_pointer` 区分靠近、明确离远与暂时不可用。按下时用 `pv_touch_event` 记住部位，确认单击后再响应。事件后调用 `pv_step` 取帧，增量时间用毫秒。读取像素前按 `pv_physical_tile` 映射图格。详见[交互契约与回放用例](libs/contracts/POINTER.md)。`next_ms` 为零时等下一次事件，休眠恢复后重新同步屏幕。

`cargo test --locked -p pet_core` 检查合成轨迹、档案升级和动作契约。存在 `assets/starmoon/` 时还会逐项比对实际清单。`npm run test:core` 另用 C 程序链接发布库，检查 ABI、26 个动作和本地回复。原生打包始终需要真实素材。

</details>
