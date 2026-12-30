# 给角色包加一个反应

兽宠、人型伙伴都用同一套事件。可以先画一个待机姿势，能拖放后再逐个加动作。0.14 内置星月和[晴芽](qingya.md)，初次领养时二选一。书童是设计举例。示例清单只用于开发和已获授权的本地验证，使用原画须遵守[许可](../LICENSE)。

## 同一件事，怎样演由角色包选

| 框架看到的情况 | 星月 | 晴芽 | 假想的人型书童 | 只做待机的包 |
| --- | --- | --- | --- | --- |
| 在空中被接住，`drag.catch` | 缩身，随后跟手 | 先收腿，再抱伞跟手 | 可以把书抱紧，再跟手 | 直接跟手 |
| 斜上甩到足够高度 | 展翼滑翔，碰墙可下爬 | 顶点开伞，触墙用雨靴借力下爬 | 若未绑定滑翔和爬墙，按重力落地 | 同样落地，全程只画基础格 |
| 用户点在包标注的身体部位 | 脸颊打喷嚏并闪星 | 点脸鼓腮，点靴碰脚尖 | 帽檐可以扶帽，袖口可以不回应 | 没有单击动作，不计奖励 |
| 打招呼或讲笑话 | 蹭蹭或伸爪 | 挥手或鼓腮笑 | 可以点头，也可省略 | 相同的框架文字，保留待机画面 |
| 脚下窗口关闭，`ledge.lost` | 下落时短暂踉跄 | 晃一下再下落，高处可撑伞 | 可以张开双手保持平衡 | 立即下落 |

程序识别位置、手势、窗沿和时钟。包作者画动作、标记身体区域、设置逐帧时间，按需选择事件。下落时能否滑翔看 `air.glide`。主动飞上窗沿、短跳、贴墙和挂顶都独立声明。框架不会根据名字、人型或兽型猜测动作。

- **直接响应**　`events` 把事件指向动作或带特效的命名反应。
- **指定默认动作**　`defaults` 为某个事件写一个同包动作名。它通过该事件的用途校验后才开启能力。直接响应优先。不能连到另一个默认项。
- **没有绑定**　跳过可选行为与其奖励。拖放、下落与落脚仍由框架执行。必要时借普通落地图或待机关键格，借图不带来新的触摸区和权限。
- **配置有误**　引用不存在的片段、误用循环、跨用途复用错误或写入角色台词，都会被拒绝加载。确实不打算做的可选项请直接省略。

## 从一个部位接到另一个部位

先做可单独玩的触摸，再把两次触摸连起来。例如星月点翅膀再点爪子，或点两次爪子。下面截取自星月清单，省略了原有的触摸绑定、图格、动作和其他字段。不要用这个片段直接替换完整的 `events`。

```json
{
  "chains": [
    { "from": "wing", "to": "paw", "mark": "feather", "at": [0.37109375, 0.87109375] },
    { "from": "paw", "to": "paw", "mark": "star", "at": [0.37109375, 0.87109375] }
  ],
  "events": {
    "chain.pair": "chain.pair",
    "chain.repeat": "chain.repeat"
  }
}
```

