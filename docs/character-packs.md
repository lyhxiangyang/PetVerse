# 为一个角色增加动作

一个角色占一个本地目录。把触摸位置、菜单和日常小动作写成事件，给每个事件绑定一段动画。改动只放在这个目录内。应用在打开角色时读取一次，重启预览就能看到变化。

这个流程供项目维护者和获得书面授权的内容作者使用。角色素材和代码受[项目许可](../LICENSE)保护。本版只提供星月龙猫。下面在星月包的临时副本中练习，关掉预览即可回到原来的星月。

## 从一个已有反应读起

打开[星月清单](../assets/starmoon/manifest.json)，沿着一次点击可以找到三层定义。

| 位置 | 用途 | 星月的例子 |
| --- | --- | --- |
| `zones.front` | 当前画面上的哪个区域被点中 | 脸部区域声明 `touch.face` |
| `events` | 这个事件触发什么动作 | `touch.face` 指向 `h.sneeze` |
| `actions` | 这个动作怎么播放 | 从 195 到 206 共 12 帧，每秒 12 帧，减弱动效时显示 201 |

应用先核对可见像素，核心负责把按下位置换算回原画方向。只有确认单击才播放该动作。双击和拖动会取消待定点击。区域按声明顺序命中，过渡期间没有稳定分区时按普通抚摸处理。

## 只改清单，加一个「挥挥爪」

先把 `assets/starmoon` 目录复制到仓库外的临时位置，目录名用 `wave`。保持原有 `id` 和两张 PNG 不变。下面的四步都在这个副本的 `manifest.json` 内完成。

**1. 写序列帧。** 在 `actions` 数组末尾添加以下对象。复用原本的举爪姿势，中间往复两次。每一拍的时长单位是毫秒。

```json
{
  "id": "hello.wave",
  "frames": [135, 136, 137, 138, 139, 140, 139, 138, 139, 140, 139, 138, 137, 136, 135],
  "ms": [75, 65, 60, 55, 60, 125, 65, 90, 65, 150, 65, 55, 60, 65, 75],
  "reduced": 140
}
```

**2. 绑定事件。** 在 `events` 对象中增加 `"custom.wave": "hello.wave"`。预览会把它解析为一段普通表演。虽然复用了举爪画面，挥爪时不会进入等待击掌状态。

**3. 选择入口。** 以下内容均为追加到对应数组的一项。先只做菜单也可以。

| 入口 | 添加内容 |
| --- | --- |
| `manual` | `{"label":"挥挥爪","event":"custom.wave"}` |
| `zones.front` | `{"event":"custom.wave","rect":[0.29,0.66,0.35,0.76]}` |
| `autonomy` | `{"event":"custom.wave","base":10}` |
| `replies.greet` | `{"text":"{name}向你挥挥爪。","event":"custom.wave"}` |

**4. 核对效果。** 重开预览。右键的「表演」应从六项变成七项。在正坐原画的 `(0.32, 0.72)` 单击也会挥爪，镜像时点 `(0.68, 0.72)`。点脸仍然会打星星喷嚏。想让所有新入口一起改为蹭蹭，只需把 `custom.wave` 的值换成 `touch.pat`，这是星月已定义的动作名。正式采用前同步更新文案，并确认同一动作没有重复进入自主池。

### 让换爪节奏跟着下滑走

星月的 `edge.climb` 复用八张画。动作中写了 `"stepFrames": 4`，每四帧表示换一次爪。身体抓稳时显示组内首帧，松开后按本次滑动的进度播其余三帧，再换另一组。速度和落脚由核心处理。换一套爪步姿势只需换这组画面和分组值。

该字段可省略，仅供使用 `fps` 的循环动作。分组至少两帧，组长要能整除总帧数。只在直接绑定 `edge.climb` 的下爬阶段按组播放。省略时用动作自身的时钟。

### 使用新画面

1. 确定格子边长 `cell`、列数和脚底位置 `baseline`。基线是原画顶部到落脚线的像素距离。星月用 256 和 250。改用不同尺寸时要重新核对宠物脚底是否贴住窗沿。
2. 追加图像到 `atlas.png`。从左到右、从上到下数，第一格为 0。缺省时编写的帧号和图中格号相同。想让两个帧号共用同一张画，可用 `cellMap` 把逻辑帧号映射为物理格号。未引用的空格允许透明。
3. 在 `actions` 中追加一段动画，给它本包内唯一的名字。等速写 `fps`，需要一拍一拍控制时长就写 `ms`，每格对应一项。`reduced` 是开启「减弱动效」时最能看出动作的一格。
4. 在 `events` 中将事件绑定到动作名。已有事件直接赋值。若多处需要共用一个新反应，可声明 `custom.` 开头的事件，供当前角色的触摸区、菜单、自主动作和对话引用。自定义事件指向一个播放一次的动作。
5. 更新包的 `version`。改过图片时，再运行下面的只读命令，将输出的布局和两份摘要合入清单。替换为自己的目录和格子边长。只改行为时，两张图的摘要保持不变。

```sh
node assets/tools/pack-info.mjs assets/starmoon 256
```

