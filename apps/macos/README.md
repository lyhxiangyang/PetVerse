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

## 本机试玩交付（`macos:preview`）

在本机完成构建与验收后，可显式运行 `macos:preview` 将已验过的 `PetVerse.app` 安装到 `~/Applications/PetVerse.app`：

```sh
npx nx run macos:preview
# 指定其他已验收同版 .app 路径
npx nx run macos:preview -- --app /path/to/PetVerse.app
# 仅复核并预览，不改动任何文件
npx nx run macos:preview -- --dry-run
```

- **复用与边界**：不重新编译、不打包 ZIP、不自动发版、无后台守护进程，不影响 `build`/`test`/CI，且在 CI 环境中自动拒绝执行。
- **安装前复核**：检查安全路径（拒绝符号链接与包内符号链接）、`app.petverse.starmoon` 标识、版本、必要运行文件与正式 `starmoon` 素材校验、`codesign --verify --strict` 签名以及隔离 `--self-test`（使用临时目录，不触碰真实领养档案 `~/Library/Application Support/PetVerse/pet.sqlite3`）。
- **安全与幂等**：重复安装同一包不做任何改动；若 `~/Applications/PetVerse.app` 为首次手动安装的同内容已验应用，会直接登记纳入管理而不改动应用文件；绝不覆盖陌生同名文件、符号链接、其他应用、未受管的不同应用或被外部改动的受管应用；禁止自动降级；通过排他锁避免并发覆盖。
- **运行中保护与备份**：检测到目标应用正在运行时，不会强退应用也不会修改其文件，会以退出码 `2` 提示退出后重试。受管升级会在 `~/Library/Application Support/PetVerse-Preview/PetVerse.previous.bak` 保留上一版本备份（非 `.app` 后缀，避免系统注册为第二个应用），替换异常时自动恢复原应用。
- **隔离单元测试**：使用临时目录与模拟验证器运行，不触碰真实应用目录或存档：

```sh
python3 -m unittest -v apps/macos/preview_test.py
```
