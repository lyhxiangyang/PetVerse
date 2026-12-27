# 首页图片维护

首页使用桌宠自身在隔离档案下导出的 PNG 和共享核心驱动的动作回放。每次发布前按下表核对程序、文案与图片。若界面、手势、动作或角色比例改变，使用同一候选版本重新导出涉及的图片，连同首页说明一并提交。

| 图片 | 自测输出 | 核对内容 |
| --- | --- | --- |
| `starmoon.png` | macOS 的 `pet-pat.png` | 抚摸后的耳朵、金角、尾尖和透明边缘 |
| `adoption-dark.png` | macOS 的 `adoption-dark.png` | 首次领养和名称提示 |
| `interaction.png` | macOS 的 `interaction-with-pet.png` | 双击后完整气泡、回应按钮与龙猫相对位置 |
| `actions.png` | macOS 的 `actions.png` | 浅色和深色背景下的动作顺序 |
| `idle.look.png`、`h.starplay.png`、`idle.rest.png` | macOS 的同名输出 | 张望、拨星、趴卧三种原地小动作 |
| `edge.peek-left.png`、`edge.climb.png`、`edge.hang.png` | macOS 的同名输出 | 半身探头、分步攀爬与双爪挂顶，另核对 `edge.peek-right.png` 镜像 |
| `edges.gif` | 共享核心轨迹与同版图集并排回放 | 分别在左、上、右边缘轻放，检查探头、交替抓握、着地和顶边挂住后的展翅 |
| `windows-adoption.png` | Windows 的 `adoption.png` | Windows 领养页与虚构昵称 |
| `windows-chat.png` | Windows 的 `chat.png` | 互动时是否沿用昵称 |

维护者在对应平台运行 `npm ci` 和 `npm test`。Mac 默认目录为 `dist/mac-selftest/`，Windows 以测试日志输出的 `dist/windows-test/<运行标识>/` 为准。仅选取表中的图片，不上传用户桌面、真实昵称或数据库。

v0.2.0 的 Mac 图片来自当前程序的原生自测。Windows 领养和打招呼沿用 [v0.1.0 完整试玩包](https://github.com/lyhxiangyang/PetVerse/releases/download/v0.1.0/PetVerse-0.1.0-Playtest.zip)内的 `QA/windows/`，由交叉构建的原生应用在 Wine 11 下导出。图中测试昵称均为虚构。

发布时同步更新[项目首页](../../README.md)里的版本号、资源链接、验证环境、签名状态和可用功能。在 GitHub 明暗两种主题下核对图片，检查窄屏时文字可读、图片可缩放或换行。最后用未登录窗口检查 Release 下载入口。