目录内使用 UTF-8 的 `manifest.json`、静态透明图集 `atlas.png` 和头像 `portrait.png`。两张 PNG 均用非交错 RGBA8，图集尺寸与格子排列严格一致。请保留原生应用签名，只把目录路径交给预览程序。

## 哪些事由框架处理

| 事件或入口 | 作者定义 | 框架负责 |
| --- | --- | --- |
| `pose.sit`、`pose.loaf`、`pose.stand` | 正坐必填，趴卧和站立可选 | 待机、切换、暂停与恢复 |
| `travel.walk`、`travel.run` | 走跑画面、步态和姿势衔接 | 移速、转向、窗沿承托、用户放稳后的静置期 |
| `drag.hold`、`air.rise`、`air.fall`、`air.glide`、`land` | 拖动、腾空、展翼和落脚各阶段画面 | 取速、轨迹、碰撞与落地 |
| `edge.peek`、`edge.climb`、`edge.hang` | 侧边和顶边反应 | 边界、时机及恢复位置 |
| `touch.pat`、`touch.face`、`touch.belly`、`touch.wing`、`touch.paw` | 按姿势配置原画区域与触碰反馈 | 实体命中、镜像、手势互斥、抚摸奖励 |
| `hover.greet`、`invite.offer`、`invite.hit` | 停留问候、成对的邀约与成功回应 | 连续停留、可回应时段、冷却和超时 |
| `manual`、`autonomy`、`replies` | 菜单顺序、自主动作类别与权重、回复台词与动作 | 事件来源、选择时机、中断和恢复 |
| `reunion` | 重逢的两种短动作 | 休眠和重启资格、延时、性格与习惯、打断与去重 |

省略可选事件时使用相应的回退姿势或关闭能力。例如省略整套击掌配置时，停留只触发已配置的问候。只声明 `custom.*` 还需要有触发它的入口。新增系统输入、新的物理规则或新的桌面权限，需要在框架中单独设计。包内只允许声明数据，不能加入可执行脚本、网络请求或任意文件路径。

### 让同一段动画在不同场合出现

从 0.7 起，格式 3 的角色包多了两个可选配置。星月把 `h.flutter` 同时用于点翅膀、菜单表演、自主玩耍和重逢。只有自主玩耍会在开演时扣除该节目的精力。点翅膀是用户直接触摸，仍按直接互动的规则处理。

- 在 `autonomy` 中可为每项声明 `category`。玩耍用 `play`，休息用 `rest`，日常用 `idle`。省略时按 `energyDelta` 的负、正、零依次选用这三类。类别决定性格和习惯怎样影响抽选，实际精力变化仍由 `energyDelta` 决定。
- `reunion` 直接填写两个动作名。把临时清单中的这一项改成 `{"calm":"idle.look","play":"idle.rest"}`，星月就能用张望或伏低打盹回应重逢。两项都要存在，只能使用时长至多 2 秒、播放一次的片段，不能使用击掌邀请或接掌。想固定使用一种回应，可以把两项都写成同一个合规动作。省略整个字段时，框架会尝试借用合规的悬停问候片段，没有合适的片段就安静恢复。

角色包不能伪造休眠、授予互动奖励或要求系统权限。详见[性格、习惯和重逢时序](../libs/contracts/LIFE.md)。

## 用同一个程序验证

在仓库根目录使用一次构建好的应用。将 `wave` 副本放进当前用户的临时目录。下面的第一条应用命令打开独立内存预览。退出预览后，最后两条命令分别离屏检查原包与副本。全程无需安装、重签名或写入已领养星月的档案。

**macOS**

```sh
app=dist/mac/PetVerse.app/Contents/MacOS/PetVerse
"$app" --character-pack "$TMPDIR/wave"
"$app" --self-test-pack "$PWD/assets/starmoon" "$PWD/dist/check-wave/before"
"$app" --self-test-pack "$TMPDIR/wave" "$PWD/dist/check-wave/after"
```

**Windows PowerShell**

```powershell
$app = '.\dist\win\PetVerse.exe'
& $app --character-pack "$env:TEMP\wave" | Out-Null
& $app --self-test-pack "$PWD\assets\starmoon" "$PWD\dist\check-wave\before" | Out-Null
& $app --self-test-pack "$env:TEMP\wave" "$PWD\dist\check-wave\after" | Out-Null
```

在 `dist/check-wave/` 的前后两份 `report.json` 中核对菜单和响应。新增四个入口后，`menu_clip` 和 `zone_clip` 应为 `hello.wave`，`face_clip` 仍为 `h.sneeze`。再看同目录的 `menu.png` 和 `face.png`。清单含重复键、引用不存在的动作、时长不匹配、图片尺寸或摘要不符时，应报错退出。修正包后重新打开。

双端的 `npm test` 会通过[星月扩展回归](../tools/test-star-extension.mjs)自动在临时副本中完成「挥挥爪」对照。对照结束会清理副本，不修改正式星月。

详见[角色包格式和各事件的回退规则](../libs/contracts/PACK.md)、[事件定义](../libs/pet-core/src/action.rs)和[双端接口](../libs/contracts/pet_core.h)。
