# PetVerse 0.10.0 角色包

本文对应构建 12、清单 schema 4、[Pack API v2](pet_core.h)。角色包提供原画、动作、反应、可触部位和表演短名。框架定义所有事件、触发条件、物理、冷却、奖励、语料和选句。语义见[输入和运动](POINTER.md)、[主动交流](PROACTIVE.md)、[生命与身份](LIFE.md)。

## 从一个静态角色开始

一个运行目录只需 `manifest.json`、`atlas.png` 和 `portrait.png`。分文件制作、生成和离线核对请看[作者说明](../../assets/README.md)。交付前将作者材料编译成这三份文件。核心只读取宿主传入的清单字节。

下面用[测试网格 A](../../assets/tests/fixtures/grid-a.json) 的两张 PNG 演示最小清单。它只画第 5 格。制作自己的角色时新建 UUID，换图后同步尺寸和摘要。

```json
{
  "schema": 4,
  "packId": "6030aed3-ceea-404d-92da-93ac68652895",
  "version": "1.0.0",
  "displayName": "校验",
  "defaultName": "校验",
  "cell": 128, "columns": 3, "rows": 2, "baseline": 112,
  "sha256": {
    "atlas.png": "b3c7abe7f3b3613936959487785ce21026c0033055275aa9fe9a7e2fa178472e",
    "portrait.png": "27148c269e6f3bce7455954156436f6d7cedb946b2d5eca17396c8d2fada2a14"
  },
  "actions": [{"id":"stay","frames":[5],"fps":2,"loop":true}],
  "events": {"pose.base":"stay"}
}
```

`pose.base` 是唯一必需的事件。这个角色可以显示、被拖起、抛出和落回支撑面，可以通过双击进入框架交互。单击没有反应，悬停不问候，无走跑、贴边、滑翔、表演或自主节目。静止且没有截止时间时 `next_ms=0`，等待外部输入。下列片段可替换上例的 `actions` 和 `events`，并追加其余同级字段。

```json
{
  "actions": [
    {"id":"stay","frames":[5],"fps":2,"loop":true,"zones":"front"},
    {"id":"blink","frames":[4,1,5,0],"ms":[60,120,140,80],"reduced":5},
    {"id":"tap","frames":[3,2,3,0],"fps":8}
  ],
  "zones": {"front":[
    {"part":"face","rect":[0.22,0.28,0.62,0.54]},
    {"part":"extra","rect":[0.24,0.64,0.40,0.80]}
  ]},
  "reactions": {"love":{"clip":"tap","fx":"heart"}},
  "events": {
    "pose.base":"stay",
    "touch.pat":{"reaction":"love"},
    "touch.part.face":"blink",
    "drag.wait":"tap",
    "idle.look":"blink",
    "chat.greet":"blink"
  },
  "defaults": {"touch.part.extra":"tap"},
  "manual": [{"name":"闪烁","clip":"blink"}]
}
```

这里普通摸会出心形。额外部位和拖持提示复用同一个动作，各自不带心形。删掉 `defaults` 后，点额外部位不会改走普通摸。只删 `drag.wait` 时拖持物理保持原状。

## 文件和身份

正式宿主只按下表选固定相对目录。核对 `pv_pack_text(pack, PV_TEXT_ID, 0, ...)`，禁止从传入的 ID、昵称或路径拼接目录。宿主版本独立于包版本。

| 相对目录 | 角色名 / 默认昵称 | 清单版本 | packId |
|---|---|---|---|
| `starmoon` | 星月龙猫 / 星月 | 0.9.0 | `fb6c7cf4-b606-4283-8bf0-b0661dcdba05` |
| `qingya` | 晴芽 / 晴芽 | 1.0.0 | `75e07656-3743-44e9-9d76-f0a1153be1d3` |

先按参数区分入口。`--character-pack <目录>` 只能用 `PV_OPEN_PREVIEW` 和精确 `:memory:`，不探查正式档，禁用授权、采样和自动投递。即使外包字节与内置包相同，这条规则也适用。