- **按部位名配对。** `from` 和 `to` 都要有明确的 `touch.part.*` 绑定。起始部位不能重复。两只爪子可以共用一个部位名，命中任意一侧都算。两种部位共用同一段动画时，仍能分清点到了哪里。
- **只配需要的一类。** 不同部位用 1801，同一部位用 1802。只有一个可摸部位也能做同部位接龙。没有合适部位就省略 `chains` 与两条收尾事件，原有触摸、聊天和自主动作照常工作。不要为凑齐数量填占位动作。
- **把提示放在能摸到的地方。** `at` 是包内原画坐标除以单格边长，无论原画朝左朝右都不要先翻转。站回基础姿势后，检查正常帧和减弱帧的目标分区、实体像素和两种尺寸。宿主会按显示朝向处理镜像，标记本身不产生新触区。
- **收尾留在角色包。** 指向一个独立、非循环的片段，第一、二拍使用不同实格。核心统一计时、处理单击与双击、计算奖励，收尾不额外加分。具体限制见[包契约](../libs/contracts/PACK.md)和[接龙呈现与确认](../libs/contracts/POINTER.md#接龙呈现与确认)。

## 给窗边游戏画动作

0.14 使用 schema 7、Pack API 5。共享核心识别 [100 个事件码](../libs/contracts/PACK.md#公开事件)。两份内置包各有 102 条直接映射，四个身体分区合为一个公开码，再加菜单表演码，合计各覆盖 100 码。星月有 84 段，晴芽有 95 段。不同事件可以共用同一段。两位都能学节奏、回应 16 条动作邀请。

| 玩法 | 事件和绑定 | 只做一部分时 |
| --- | --- | --- |
| 坐列车、坐电梯 | `ride.left`、`ride.right`、`ride.up`、`ride.down` 和 `ride.stop`。各段至多 600 毫秒，移动中保持末格 | 分别可选。没画该方向时仍随窗移动，不播该方向的刹停 |
| 荡秋千 | `drag.swing` 播 300 至 1200 毫秒，两位伙伴均为 460 毫秒 | 没画时仍可提起和甩出。松手立即结束摇摆 |
| 学节奏 | `echo.first`、`echo.second`、`echo.third` 每段最多 180 毫秒，首格落拍、末格保持到换拍 | 三段都省略就没有学节奏入口。只交其中一两段会报 `-6` |
| 接住和轻放 | 沿用原有码 `drag.catch`、`drag.wait`、`land.place_ledge`、`land.catch_ledge` | 缺专用落脚画面时先借普通落地，再借基础关键格。手接与久提短反应可省略 |

先画动作，再把名称填入 `events` 或合规的 `defaults`。左右可以共用原画，客户端只按核心返回的朝向翻转一次。兼容 schema 6 的原有内容，使用接龙要把清单升级到 schema 7。不支持的版本会报 `-3`。参见[作者工具与时长限制](../assets/README.md)和[两包实测步骤](desktop-playtest.md#窗边游戏)。

## 怎么让新伙伴自己去窗沿

同一扇空白窗，可以让星月展翼、晴芽撑伞，或让新角色只跳上近处的矮窗。先决定角色能做什么，再看[上窗能力约束](../libs/contracts/PACK.md#公开事件)与[落点判断](../libs/contracts/POINTER.md#自主上窗)。

| 想给新伙伴的能力 | 在 `events` 里直接绑定 | 缺少能力时 |
| --- | --- | --- |
| 飞上高窗 | `roam.fly.ready`、`roam.fly.up`、`roam.fly.down` | 有短跳组就只考虑附近矮窗 |
| 跳上矮窗 | `roam.hop.ready`、`roam.hop.up`、`roam.hop.down` | 有飞行组就只考虑可飞的路径 |
| 抓住屏幕边缘 | 按需提供 `edge.peek`、`edge.climb`、`edge.hang` | 跳过未声明的姿势，保留安全下落 |
| 在原地找点事做 | 从 `idle.*` 中选适合的项目 | 只在现有项目里选。没有节目时保留基础待机 |

两组上窗动作各自可省，选择其中一组时要给全三个片段。准备段非循环、合计 620 毫秒，上升段循环，下降段非循环且至多 2 秒。直接填写同包动作名，禁止用 `defaults`、命名反应或特效补齐。单独声明 `idle.hop`、`air.rise` 或 `air.glide` 都不会获得自主上窗能力。组不全会拒绝加载，整组省略则可正常加载。

两组都不选的角色仍能拖动、被抛出或落在合适的支撑面。只做一个动作也能开始。外部预览使用内存档案，无法访问真实桌面窗口。需验证飞行时使用合成几何，正式领养版才按需获取本屏窗口位置。

## 按组添加窗沿动作

新伙伴可以只画一种窗边习惯。例如给书童画一段抱书打盹，直接把 `ledge.nap` 绑定到这个片段。即使没有翅膀、滑翔和上窗动作，主人把他放到窗沿上，疲倦时也能看到打盹。不会自己飞上去，也不会多出跨窗菜单。旧版 schema 6 的最小包仍可用。

| 能力 | 对应事件 | 整段时长 |
| --- | --- | --- |
| 单侧遮挡和探头 | `ledge.hide` 与 `ledge.reveal` 成对 | 各 300 至 600 毫秒 |
| 双侧收窄 | `ledge.balance` 可单独绑定 | 300 至 600 毫秒 |
| 钓星、午睡和桌角 | `ledge.fish`、`ledge.nap`、`corner.nest` 各自可选 | 各 800 至 1400 毫秒 |
| 主人选择方向后短跳 | `cross.ready`、`cross.air`、`cross.land` 须齐全 | 依次为 420、300 至 450、350 毫秒 |
| 指向邻窗 | 有完整短跳组后可附加 `cross.point` | 300 至 600 毫秒 |

这十项在 `events` 直接绑定独立、不循环的动作。每个片段第一拍为 40 至 100 毫秒，第二拍至少 40 毫秒。首两拍须有真实变化，不能只换编号、重复一张图或镜像同一姿势。请在 96 和 104 点查看轮廓，保留镜像和触摸的测试。短跳空中末拍由物理过程决定保持多久。关闭自主活动或开启减弱动效时不新开这些动作。框架负责判断场地、时机、方向与中断，角色包不需要读取任何窗口信息。

## 从一个动作起步

准备 Node.js 24 或 22.12 以上的 22.x。在仓库根目录运行下面两条指令，各创建一个带透明边距的几何样包。目标目录应当尚不存在。

```sh
node assets/tools/author.mjs new my-first
node assets/tools/author.mjs new my-zones --zones
```

`my-first` 的 `manifest.json` 只有一个动作、一条事件映射。其余字段包括身份、布局和图像摘要，由工具同时生成。

```json
{
  "actions": [{ "id": "still", "frames": [0], "fps": 1, "loop": true }],
  "events": { "pose.base": "still" }
}
```

只要求 `pose.base` 直接绑定循环动作。触摸点没绑定时仍可双击、右键和拖动实体像素。透明部分点穿。`my-zones` 额外演示直接绑定、闪星、爱心和默认反应。详见[作者工具与坐标](../assets/README.md)。

## 只改清单，加一个「挥挥爪」

用下列命令把星月另存为独立的开发副本。需要本机 Python 3 和锁定的 Rust 依赖，首次安装和编译见[构建和运行](../README.md#构建和运行)。两张 PNG 和原应用保持不变。

```sh
cargo build --locked --release -p pet_core
node assets/tools/author.mjs clone assets/starmoon my-wave
```

接下来在仓库根目录执行。命令只更新刚创建的 `my-wave/manifest.json`，已有挥爪时会停止。代码里的 `h.wave` 是包内新动作，`touch.part.wave` 是框架的部位触摸事件在 `wave` 区域上的绑定。

```sh
node --input-type=module -e '
import { readFileSync, writeFileSync } from "node:fs"
const path = "my-wave/manifest.json"
const m = JSON.parse(readFileSync(path, "utf8"))
if (m.actions.some(a => a.id === "h.wave")) throw Error("已有挥爪动作")
m.actions.push({
  id: "h.wave", reduced: 140,
  frames: [135,136,137,138,139,140,139,138,139,140,139,138,137,136,135],
  ms: [75,65,60,55,60,125,65,90,65,150,65,55,60,65,75]
})
m.zones.front.push({ part: "wave", rect: [0.29,0.66,0.35,0.76] })
m.events["touch.part.wave"] = "h.wave"
m.manual.push({ name: "挥挥爪", clip: "h.wave" })
writeFileSync(path, JSON.stringify(m, null, 2) + "\n")
'
node assets/tools/author.mjs check assets/starmoon my-wave
node assets/tools/author.mjs action my-wave h.wave
```

在正坐原图的 `(0.32, 0.72)` 单击，或从右键「表演」选第七项。镜像显示时横坐标相应反转。部位矩形按左、上、右、下归一化，取第一个命中的区域。删去事件绑定、保留区域，单击这里将没有反应。若想复用扇翅动作，删掉直接绑定后，设置 `m.defaults["touch.part.wave"] = "h.flutter"`。即便片段相同，点播、触摸和对话各自独立判定效果与奖励。

### 让换爪节奏跟着下滑走

星月的 `edge.climb` 复用八张画。动作中写了 `"stepFrames": 4`，每四帧表示换一次爪。身体抓稳时显示组内首帧，松开后按本次滑动的进度播其余三帧，再换另一组。速度和落脚由核心处理。换一套爪步姿势只需换这组画面和分组值。

该字段可省略，仅供使用 `fps` 的循环动作。分组至少两帧，组长要能整除总帧数。只在实际绑定 `edge.climb` 的下爬阶段按组播放。省略时用动作自身的时钟。

### 使用新画面

1. 确定格子边长 `cell`、列数和脚底位置 `baseline`。基线是原画顶部到落脚线的像素距离。星月用 256 和 250。改用不同尺寸时要重新核对宠物脚底是否贴住窗沿。
2. 追加图像到 `atlas.png`。从左到右、从上到下数，第一格为 0。默认情况下，写入清单的帧号和图中格号相同。想让两个帧号共用同一张画，可用 `cellMap` 把逻辑帧号映射为物理格号。未引用的空格允许透明。
3. 在 `actions` 中追加一段动画，给它本包内唯一的名字。等速写 `fps`，需要一拍一拍控制时长就写 `ms`，每格对应一项。`reduced` 是开启「减弱动效」时最能看出动作的一格。
4. 在 `events` 或 `defaults` 里使用[框架定义的事件](../libs/contracts/PACK.md#公开事件)。新部位用 `zones` 定义。只有闲置动作引用的区域不能作为有效的触摸入口。需要全新的识别手势、物理或行为时序时，先扩展框架。
5. 更新包的 `version`。改过图片时，再运行下面的只读命令，将输出的布局和两份摘要合入清单。替换为自己的目录和格子边长。只改行为时，两张图的摘要保持不变。

```sh
node assets/tools/pack-info.mjs assets/starmoon 256
```

目录内使用 UTF-8 的 `manifest.json`、静态透明图集 `atlas.png` 和头像 `portrait.png`。两张 PNG 均用非交错 RGBA8，图集尺寸与格子排列严格一致。请保留原生应用签名，只把目录路径交给预览程序。

## 台词、性格和身份

角色包提供展示名、默认昵称和菜单中的表演短名。问候、帮助、回复、按钮、主动邀请、气泡样式与台词选择完全由框架控制。包内禁用 `welcome`、`replies`、`proactive` 等字段。详见[受控语料](../libs/pet-core/src/speech/zh-CN.json)。

例如「我知道星星的一个小秘密。」需要 `answer.spark`。接受后由框架取短答，星月包提供拨星的画面。没有可用的回应动作，框架会跳过对应的邀请。普通双击对话和手动示例照常可用。详见[36 句出现条件](proactive.md)。

| 归属 | 标识 | 生命周期 |
| --- | --- | --- |
| 角色包 | `packId` | 新建或克隆生成 UUIDv4。同一作品的下一版保留 ID、递增版号。工具能检查一起交给它的包是否重号 |
| 领养记录 | `instance_id` | 每次新领养生成 UUIDv4。不同设备上同包同名也有不同编号，改名及正常重启保留 |
| 当前激活状态 | `epoch` | 框架用于校验菜单、定时器和手势。过期输入不生效 |

本机 SQLite 保存当前伙伴、性格种子、习惯、情绪、精力和主动交流设置。内置角色的本机领养与外部包的临时预览分开。即使指定的是内置包的原样副本，预览也只使用内存，不能写正式档案和自动采样。当前没有服务器同步、包商店或从任意外部目录永久领养的入口。

## 用同一个程序验证

构建完 0.14 桌面应用后，先看预览，再结束预览运行离屏检查。使用空的输出位置，分别查看 `dist/check-wave` 内的两份 `report.json`。

**macOS**

```sh
app=dist/mac/PetVerse.app/Contents/MacOS/PetVerse
"$app" --character-pack "$PWD/my-wave"
"$app" --self-test-pack "$PWD/assets/starmoon" "$PWD/dist/check-wave/before"
"$app" --self-test-pack "$PWD/my-wave" "$PWD/dist/check-wave/after"
```

**Windows PowerShell**

```powershell
$app = '.\dist\win\PetVerse.exe'
& $app --character-pack "$PWD\my-wave" | Out-Null
& $app --self-test-pack "$PWD\assets\starmoon" "$PWD\dist\check-wave\before" | Out-Null
& $app --self-test-pack "$PWD\my-wave" "$PWD\dist\check-wave\after" | Out-Null
```

预期 `menu_clip`、`zone_clip` 都变成 `h.wave`，`face_clip` 仍为 `h.sneeze`。欢迎语、问候和样式不变，手动示例可用。自动交流授权与唤醒均为零。

双端的 `npm test` 会通过[星月扩展回归](../tools/test-star-extension.mjs)自动在临时副本中完成「挥挥爪」对照。对照结束会清理副本，不修改正式星月。同一个程序接着[回放晴芽](../tools/test-qingya.mjs)，验证菜单、部位、减弱动效和预览权限。

详见[角色包格式和各事件的回退规则](../libs/contracts/PACK.md)、[事件定义](../libs/pet-core/src/action.rs)和[双端接口](../libs/contracts/pet_core.h)。
