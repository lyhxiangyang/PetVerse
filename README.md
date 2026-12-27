# PetVerse · 星月龙猫 0.1.0

**[下载官方试玩版](https://github.com/lyhxiangyang/PetVerse/releases) · [专有许可](LICENSE) · [商业授权咨询](https://github.com/lyhxiangyang/PetVerse/issues/new?title=商业授权咨询)**

个人非商业试玩官方原版免费。未经书面许可，禁止二次开发、改版分发和提取素材复用。**商业使用须事先签订书面协议并付费。** 仓库公开供查看，未授予开源许可。法定权利、GitHub 服务条款授予的平台权利和[第三方组件许可](THIRD_PARTY_NOTICES.md)不受影响。

本仓库的 Issue 公开可见。咨询授权时请只说明用途，不要提交个人联系方式或保密资料。

一只留在桌面边缘的离线小龙猫。初次领养可填写昵称，留空就叫「星月」。单击抚摸，按住拖动，双击打开本地互动，右键查看帮助、改名、设置或退出。拖高后会展翼，轻放会直落，快甩最多横移一个身位。手动放稳后的五分钟内，它会留在原处，仍可请它走几步。

本版以屏幕可用区底边为地面，提供站、坐、走、抚摸、拎起、下落、展翼和落地八个动作。三类按钮轮换显示内置中文台词。应用不需要账号、密钥、网络或后台服务。窗口上沿停靠、成长和自由聊天留给后续版本。

## 构建和运行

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

## 共享核心

`cargo build --locked --release -p pet_core` 生成 `target/release/libpet_core.a` 或 `target/release/pet_core.dll`。macOS 静态链接带上 `-liconv`，最低部署版本由 `.cargo/config.toml` 设为 14.0。SQLite 随核心编译，无需单独安装。档案由原生端提供本地路径，保存唯一身份、领养时间、随机种子、昵称、心情、习惯及暂停、尺寸、减弱动效设置。改名保留原身份。

接口见 [pet_core.h](libs/contracts/pet_core.h)。同一会话串行调用，以绝对逻辑点传入可用区和拖动位置。宿主采样松手前约 100 毫秒的水平速度，停稳时传零。事件后调用 `pv_step` 取帧，增量时间用毫秒。`next_ms` 为零时等下一次事件，休眠恢复后重新同步屏幕。

`cargo test --locked -p pet_core` 检查合成轨迹、档案升级和动作契约。存在 `assets/starmoon/` 时还会逐项比对实际清单。`npm run test:core` 另用 C 程序链接发布库，检查 ABI、八动作和本地回复。原生打包始终需要真实素材。