1. 宿主检查所选目录与三个固定文件。拒绝符号链接、重解析点和非常规文件。先限制文件大小，再读取目录内的选定字节。
2. `pv_pack_create` 接收无末尾 NUL 的一份 UTF-8 清单。Rust 一次编译动作、事件、默认项、命中区和过渡索引，返回不可变句柄和 104 字节 `PvPackInfo`。失败时有效输出置空、清零，诊断不含文件正文、昵称、真实路径或坐标。
3. `uint32_t pv_pack_is_bundled(const PvPack *pack)` 对两份编入清单的精确匹配返回 1，对空指针、其他清单返回 0。它只检查定义，不能辨认文件来源、校验图片或授予写档权。初遇卡面只需核验此值、预期 ID、清单和头像。明确选定后再核对所选角色的完整包，已有档只加载对应包。
4. 宿主对两张 PNG 检查签名、头、像素预算和 SHA-256，再解码同一份内存中的字节并核对实际尺寸。要求单张、非动画、非交错 RGBA8，头像可见。`pv_pack_uses_tile` 返回真的物理格至少有一个 alpha ≥ 8 的像素。动作帧、减弱帧、转场路径都计入引用。未引用的格允许透明。
5. 资源就绪后按[领养和恢复](LIFE.md#正式领养与恢复)用 `pv_open_pack_ex` 创建正式 `PV_OPEN_SINGLE` 会话。会话持有共享引用，宿主用完包句柄后调用 `pv_pack_close`。`PV_OPEN_LOCAL` 仅用于原有星月多实例隔离回归，不接受晴芽。
6. 同一个作品修订保留 `packId`，提升版本号。独立克隆的作品另建 `packId`。`PackStamp` 包含规范 UUID、三段整数版号和原始清单字节的 SHA-256。仅改变空白也会改变指纹。每次领养由本机创建独立稳定的 `instance_id`。个体昵称、种子、性格、养成进度和授权状态只存本机。

## 清单字段

只接受下表字段。所有层级拒绝未知字段、重复键（包括转义后重名）、`null`、BOM、尾随文档和多余字节。整数字段使用 JSON 整数。标识符区分大小写，匹配 `[A-Za-z][A-Za-z0-9_.-]{0,63}` 且不含 `..`。它们只在同包内查表，可以向后引用。

| 字段 | 规则 |
|---|---|
| `schema`、`packId`、`version` | 必填。整数 4，小写规范带连字符的 RFC UUIDv4，三段十进制版号 `x.y.z`。每段 1…6 位，只有单独的 0 能以零开头 |
| `displayName`、`defaultName` | 必填。角色全称和领养时的缺省名称，各 1…24 个 Unicode 标量，无首尾空白、控制符、花括号和双向排版控制符。只用于身份显示 |
| `cell`、`columns`、`rows`、`baseline` | 必填。正方形格边 16…512 像素，列行正整数，物理格 ≤4096。`ceil(cell/2) ≤ baseline ≤ cell`，从原画顶部向下的脚底接触线，单位源像素 |
| `facing`、`hit` | 可省，默认 `"right"`、`"alpha"`。facing 也可为 `"left"`。只支持 alpha 命中 |
| `cellMap` | 可省，缺省为恒等映射。若有则为 1…65536 个物理格索引，每项 `0 ≤ p < columns×rows`。动作、减弱帧与过渡均使用逻辑格，允许复用 |
| `sha256` | 必填对象，仅有 `"atlas.png"`、`"portrait.png"` 两个必填键，各为图片文件原始字节的 64 位小写十六进制摘要 |
| `actions`、`events` | 必填。1…1024 项有序动作数组，ID 唯一。直接绑定对象至少含 `pose.base` |
| `zones`、`transitions` | 可省。默认不分区，不作姿态过渡 |
| `reactions`、`defaults`、`manual` | 可省。最多 1024 个命名反应，逐事件显式默认表，按数组顺序展示的表演目录。计入框架邀约后最多 128 项 |

**资源上限**　JSON ≤1 MiB，值的嵌套深度 ≤12（根为 0），单个对象 ≤2048 个键，单个数组 ≤65536 项。每张 PNG ≤32 MiB。图集宽高精确为 `columns×cell` 和 `rows×cell`，单边 ≤8192，总像素 ≤16,777,216（RGBA8 解码 ≤64 MiB）。头像宽高各 1…4096。中间乘加、偏移、stride 和目标缓冲大小均检查溢出。

**错误处理**　`-1` 表示调用参数无效，`-2` 表示 JSON 解析失败、重复项、空值或解析层超限，`-3` 表示 schema 不支持，`-4` 表示清单或字段数量超限，`-5` 表示未知事件、缺少依赖或引用找不到，`-6` 表示类型、互斥、时长、用途等不合法。`-7` 为运行时拒绝，`-8` 为内部错误。更多会话错误码见[头文件](pet_core.h)。显式配置错误会拒绝整个包。

## 动作和时钟

| 字段 | 规则 |
|---|---|
| `id`、`frames` | 必填标识符和 1…4096 项非空逻辑格数组。全包累计 ≤65536 项。允许重复、倒序、跨行、非连续。无隐式 `start+count` |
| `fps` 或 `ms` | 严格二选一。fps 为 1…120 的整数。ms 是与 frames 等长的正整数毫秒数组。每段自然时长 1…60000 ms。等速总长 `ceil(n×1000/fps)`，非等速为毫秒和 |
| `loop`、`reduced`、`mirror` | 默认 false、首逻辑格、`"follow"`。reduced 可用同包任一合法格。follow 时最终镜像为 `left XOR (facing=="left")`，`"never"` 时恒不翻转。过渡沿包 facing 跟随 |
| `zones`、`pose` | 可省。引用区表的键和姿态的键，无区表仅普通摸。若有过渡则 pose 默认 `front`，表示动作连接处姿势，无过渡时不要填 pose |
| `autoJoin`、`manualJoin` | 可省。`{"limit":2,"fps":24}`，limit 1…4，fps 1…120。只用于自主节目或自主开启时的菜单节目。未填直接切入。有声明须有过渡，且 `ceil(limit×1000/fps)` 严格小于动作首拍长度，保证可见首拍 |
| `gait` | 仅均匀循环走跑动作可选，格式见下文过渡与步态。无提示按本动作时钟正常播 |
| `stepFrames` | 仅绑定 `edge.climb` 的动作可选。每阶帧数，整数 2…`frames` 长度，且须整除长度。仅接受 `"loop":true` 和 `fps`。与 `ms` 混用、非循环、不足两帧或分组不完整均拒绝加载 |
| `acceptWindowMs` | 仅 `invite.offer` 的专属动作必填。`[open,close]` 取整数毫秒，`0 ≤ open < close ≤ 自然时长 ≤ 6000`，`close − open ≥ 800`，接受区间为左闭右开 |

**帧算法**　等速取 `k=floor(age×fps/1000)`、下拍 `ceil((k+1)×1000/fps)`，循环仅对 k 取模。非等速预编译累加端点，半开区间，循环按总时长取模。非循环到末帧后保持，不能越界。定时模式独立截止，允许语义提前截断或在末帧多停。`step(0)` 不推进时钟或 RNG。大步按语义边界处理。`next_ms` 是当前必要帧边界、过渡起止、候选驻留、模式截止、下一次自主决策与位移更新间的最小正值，位移更新通常至多 16 ms。没有截止时间的静止画面和休眠画面返回 0。窗口几何计时独立。不得因 0 ms 边界空转。

### 下爬帧组

星月把 `events["edge.climb"]` 映射到以下动作。任意动作名、组数和帧序都走相同规则。

```json
{
  "id": "edge.climb",
  "frames": [79, 80, 81, 82, 83, 84, 85, 86],
  "fps": 12,
  "stepFrames": 4,
  "loop": true,
  "reduced": 79,
  "pose": "front"
}
```

- 只有显式绑定 `edge.climb` 且声明 `stepFrames` 的动作按物理阶段取帧。要在其它模式复用原画，可另建一个引用相同格的动作。未声明分组时使用该动作的 `fps` 或 `ms`。缺少 `edge.climb` 时没有抓墙下爬能力。
- 从第 0 阶起，设每组 `n` 帧，共 `G = frames.length / n` 组。第 `k` 阶取 `base = (k mod G) × n`。抓牢期显示 `frames[base]`，唤醒时间直接指向松手。滑行 `S` 毫秒中的 `t ∈ [0,S)` 毫秒显示 `frames[base + 1 + j]`，其中 `j = floor(t × (n−1) / S)`。下个帧边界是 `ceil((j+1) × S / (n−1))`。滑行期间 `next_ms` 至多 16，不能跨过帧或阶段终点。普通时钟回退时也遵守阶段边界与滑行上限，同时保留动作自己的下一拍。
- 例中首抓锁定 79，滑行依次为 80…82。下一阶锁定 83，再播 84…86。动作层只给取帧规则，物理时长和打断由框架决定。原生端继续消费 `pv_step_v2`，无需读取分组字段或自行计时。

## 事件和反应

### 写入和解析

- `events` 中每个键都由框架定义。值可为 `"blink"` 这样的动作 ID，或一层 `{"reaction":"love"}` 引用。`reactions` 的键是标识符，每项只有必填 `clip` 和可选 `fx`。可用效果为 `none`（缺省）、`heart`、`spark`。只有经本人确认的普通摸、具体部位绑定可带非空效果。动作 ID 恰好与事件同名时仍按动作表查找。
- `defaults` 对具体事件显式指定同包动作 ID。禁止给 `pose.base`、`invite.offer`、`invite.hit` 配置默认项。`answer.*` 可逐项指定默认动作，仍须满足原地非循环、时长 ≤2000 ms 和用途限制。直接绑定优先。两份表都逐项检查，覆盖的默认项和未使用的命名反应也要有效。没有通配、别名、递归、链条或“自动找相似动作”。
- 编译时按最终动作下标核对所有用途。基础独占，邀约两段各自独占。姿态、运动、飞行、贴边、落地与原地有限节目分开。不同动作可以引用同一组图格。只要满足每个用途的限制，同一个普通有限动作可以服务触摸、菜单、短提示、自主、回复、应答或重逢。复用时各自解析特效和资格。
- 旧版 `id` 顶层键、`legacyAction`、`legacyEvent`、`custom.*`、`pose.sit`、`touch.face`、`autonomy`、`reunion` 顶层对象、`proactive`、`replies`、`welcome`、`welcomeBubble`、`help`、`patLabel`、`acceptLabel`、`offerHint` 都不再接收。所有欢迎、提示、选句、按钮与气泡样式来自框架。姓名不插入台词。

### 公开事件

表中同一行的名称按事件码递增排列。共 73 个公开码。`touch.part` 和 `manual` 只用于汇总查询和标识当前画面。清单中分别使用 `touch.part.<部位>` 和顶层 `manual` 数组。

| 事件码 | 事件名 | 画面与约束 |
|---|---|---|
| 1000…1002 | `pose.base`、`pose.rest`、`pose.stand` | 基础直绑循环，可单格。其余两姿态独立可选，可循环或停末帧 |
| 1003…1004 | `travel.walk`、`travel.run` | 各自授权，均须循环。两者可显式共用步态 |
| 1005…1008 | `drag.hold`、`air.fall`、`air.rise`、`air.glide` | 持有、落下、上升可补图。滑翔减速需真实绑定 |
| 1009 | `land` | 非循环，基础落地表现 |
| 1010…1012 | `edge.peek`、`edge.climb`、`edge.hang` | 侧放探视、下爬、挂顶分别授权，缺下爬时不抓墙 |
| 1013…1015 | `touch.pat`、`touch.part`、`hover.greet` | 非循环。摸 700 ms，部位自然时长 ≤3000 ms。悬停驻留 200 ms 后才可问候 |
| 1016…1018 | `invite.offer`、`invite.hit`、`manual` | 成对邀约和菜单均非循环，详见下文 |
| 1019…1020 | `reunion.calm`、`reunion.play` | 各自可选，原地非循环 ≤2000 ms。缺失时不借问候 |
| 1101…1104 | `drag.catch`、`drag.unhook`、`drag.lift`、`drag.wait` | 抓起、脱离、提起、持有等待 |
| 1105…1106 | `place.side`、`place.top` | 侧边、顶部轻放，无贴边技能也可展示 |
| 1107…1109 | `throw.up`、`throw.level`、`throw.down` | 上抛、平抛、下抛 |
| 1110…1114 | `air.apex`、`air.ceiling`、`air.wall_up`、`air.wall_down`、`edge.hang_drop` | 顶点、碰顶、上升或下降撞墙、离顶。离顶须有 `edge.hang` |
| 1115…1118 | `land.entry`、`land.place_ledge`、`land.catch_ledge`、`land.climb` | 进场、放到窗沿、降落窗沿、下爬落地。最后一项须有 `edge.climb` |
| 1119…1122 | `land.hard`、`land.glide`、`land.soft`、`land.throw` | 重落、滑翔落地、轻落、抛掷落地。滑翔落地须有 `air.glide` |
| 1123…1126 | `ledge.lost`、`ledge.blocked`、`ledge.adjust`、`travel.turn` | 失撑、受阻、调整、折返。折返须有走或跑 |
| 1127…1128 | `chat.open`、`invite.timeout` | 打开交互时的可选动作 ≤2000 ms，邀约超时动作须有完整邀约。二者均非循环 |
| 1201…1209 | `idle.look`、`idle.play`、`idle.rest`、`idle.hop`、`idle.tidy`、`idle.stretch`、`idle.roll`、`idle.wave`、`idle.surprise` | 可选自主候选，原地非循环，同一池内不可重复绑定同一动作 |
| 1301…1303 | `chat.greet`、`chat.affection`、`chat.joke` | 双击交互中的招呼、亲近、玩笑动作，仅作点缀。原地非循环 ≤2000 ms |
| 1401…1406 | `answer.cozy`、`answer.tidy`、`answer.breeze`、`answer.spark`、`answer.look`、`answer.tap` | 主动邀请的应答动作，原地非循环 ≤2000 ms |
| 1407…1412 | `answer.gaze`、`answer.rest`、`answer.surprise`、`answer.hop`、`answer.roll`、`answer.stretch` | 同上。某动作缺失时只过滤依赖该动作的邀请 |

**短反应**　1101…1114、1123…1126 使用有限非循环片段，可以复用长于运动窗口的原地动作。核心按片段、当前阶段和提示窗口剩余时间取最短时长，届时立即恢复底层动作的当前相位。不会排队、延长运动、改变轨迹或打开分区。1115…1122 属于落地画面，可共用非循环 `land` 动作。

### 能力查询和输入

`pv_pack_capability(pack,event,&kind)` 读取静态能力。未知码返回入参错误。Rust 的 `binding` 只给出专属或显式默认反应，`key` 只为渲染找图。`touch.part` 汇总按直接、默认、无的顺序取最高可用项，`manual` 在编译菜单非空时为直接。二者都没有单一动作下标。

| kind | 含义 |
|---|---|
| `PV_CAP_DIRECT = 1` | 存在专属实现 |
| `PV_CAP_DEFAULT = 2` | 有显式默认实现，只有当前用途得到授权，效果为空 |
| `PV_CAP_SAFE_POSE = 3` | 拖持、上下飞行、落地及其子项缺图时由框架维持必要画面。上升可借下降，落地子项可借普通落地，最终取基础关键格。保留正在发生的事件，不继承能力、热区、特效或奖励 |
| `PV_CAP_NONE = 0` | 可选项缺失。禁用相应能力或省去该段表现 |

是否此刻可用同时取决于 `pv_step_v2` 返回的 flags。`PvFrameEx` 长 88 字节，`event` 为稳定语义码，`reserved` 为零，`input_stamp` 为当前输入印记。`clip` 是本包动作下标，`base.action = clip + 1` 只供诊断。未领养时事件、动作、flags、区组和印记为零，`clip`、`physical` 为 `PV_PACK_NONE`。宿主按 `physical` 裁格并使用 `base.facing_left` 的最终镜像值。不得根据角色名、动作 ID、图格或固定动作编号决定权限。

### 部位和效果

`zones` 最多 256 组。每组键为标识符，值为 1…64 个有序矩形，共 ≤2048 个。矩形只有 `part`、`rect` 和可选 `closed`。`part` 匹配 `[a-z][a-z0-9_-]{0,47}`，全包最多 128 个不同部位。部位可以跨矩形、跨区组重复使用，绑定的部位必须有几何定义。`rect` 依次为左、上、右、下，范围 [0,1]，宽高为正。`closed` 按相同顺序指定边界是否计入，默认 `[true,true,false,false]`。区组按键的字节序分配 1…zone_count，0 表示无区组。

每个直接或默认绑定的部位至少要在一个可触画面上有区组入口，否则装载返回 `-5`。核心从最终选中的可触动作和菜单表演出发，检查这些动作引用的区组。部位反应也可以在下一次按下时展示新区组。例如，表演展示耳朵，点耳朵后转身，再点尾巴。只有相互引用、没有可触起点的部位无法通过检查。保留未绑定的部位和备用区组是合法的。

闲置动作、被覆盖的默认动作、拖持、飞行、贴边、运动短提示、击掌的两段专用动作和只在互动中出现的 `chat.open` 均不能单独提供入口。已绑定且可接收部位点击的走跑和落地画面可以提供入口。编译只检查引用路径，实际像素和矩形遮挡由运行时判定。

1. 宿主先对本地实显像素测 alpha，再用原帧调用 `pv_probe_touch_v2`。坐标原点在左上，`u,v ∈ [0,1)`。宿主保持显示坐标，核心根据最终镜像将横坐标还原一次。
2. 按声明顺序命中首区即止。该部位没有绑定时返回零票，不穿透后区。没有命中区时才考虑 `touch.pat`。过渡、短提示、安全补图和邀约不继承区组。有效邀约期间由框架单独判定接掌。
3. 零票仍保留拖放、右键和双击入口。菜单、辅助操作使用 `pv_probe_intent`。非零票只能提交一次，拖动、双击、换人或丢弃时取消。`pv_commit_touch` 负值为失败，成功时 0 无效果、1 心形、2 闪星。确认的本人触摸和接掌由框架检查奖励冷却。未响应不占用冷却。表演、聊天动作、问候和重逢都不产生奖励。

### 邀约、表演和自主候选

- `invite.offer` 与 `invite.hit` 只接受直接绑定，二者须同时存在并指向不同的专用非循环动作。动作时长上限分别为 6000、2000 ms。星月 `acceptWindowMs:[417,3300]`，自然时长 3717 ms，减弱时立即开放 2800 ms，成功动作 500 ms。`invite.timeout` 可省。仅看到了相同图格不能接掌。
- `manual` 项为 `{"name":"挥手","clip":"wave"}` 或 `{"name":"挥手","reaction":"wave"}`，只选一种，必须有限非循环且无特效。名称只作菜单识别，全表唯一，1…8 个汉字、ASCII 字母或数字。邀约有效时由框架在索引 0 插入邀约，作者不要重复加入。`pv_perform` 使用编译后索引。
- `pv_pack_text` 的 1…4 分别读取包 ID、版号、显示名称和默认名称，索引 0。字段 7 按编译后原索引读取作者表演短名，框架邀约项请用 `pv_speech_text` 读取标题。字段 8 按零起动作下标读取 ID。文本缓冲区容量包含末尾 NUL，函数返回不含 NUL 的字节数，失败返回零，不截断。
- 自主候选只从已绑定的 `idle.*` 按上表顺序生成。选择权重、类别、精力变化和返回姿态固定于核心。星月按序使用 `idle.look`、`h.starplay`、`idle.rest`、`h.pounce`、`idle.wash`、`idle.yawn`、`play.roll`、`h.flutter`、`h.sneeze`。缺少的槽不参与抽取。

## 过渡与步态

`transitions` 整体可省，缺失时直接显示本动作。存在时要求 `path` 与 `poses`，其余键可省。路径上的数值是逻辑格。boundary 和 cuts 中的 at 或 indices 是路径位置。禁止按帧号大小猜过渡。以下是星月的完整表。

```json
{
  "path":[210,209,208,207,211,212,213,214],
  "poses":{"flat":0,"low":2,"front":4,"tuck":7,"side":8},
  "boundary":[{"pose":"low","toward":"flat","at":3}],
  "cuts":[
    {"from":"flat","to":"side","limit":2,"indices":[1,6]},
    {"from":"flat","to":"tuck","limit":4,"indices":[1,2,5,6]},
    {"from":"flat","to":"side","limit":4,"indices":[1,2,5,7]}
  ],
  "turnIndices":[7,6,5]
}
```

- `path` 1…64 张。`poses` 1…64 个键，须有 front，数值是 [0,len] 的边界。每侧 boundary 根据目标可覆盖自身位置。`cuts` 指定一对姿势在给定上限 1…4 拍的路径快捷取样，indices 长度等于 limit，路径内合法、沿程单调，反向自动倒放。相同键禁止重复。boundary、cuts 各最多 256 项。`turnIndices` 若提供为 1…4 个合法路径下标。
- `Path::join` 优先使用相符的 cuts，其余路径按长度取样。中断保留当前路径索引与本拍余量。衔接覆盖目标动作的起始时段，不能顺延主时钟。静姿 4 拍 @24，问候与抚摸收势 4 @48，普通摸进入 2 @48，走跑进入 2 @48/64。分区、邀约、持有、空中和贴边直接切入。落地从 183 ms 起按 4 @24 从当前落地动作的 pose 转向基础动作的 pose，350 ms 到位，途中打断尊重可见姿势。减弱全部跳过，恢复不重放。
- 星月 `travel.run` 给 `"gait":{"startOrder":[0,3,1,4,5]}`。数组是循环序列中按起步优先级排列的支撑拍下标，唯一且合法。验证任意末拍余数均能选到一个起步相位，使末拍及前拍均有支撑。按实际 fps 和长度计算，保留原实现至多 8 ms 提前量和突然缩窗时的下一支撑帧回正。未提供则普通时间取样。折返在 pivot 前按 turnIndices 顺序进入，换镜像后逆序退出，每拍走 21、跑 16 ms。缩窗同向保留原相位，迫使转向只接退出段。实际位移仍由 Trip 决定。
- 窗沿接触 `foot(size)=size×baseline/cell`，统一用于 `windows.rs::open_span/placement/catch`、`Pet::preferences` 调尺寸的脚底差及假窗口夹具。`Windows::new` 在领养前后均使用当前包的比例。体宽、惯性和速度单位仍为 `size×5/6`，桌面地板仍是 `bottom−size`。同一 top=360 的窗沿，星月 96/104 的 y 为 266.25/258.4375，测试网格 112/128 的 y 为 276/269。轻放 8 点宽限仅适用于主动轻放，下降交点和缩放不能吸附到上方窗口。

## 用几何网格验证扩展能力

测试只用两份无角色的几何网格。Rust 和 C/C++ 直接读取测试清单，不依赖图片。原生自测运行 `node assets/tests/grid.mjs <临时目录>`，仅在指定目录下的 `a` 和 `b` 子目录生成清单和两张 PNG。用同一个宿主程序对两组输入分别执行 `--self-test-pack`，报告写到 `dist/pack-test/a` 和 `dist/pack-test/b`，完成后清理临时目录。测试网格不随应用提供。

两个网格使用不同的 UUID，显示名和默认名均为“校验”。每格边长 128，基线 112。A 为 3×2，菜单只有“闪烁”，用 `blink` 响应基础区域和招呼，拖持时用基础安全画面。B 为 3×3，增加“变色”，将 `touch.part.face` 和 `chat.greet` 改绑到 `flash`，新增 `idle.play`，`drag.hold` 使用格 7。额外的 `touch.part.extra` 只在 `defaults` 显式指向 `flash`。两个网格的欢迎和首个招呼使用相同的框架文案与气泡。

基础区域测试点为 `(0.43,0.42)`，新增区域为 `(0.32,0.72)`，镜像后取 `(0.68,0.72)`。点周围 11×11 像素实心，四角透明。以下按显示时钟检查菜单、单击和回复的实际格序列。

| 触发 | 可见 clip、相对毫秒→物理格 | 回到默认 | 减弱 |
|---|---|---|---|
| A 菜单 0、基础区域、greet，B 菜单 0 | blink，0→4、60→1、180→5、320→0 | 400 ms sit 0 | 全程 5 |
| B 菜单 1、基础区域、新区域、greet | flash，0→6、70→1、200→8、290→6 | 400 ms sit 0 | 全程 8 |
| A 新区域对应点或 B 对侧 | 普通摸 tap，0→3、125→2、250→3、375→0，保持末格 | 700 ms sit 0 | 全程 3 |

B 在 69/199/289/399 ms 应分别是 6/1/8/6，下一拍均余 1 ms。用 A 的单项自主池和 B 的双项池测试无空转与首轮覆盖。两个网格均无邀约、无走跑，停留仍可问候，不能凭借回退触发星月击掌或坐姿平移。验证 A/B 回复的动作不同、文案相同且不奖励，连续多次点击只给一次 5 s 奖励，移动、失撑、双击、过早抬掌、末刻接掌、拖动和透明穿透保持原有优先级。

## 随附角色

[星月](../../assets/starmoon/manifest.json) 采用原图集与原 26 项动作顺序。另加的短反应复用原格。动作总数读取 `clip_count`。`cell=256`、`columns=11`、`rows=19`、`baseline=250`、`facing="right"`，图像 2816×4864，RGBA8 解码 52.25 MiB。点爪 `touch.swat` 和日常扑星 `h.pounce` 仍可触发。旧逻辑 0…134 保留，151…230 减 16，舍弃其他。215 个逻辑格中的 207…214 为过渡。按首次出现行主序填物理格，`46→0`，`146,158,170,182,194→94`，所有其他格按顺序各用下一个物理格。注意喷嚏末格 206 为独立原画，过渡 207…214 映射物理 201…208。所有物理格均有引用。总计 6 个复用点和 209 个物理格。
