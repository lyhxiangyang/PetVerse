# 首页图片维护

首页使用隔离测试档案下的程序导出图及共享核心驱动的动作回放。每次发布前按下表核对程序、文案与图片。若界面、手势、动作或角色比例改变，使用同一候选版本重新导出涉及的图片，连同首页说明一并提交。

| 图片 | 自测输出 | 核对内容 |
| --- | --- | --- |
| `starmoon.png` | macOS 的 `pet-pat.png` | 抚摸后的耳朵、金角、尾尖和透明边缘 |
| `adoption-dark.png` | macOS 的 `adoption-dark.png` | 首次领养和名称提示 |
| `interaction.png` | macOS 的 `interaction-with-pet.png` | 双击后完整气泡、回应按钮与龙猫相对位置 |
| `actions.png` | macOS 的 `actions.png` | 浅色和深色背景下的动作顺序 |
| `idle.front.png`、`idle.loaf.png`、`touch.hover.png`、`h.pounce.png`、`run.edge.png` | macOS 的同名输出 | 正面坐趴、抬头、扑星和奔跑剪影 |
| `chase.gif` | 核心追扑回放 | 从正面坐姿开始，指针从右上与左上先后靠近，两次之间略过冷却时间，检查朝向、压身、伸爪和原地收爪 |
| `window.gif` | 核心窗沿回放 | 同一窗口先接住星月，走动后移动窗口，关闭后星月落到底边 |
| `toss.gif` | 核心斜抛回放 | 检查从底部斜上甩后腾空、横移和落地，示意点只标记已飞过的轨迹 |
| `idle.look.png`、`h.starplay.png`、`idle.rest.png` | macOS 的同名输出 | 张望、拨星、趴卧三种原地小动作 |
| `edge.peek-left.png`、`edge.climb.png`、`edge.hang.png` | macOS 的同名输出 | 半身探头、分步攀爬与双爪挂顶，另核对 `edge.peek-right.png` 镜像 |
| `edges.gif` | 共享核心轨迹与同版图集并排回放 | 分别在左、上、右边缘轻放，检查探头、交替抓握、着地和顶边挂住后的展翅 |
| `windows-adoption.png` | Windows 的 `adoption.png` | Windows 领养页与虚构昵称 |
| `windows-chat.png` | Windows 的 `chat.png` | 互动时是否沿用昵称 |

维护者在对应平台运行 `npm ci` 和 `npm test`。Mac 默认目录为 `dist/mac-selftest/`，Windows 以测试日志输出的 `dist/windows-test/<运行标识>/` 为准。仅选取表中的图片，不上传用户桌面、真实昵称或数据库。

v0.3.0 的 Mac 图片来自原生自测，Windows 图片来自 x64 客户端在 Wine 11 下的自测。图中昵称均为虚构。回放按 `pv_step` 的坐标、朝向和格号从同版图集取帧，桌面场景由程序绘制。用 640 × 300 逻辑点、96 点角色、每 20 毫秒一次的模拟时钟。每隔一帧取样，输出每秒 25 帧的 GIF。

复核时可用以下固定场景重建轨迹。

- 斜抛时把视图左上角放在 (72, 204)，以 (640, −640) 点/秒松开。400 毫秒后到 (272, 76)，800 毫秒后落在 (472, 204)。
- 窗口示例上沿起点为 (82, 192)，宽 420。星月从 (323, 18) 松开。落稳后给出行走命令，窗口再移到 (140, 161)，最后清空窗口列表。
- 追扑使用左右镜像的[近距离指针输入](../../libs/contracts/POINTER.md)，检查伸爪方向、收回位置和间隔。勿把光标、虚线或演示窗口做进角色图格。

发布时同步更新[项目首页](../../README.md)里的版本号、资源链接、验证环境、签名状态和可用功能。在 GitHub 明暗两种主题下核对图片，检查窄屏时文字可读、图片可缩放或换行。最后用未登录窗口检查 Release 下载入口。
