# PetVerse for macOS 0.2.0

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
- 单击抚摸，双击打开本地互动。选择「打招呼」「撒个娇」「讲笑话」获取离线回应。按 Esc、⌘W 或点关闭按钮收起。
- 按住身体拖动，拖高松手会展翅。斜向上快甩能划出弧线，停稳再松手会直落。随时可以抓住它重新拖动。
- 靠近可用区顶边轻放，它会抓住上沿。靠近左边或右边轻放，它会先探头，再一步步爬下。透明区域可以点穿。开启暂停或减弱动效时不贴边。
- 放稳后五分钟内它会留在原处，偶尔张望、拨星星、歇一会儿。右键菜单和菜单栏月亮图标都能让它走几步、切换姿势、暂停自主活动、调整大小与动效、查看手势帮助、找回龙猫或完全退出。
- 正常存档在 `~/Library/Application Support/PetVerse/pet.sqlite3`。应用不联网，不读取其他应用的窗口内容，不需要录屏或辅助功能权限。

## 隔离验证

```sh
app=dist/mac/PetVerse.app/Contents/MacOS/PetVerse
"$app" --self-test dist/mac-selftest
"$app" --smoke-active
"$app" --smoke-idle
```

自测需要本机图形会话，使用临时中文路径数据库，完成或报错后清理。所有事件只派发给自建窗口，不全局注入。窗口命中检测在桌面层下方设置自有对照窗口和隔离窗口，以 WindowServer 的实际命中结果检查透明区和身体。多屏重放使用合成坐标，仍应在真实混合倍率显示器上复核。

测试检查 95 个有效分格、实际触发的 14 个动作、斜抛顶点与落点、静止松手、贴边、爬降、取消拖拽和挂顶。每个贴边分格的原图与镜像均逐像素对比实际绘制和命中。导出的 PNG 来自自有 NSView 的离屏重绘。结果见 `results.json`。运行脚本时可通过 `PV_TEST_OUTPUT` 选择导出目录。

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
