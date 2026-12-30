<p align="center">
  <img src="assets/starmoon/portrait.png" height="118" alt="头顶一对月牙角的星月龙猫">
  <img src="assets/qingya/portrait.png" height="118" alt="穿黄雨衣、拎着青伞的晴芽">
</p>

<h1 align="center">PetVerse · 宠物宇宙</h1>

<p align="center">
  <strong>它自己玩，你伸手就能加入</strong><br>
  星月朝隔壁窗沿伸出小爪。起跳前摸摸它，它就留下。<br>
  晴芽吹起一颗泡泡。轻点她一下，她就举伞把泡泡托起来。<br>
  离线就能玩，无需账号或 API Key。
</p>

<p align="center">
  本页介绍 <strong>0.16.0（构建 18）开发版</strong>，尚未发布。<br>
  <a href="https://github.com/lyhxiangyang/PetVerse/releases/latest"><strong>下载正式版 v0.15.0（构建 17）</strong></a>　·　
  <a href="docs/qingya.md">认识晴芽</a>　·　
  <a href="docs/ci.md">检查与发版说明</a>　·　
  <a href="LICENSE">许可条款</a>　·　
  <a href="https://github.com/lyhxiangyang/PetVerse/issues/new?title=商业授权咨询">商业授权咨询</a>
</p>

> **个人免费试玩官方原版。** 未经书面许可禁止二次开发、改版分发及素材复用，商业使用须事先签约并付费。公开仓库未授予开源许可。

## 碰泡泡，跟它敲三拍

星月和晴芽都会玩这两种游戏。保持自主活动和正常动效，移开指针，等伙伴自己在桌面底边坐好。有精神又有兴致时，它偶尔会自己开场。**不用开启主动交流**。

| 伙伴 | 泡泡 · 轻点托起 | 三点 · 单击加入 | 亮圈 · 开始敲 | 已收两拍 · 还差一下 |
| --- | --- | --- | --- | --- |
| 星月 | <img src="docs/images/companion/star-bubble-right.png" width="144" alt="星月胸前浮起浅蓝泡泡"> | <img src="docs/images/companion/star-invite-right.png" width="144" alt="星月示范完，身上亮起三点金光"> | <img src="docs/images/companion/star-listen-right.png" width="144" alt="星月身上的亮圈里有三个空心点"> | <img src="docs/images/companion/star-two-right.png" width="144" alt="星月收到两拍，圈里左边两点已填亮"> |
| 晴芽 | <img src="docs/images/companion/qingya-bubble-left.png" width="144" alt="晴芽的黄雨衣前冒出一颗泡泡"> | <img src="docs/images/companion/qingya-invite-left.png" width="144" alt="晴芽敲完三下，雨衣上亮起三点金光"> | <img src="docs/images/companion/qingya-listen-left.png" width="144" alt="晴芽开始听拍，亮圈里三点都是空的"> | <img src="docs/images/companion/qingya-two-left.png" width="144" alt="晴芽收到两拍，只剩最右一点空着"> |

- **托泡泡**　泡泡亮起的 4 秒里，单击泡泡或身体上任何可点的地方。星月用星尾托，晴芽用青伞接。腾不出手，泡泡就自己破开。
- **接三拍**　看它敲完三下，等三点亮起，单击身体加入。**等亮圈出现，再在圈里敲三下。** 试试先快后慢，它会照着你的节奏敲回来。没人加入，三点就慢慢淡去。

加入的那一下不算拍。亮圈出现后，**满 3 秒前松开第一拍**，后两拍各距上一次有效松手 **0.18 到 1.5 秒**。太快的一下不计，等太久就结束。只有在亮圈内按下并松开才算一拍。加入前或圈外双击仍能聊天，拖动随时能抱走。

星月朝右，晴芽朝左。原图来自 Mac AppKit 隔离自测，每张 104 逻辑点见方（208 × 208 像素）。[看换向后的两拍和试玩步骤](docs/desktop-playtest.md#跟着身体上的提示玩) · [图片来源](docs/images/README.md#0160-的身体提示)

## 第一次见面

0.16.0 内置星月龙猫和晴芽。v0.6.0 只有星月。实际可下载的版本以[发布页](https://github.com/lyhxiangyang/PetVerse/releases/latest)标注为准。

<p align="center">
  <img src="docs/images/adoption/welcome.png" width="408" alt="Mac 初次打开时并排展示星月与晴芽，两张卡都没有预选，确认按钮不可用">
  <img src="docs/images/adoption/qingya.png" width="408" alt="Windows 选中晴芽后，雨天卡片显示对勾，按钮显示领养晴芽">
</p>

1. 点击星月或晴芽的卡片。确认前可以随时改选，也可以关掉窗口，下次再选。
2. 填一个昵称，或留空沿用「星月」「晴芽」。改选时，自己填的名字会保留。
3. 看清按钮上的名字，点 **领养星月** 或 **领养晴芽**。每份本机档案只能领养一位，确认后可以改名，**暂时不能更换伙伴**。

0.16.0 使用独立的本机新档，旧版用户也需重新领养。旧档保留在原处，不读取、不导入。同版正常退出再打开，会恢复同一位伙伴、昵称、性格、已保存的互动习惯和偏好。没玩完的那一轮不会接着演。上图分别来自 Mac 和 Wine 下的 Windows x64 程序自测，使用虚构档案。

## 不碰它，会发生什么

打开一个普通窗口，露出一段宽窗沿，给上方留一只半伙伴的高度。让伙伴站在桌面底边，关掉菜单和面板，移开指针。精力充足、能自主活动、动效正常时，它会留意附近的落脚处。星月会拍拍翅膀飞上去，晴芽会撑起青伞。矮一点的窗沿，轻轻一跳就够了。

![左边的星月和右边的晴芽各自飞上窗沿，随后演示贴墙下滑、挂顶和短跳](docs/images/roam/companions.gif)

- **到了窗上**，它会张望、玩一会儿或休息。准备离开时会等脚下的窗口稳定，再往下落。你可以随时把它接住。
- **旁边还有一扇窗**，试着对齐两扇窗的上沿，留一道小缝。只有一侧能安全跳过去、路线又稳定时，星月可能抬爪，晴芽可能伸出伞尖。它也许只指一下，也许会蓄力起跳。到了新窗沿，它会待一会儿再下来，同一趟不会自己跳回去。
- **想让它留下**，在它指路或蓄力时把指针移到身上就能让它停下，轻点还能摸摸它。已经离地就按住身体拖动，半空也能接住。
- **窗被挪走了**，它不会追着窗口飞。下面有合适的窗沿就落上去，否则回到地面。没有合适的窗口，两位伙伴各有九种原地活动。
- **想试试贴墙**，把伙伴轻放在屏幕侧边的高处。晴芽会探头，用手和雨靴交替撑住墙面。放在顶边，她会用弯伞柄挂住，星月则用小爪子。
- **刚刚手动放好**，它会在原地陪你五分钟，仍能摸摸它。这五分钟里，它不会自己上窗、跳去邻窗、吹泡泡或邀你敲拍。暂停自主活动或开启减弱动效也会停下这些自主动作。角色缺少哪项能力，就跳过那一项。

动图来自两份独立测试档案，按真实动作、时间和位置合成。山谷、明信片和编号是演示标记。正式桌面只显示领养的那一位。寻找落点只在本机使用窗口编号、层叠顺序与位置，不读取窗口标题、内容或屏幕像素。详见[如何试出这些动作](docs/desktop-playtest.md#让伙伴自己挑一扇窗)。

## 把泡泡送上天

想自己开一局，等伙伴站稳，右键选 **一起玩 → 吹泡泡…**。只要没暂停自主活动，刚放好或减弱动效时也能用这个面板和「学节奏…」的小鼓。

按住空格或「吹泡泡」让泡泡长大，松开后，在面板上滚一下滚轮，或者点「送风」。不用麦克风。焦点在「吹泡泡」上时按回车，可以直接吹出中泡。

<p align="center">
  <img src="docs/images/bubble/star-lift.png" width="310" alt="星月的浅色面板显示接住啦">
  <img src="docs/images/bubble/qingya-pop.png" width="310" alt="晴芽的深色面板显示泡泡破了">
</p>

试两轮。第一轮松手就送风，看星月用尾巴托住泡泡，或看晴芽举起青伞。第二轮等满 2.4 秒，泡泡会自己破开。按 Esc 或切到别的应用就能收起面板。主动交流关着也能玩。[试试不同输入](docs/desktop-playtest.md#吹泡泡与送风) · [给新角色画这两个结局](docs/character-packs.md#吹泡泡的两个结局)

## 等一片羽毛，接一滴雨

让伙伴正面坐好，**单击一次，等它做完动作，再点提示旁边的身体部位**。例如点晴芽的伞，等雨停，看看她头顶的嫩芽。

| 先点哪里 | 等这个提示 | 再点哪里 | 伙伴会怎样 |
| --- | --- | --- | --- |
| 星月的小翅膀 | <img src="docs/images/chain/star-pair-hint.png" width="96" alt="星月爪边有一片轻羽"> | 任一只小爪 | <img src="docs/images/chain/star-pair-end.png" width="96" alt="星月合爪接羽毛"> 合爪接羽毛 |
| 星月的小爪 | <img src="docs/images/chain/star-repeat-hint.png" width="96" alt="星月爪边亮起星星"> | 任一只小爪 | <img src="docs/images/chain/star-repeat-end.png" width="96" alt="星月捂脸"> 捂住眼睛再偷看 |
| 晴芽的伞 | <img src="docs/images/chain/qingya-pair-hint.png" width="96" alt="晴芽头顶一滴水"> | 嫩芽 | <img src="docs/images/chain/qingya-pair-end.png" width="96" alt="晴芽低头接住水珠"> 嫩芽压弯又弹起 |
| 晴芽的雨靴 | <img src="docs/images/chain/qingya-repeat-hint.png" width="96" alt="晴芽靴边的小水圈"> | 雨靴 | <img src="docs/images/chain/qingya-repeat-end.png" width="96" alt="晴芽抬脚弹掉水珠"> 踢掉最后一滴水 |

提示出现后有 **6 秒**。不用追着小图标点，它不会挡住下面的窗口。没接也没关系，伙伴会继续自己的事。双击仍然聊天，拖动仍然能提起伙伴。暂停自主、关闭主动交流或刚放稳时也可以玩。

[试玩与打断](docs/desktop-playtest.md#部位接龙) · [给新角色配一组接龙](docs/character-packs.md#从一个部位接到另一个部位) · [图片来源](docs/images/README.md#0140-的部位接龙)

## 窗沿小剧场

**试着把伙伴放上宽窗沿，然后松开鼠标。** 让它安静待十来秒，看看它今天还有多少精神。星月会用尾巴钓起一颗星，晴芽会用伞尖钩起一滴水。累了，它们也会打盹。把伙伴放在桌面底角，还能看到翅膀或雨衣裹成的小窝。

![星月和晴芽在同样的窗边钓星、躲猫猫、跳到邻窗、落在低窗、午睡和裹紧小窝](docs/images/ledge/companions.gif)

| 你可以这样试 | 星月 | 晴芽 |
| --- | --- | --- |
| 把旁边的窗慢慢移近，留出脚下的位置，再移开 | 用翅膀挡住眼睛，偷偷探头 | 藏在青伞后，再露出脸 |
| 两侧都收窄，中间仍站得下 | 并拢小爪，展开双翼 | 踮起雨靴，用伞保持平衡 |
| 两扇普通窗口顶部齐平，间隔很小，站在相邻一端 | 抬爪指向对岸 | 用伞尖指路 |

想自己选方向，不必等它指路。右键伙伴，选 **一起玩 → 向左跳 / 向右跳**。方向变灰时，试着对齐两边的窗顶、把伙伴放近边缘，给上方留出空间。半空失去落脚点，伙伴会沿原来的弧线继续落下，你也可以伸手接住。

动图用了两份虚构档案和模拟窗口。夜空、星星罐和并排标签只在演示中出现。[查看试玩步骤与边界](docs/desktop-playtest.md#试试窗沿小剧场)

## 窗边游乐场

把伙伴放在普通窗口上沿，等它坐稳后拖动窗口。**左右是小列车，上下是小电梯**。试试停住，看星月怎样收翼，晴芽怎样扶住雨帽。

![两次独立领养的同一组手势，依次横移、下降、窗沿接住、轻摆与三拍回演](docs/images/play/companions.gif)

同一组虚构操作分别交给星月和晴芽。画面按两端核心返回的时间、位置和图格合成，风景、指针与拍数是演示标记。实际桌面只出现自己领养的那一位。

| 想玩什么 | 怎样试 |
| --- | --- |
| 窗沿接住 | 在空出的窗沿上方松手，让伙伴落下。再把脚直接对准窗沿轻放，比较两次落脚。 |
| 空中接住 | 在下落途中按住伙伴的身体，移动鼠标开始拖动。继续拎住一会儿，还会有一次小反应。 |
| 荡秋千 | 拎起来，平稳地向右、向左、再向右，每段横移约半个身宽。也能先向左。每次提起只回应一次。 |
| 学节奏 | 右键伙伴选「学节奏…」。点鼓面，或让鼓面保持焦点后敲三次空格。先快后慢，再试试先慢后快。 |

<p align="center">
  <img src="docs/images/play/star-input.png" width="306" alt="Mac 星月的小鼓，两个爪印亮起，还差一拍">
  <img src="docs/images/play/qingya-replay.png" width="300" alt="Windows 晴芽的小鼓，轮到晴芽回拍，第二只雨靴亮起">
</p>

每两拍隔 0.18 到 1.5 秒。最后一拍过 0.3 秒，伙伴按相同间隔回三拍。星月用两只爪子和星尾，晴芽用红靴和伞尖。全程无声，减弱动效时看鼓面上的三枚印记。

按 Esc、关掉鼓面或切到其他窗口就结束。等候输入时连续 12 秒没有有效敲击也会收起。只在鼓面聚焦时接收空格，不监听其他应用，不保存节奏，不用开启主动交流。

[两位伙伴的试玩步骤和边界](docs/desktop-playtest.md#窗边游戏) · [事件与动作对应](docs/starmoon.md#窗边游戏的十一段动作) · [怎样制作和检查回放](docs/images/README.md#0110-的窗边游戏)

## 同一只星月，三种落地方式

同样往右上方一甩，左边的星月展开翅膀，碰到墙就抓住。中间的星月会滑翔，碰墙后顺势滑下。右边的角色包只做了一张待机画面，也能跟手、落地、双击聊天。

![相同起点和松手速度，1.104 秒后分别抓墙、滑翔和落地](docs/images/three-landings.png)

三张画面用同一份星月原画，取自 macOS 与 Windows 核心逐帧一致的模拟回放。两种客户端共用一个事件表。**框架决定在哪里、何时触发，角色包决定怎样演。** 可以从一个待机动作开始，缺少的可选能力直接跳过，必要的物理过程照常完成。也可以为某个事件指定默认动作。

[从一个动作开始做角色包](docs/character-packs.md) · [查看 102 个事件码](libs/contracts/PACK.md#公开事件) · [28 种短反应场景](libs/contracts/POINTER.md#28-项场景与中断)

## 晴芽的雨天邮局

晴芽穿一件黄雨衣，帽顶长着两片嫩芽。点一下嫩芽，她抬眼追着一滴雨，结果雨珠砸在自己帽檐上。换个地方，点一下青伞，她会把伞撑起来，伸手试试雨还下不下。

<p align="center">
  <img src="docs/images/qingya.gif" width="880" alt="晴芽抬眼接住雨滴、撑伞听雨、双手递出一封信，再穿红雨靴跳进水里">
</p>

晴芽有 97 段动作。把她斜向上轻轻一甩，留够高度，看她在空中撑开青伞。和星月一样，正常领养的晴芽能保存本机状态。开发者通过 `--character-pack` 加载的副本仅供临时预览，退出就会清空。

[打开晴芽的试玩说明和滑翔演示](docs/qingya.md) · [查看三文件扩展包](assets/qingya/) · [查看逐帧原画](assets/qingya-source/prompts.md)

## 我的伙伴

右键伙伴，选择 **查看身份卡**。一个编号代表角色包，另一个编号只属于你领养的这位伙伴。给晴芽改名，伙伴编号不会变。个体资料只在本机保存，没有云同步。

<p align="center">
  <img src="docs/images/companions/identity.png" width="356" alt="身份卡分别展示这次领养的伙伴编号和角色包编号，均为模拟值">
</p>

## 伙伴先开口

两位伙伴的主动交流默认都关闭。两位都可以试读六款示例。开启后，20 句独白和 16 条带动作的邀请会根据时机出现。接受同一个邀请，星月和晴芽各有自己的回应。下面以星月为例。

**右键星月 → 设置 → 主动交流 → 看看示例**。试试「换一句」，翻看六种造型。手动示例都是独白，不用等待或授权，不记次数。下图左边是试读，右边是收到正式邀请后选择「告诉我」的短答。

<p align="center">
  <img src="docs/images/proactive/preview.png" width="320" alt="Mac 手账示例，星月说刚刚有个梦打了个滚，又睡回去了。">
  <img src="docs/images/proactive/secret-reply.png" width="320" alt="桌面上的短答。那颗星星呀，五个角都怕痒。">
</p>

真正收到邀请时，选左边，星月会回一句并做个原地动作，减弱动效时显示静态姿势。选右边，它就安静收起。单句和短答停留 **6 秒**，邀请等 **15 秒**。把鼠标停在气泡上就能慢慢读。自动出现的气泡不抢键盘焦点。

| 想怎样相处 | 在「主动交流」里选择 |
| --- | --- |
| 偶尔接一句 | 打开「允许主动说话」。星月会在互动结束后 30 秒到 10 分钟内找机会接一句。 |
| 忙完了再来 | 另行打开「参考本机空闲时长」。输入停顿 20 到 90 秒时，也可能听见它说话。星月只看距上次输入的时长，立即分档并丢弃原值。 |
| 留一句晚安 | 另行打开「允许晚安（21–23 点）」。当地时间 21 点到 23 点最多一句。23 点到次晨 8 点保持安静。 |
| 暂时别打扰 | 勾选「保持静音」，直到手动解除。若关闭主开关，还会清除其他选项。系统专注状态可能无法同步，重要场合请选「保持静音」。 |

<p align="center">
  <img src="docs/images/proactive/stretch.png" width="320" alt="Windows 薄雾邀请。如果选一起，星月就会伸个懒腰">
  <img src="docs/images/proactive/moon.png" width="320" alt="Windows 星夜气泡。月亮我替你挂好了。晚安，做个好梦。">
</p>

两次出现通常至少隔 **1 小时**。两次邀请都等到结束没得到回应，间隔会延长到 **3 小时**。抚摸、打开本地互动或明确回应后恢复。独白、手动关闭和中途打断都不增加未回应次数。时间到了仍要看场合，错过不补发。

上排来自 macOS 原生自测，下排来自 Windows x64 程序在 Wine 11 下的自测。全部使用虚构档案。主动交流默认关闭。框架保管[全部语料](libs/pet-core/src/speech/zh-CN.json)，选择何时说、说哪句。角色包提供接受邀请后的动画。缺少相应动作时，框架会跳过这条邀请。

[查看 36 句的出现条件和回应](docs/proactive.md) · [查看桌面试玩步骤](docs/desktop-playtest.md) · [了解频率和存档规则](libs/contracts/PROACTIVE.md)

## 星月的两种日常

同样在窗边等你，有的星月先扑向一颗星，有的把下巴往爪子上一搁，眯起眼睛。**双击星月**，名字下方会显示你们相伴了多少天、它的性格和最近的状态。关掉气泡，桌上只留一只星月。

<p align="center">
  <img src="docs/images/life.gif" width="820" alt="两份星月模拟档案同步回放。左边扑星时右边趴下打盹，睡醒重逢时分别扇翅膀和伸懒腰。">
</p>

两扇窗是同一角色的两份模拟档案，初始精力、心情和随机数起点相同。窗外的日月是演示背景。性格来自领养时的种子，平时怎样陪它玩，也会慢慢影响它的选择。

| 试试看 | 可以观察到什么 |
| --- | --- |
| 留一点时间给它自己玩 | 爱热闹的星月更常走跑、拨星或打滚。慢性子的星月更常趴着。精力低时，它会多休息，缓过来再玩。 |
| 摸摸头，或在它举起小爪时接掌 | 有效互动隔开至少 5 秒。常做的一种占了上风，近况里就可能写着「喜欢被摸摸」或「最近爱击掌」。换个玩法，习惯还能再变。 |
| 电脑休眠或正常退出应用半小时以上 | 回来时，如果它能安静站稳、自主活动已开启，可能原地伸懒腰或扇翅膀。它会等约 0.75 秒，让你先操作。不弹窗，不追鼠标。 |
| 在星月所在的屏幕进入全屏 | 识别到全屏后隐藏并暂停，回来时继续。仅全屏、锁屏或熄屏都不算一次离线重逢。普通最大化和其他屏幕的全屏不应打断它。 |

离开时星月会恢复精力，没陪它玩也不会扣心情。相伴天数从每位伙伴领养当天算第 1 天。此版有成长阶段计时，外形保持不变。

[查看星月的事件与动作](docs/starmoon.md) · [查看试玩清单](docs/desktop-playtest.md) · [了解性格和习惯如何影响选择](libs/contracts/LIFE.md)

## 同一只星月，六种语气

**双击星月**，一朵奶油云会从它头顶冒出来。点「撒个娇」，云朵就长出两只粉耳朵。再点「讲笑话」，月亮饼的故事会从一道闪电里蹦出来。

<p align="center">
  <img src="docs/images/bubbles/welcome.png" width="354" alt="奶油云，欢迎语用饱满的圆体，三个按钮分别带有挥手、爱心和笑脸">
  <img src="docs/images/bubbles/affection-1.png" width="354" alt="猫耳，撒娇的第一句询问能否靠近待一会儿，按钮有心形标记">
</p>
<p align="center">
  <img src="docs/images/bubbles/greet-4.png" width="354" alt="星夜，第四句问候写在深蓝的拱窗里，星月邀你找第一颗星">
  <img src="docs/images/bubbles/affection-3.png" width="354" alt="手账，第三句撒娇像一张贴着胶带的手写便笺">
</p>
<p align="center">
  <img src="docs/images/bubbles/joke-1.png" width="354" alt="漫画，第一句笑话用了闪电、爆花和粗黑体">
  <img src="docs/images/bubbles/greet-2.png" width="354" alt="薄雾，第二句问候说好巧，刚想和你说说话">
</p>

三枚按钮始终在原位，各自轮换四句话。想看完六种造型，刚打开应用时双击它，再点四次「打招呼」和三次「撒个娇」。短句会换字体，长句和按钮优先保证清楚易读。上图由 Mac 客户端导出，字形随电脑上已有的字体而异。

[查看每句的气泡和动作](docs/starmoon.md#双击与本地互动)

## 摸摸它，或让它飞一会儿

赶着点窗口里的按钮时，光标从星月旁边来回经过，它会照常休息或自己玩。想互动，把光标真正停在它身上，或直接点一下。

| 你的动作 | 星月的回应 |
| --- | --- |
| 从身边划过，或快速穿过身体 | 不会触发追逐。进入实体像素时光标会变成小手，离开就恢复。 |
| 停在身体上 | 正常待机时，停约 0.2 秒才抬头，停到约 1.2 秒有机会收到击掌邀请。 |
| 按住向斜上方甩，手还在动时松开 | 它先向前腾空，再展开双翼，下降后半程仍会向前滑。 |
| 甩向窗沿或桌面侧边 | 先碰到可站的窗沿就落脚，先碰到侧边且离地足够高就抓稳爬下。 |

<p align="center">
  <img src="docs/images/glide-compare.gif" width="768" alt="星月从同一位置以同一速度斜上飞出，旧版最后 0.4 秒竖直下落，新版继续向前滑行 35.7 个逻辑点">
</p>

图中是同一组松手数据的回放。默认大小下，从空中以水平和向上各 640 点/秒甩出，在无阻挡的示例里飞行约 3 秒，最后 0.4 秒仍前进约 36 点。你甩的方向、速度、离地高度和沿途窗口都会影响实际落点。

<details>
<summary>半速看星月怎样从趴卧起身、举爪击掌</summary>

<p align="center">
  <img src="docs/images/transition.gif" width="640" alt="半速对照。左边 0.4.0 直接趴下，举爪前短暂趴回去。右边 0.4.1 先伸前爪再伏低，起身后坐稳接住击掌。">
</p>

两段回放用相同的模拟操作。本版沿用右侧的起身和转身姿势，抬头前多等 0.2 秒确认指针停留。勾选减弱动效后会跳过中间姿势。

</details>

### 小手出现时，试试摸不同的地方

鼠标碰到星月时会变成小手，移到透明处就能直接操作下面的窗口。等它正面坐好，单击想摸的部位。

| 摸摸这里 | 头顶和耳朵 | 脸颊和鼻尖 | 肚皮 | 小翅膀 | 脚垫和前爪 |
| --- | --- | --- | --- | --- | --- |
| 星月会 | 眯眼蹭蹭，冒出爱心 | 打出星星喷嚏，闪出星光 | 翻身打滚 | 扇翅膀 | 伸爪轻拨 |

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

右键点星月，打开 **「表演」** 就能选一个节目。除了击掌，另外五种小动作平时也会自己出现。它会少选刚做过的事，轮换同类里的动作。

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
- **你刚挪过它**，它会暂停自主走跑 5 分钟。它仍会做原地小动作，也会回应触摸。想马上看它跑，右键选「小跑几步」。安静期结束后，它会在底边或能站稳的窗沿自主散步、偶尔小跑。

### 让星月飞一段

同一处松手，先慢后快和先快后慢，会飞出不同的弧线。试着向斜上方甩，**手还在动时松开**。星月会借着惯性上升，到了最高处展开翅膀，缓缓滑下来。停稳再松手就会直落。

<p align="center">
  <img src="docs/images/toss.gif" width="640" alt="从同一位置斜上轻甩、中速甩和快甩，依次横移约 117、271 和 349 个逻辑点">
</p>

在半空靠近左右边缘试一次。星月撞到侧边且下面还有至少半个身位时，会立刻抓稳，先停一拍再滑下去。若先遇到足够宽的可见窗沿，就在那里收翅落脚。靠近底边时会顺势落地。[看同一条轨迹如何被侧边或窗沿接住](docs/images/catch.gif)

落差大时，可以看见星月交替松爪，连滑几步后用力抓稳一次，快到底边再慢下来。下面两次都从相同高度开始，数字表示已经滑下的距离。

<p align="center">
  <img src="docs/images/tempo.gif" width="700" alt="从同一侧边下降 320 点。旧版每阶一样长，新版先抓紧再连滑，途中重新抓牢，贴底减速。">
</p>

| 在哪儿玩 | 你来试试 | 星月的反应 |
| --- | --- | --- |
| 空中 | 斜向上甩，手还在动时松开 | 先升后降，出手越快、越高，通常滑得越远。竖直向上甩时沿原路下降。 |
| 底边 | 刚打开时留它自己玩一会儿 | 它会正面坐着或趴着，偶尔张望、拨星、跳起来扑星，散步后转回正面。 |
| 左右两侧 | 拖到侧边中段，停一下再松手 | 藏起半个身子，探头看你约 2 秒。下方空间足够时，一阶一阶往下爬。 |
| 顶边 | 轻放在屏幕可用区最上方 | 伸爪抓住顶边，闪出星光，挂约 4 秒再松爪。 |

贴边时让星月的外框距屏幕可用区边缘不超过 10 个逻辑点。角落优先挂顶。随时可以抓住看得见的身体把它抱回来。暂停自主活动、减弱动效或打开互动气泡时，贴边玩法会暂时关闭。

<details>
<summary>看动图 · 星月怎样在边缘捉迷藏</summary>

<p align="center">
  <img src="docs/images/edges.gif" width="510" alt="左、右两侧的星月分别探头爬下，中间的星月抓住顶边，再展翅落地">
</p>

三段动作并排回放。试玩时桌面上只有一只星月。

</details>

动图使用星月的动作帧和本地核心算出的轨迹。背景、指针、标注和窗口是演示场景。

## 和星月打个招呼

平时桌面上只留伙伴，身边没有常驻按钮。双击打开本地互动，想听个笑话，就点「讲笑话」。

<p align="center">
  <img src="docs/images/interaction.png" width="403" alt="星月头顶的漫画气泡展示相伴天数、性格和近况，它正在讲月牙的笑话">
</p>

| 想做什么 | 试试这个动作 |
| --- | --- |
| 摸摸它 | 单击耳朵，它会眯眼蹭蹭你。 |
| 挪开它 | 按住身体拖动，再松开。想点下方的按钮，移开星月后再点一次。 |
| 试读一句 | 右键 → 设置 → 主动交流 → 看看示例。可随时勾选「保持静音」暂停已开启的主动交流。 |
| 陪它聊两句 | 双击后选「打招呼」「撒个娇」或「讲笑话」。按 Esc 收起气泡。 |
| 让它安静一会儿 | 右键选「暂停自主活动」。同一菜单还能改名、调整大小、减弱动效或退出。 |

<details>
<summary>换个昵称，翻翻手势图鉴</summary>

右键星月就能改名。把新名字写在吊牌上，点下爪印保存。打开帮助，翻到手势图鉴，试试抚摸、接掌和斜上甩。Mac 的窄屏图鉴可上下滚动。

<p align="center">
  <img src="docs/images/rename.png" width="312" alt="macOS 改名吊牌，青绿色的保存键上有一枚爪印">
  <img src="docs/images/help.png" width="450" alt="macOS 手势图鉴，左页列出四种操作，右页说明互动玩法">
</p>

</details>

<details>
<summary>看看 Windows 上的打招呼、改名和手势图鉴</summary>

<p align="center">
  <img src="docs/images/windows-chat.png" width="340" alt="Windows 互动气泡显示相伴天数、性格和问候，昵称只出现在状态区">
</p>

<p align="center">
  <img src="docs/images/windows-rename.png" width="310" alt="Windows 的昵称吊牌，测试昵称为月亮糖">
  <img src="docs/images/windows-help.png" width="425" alt="Windows 的手势图鉴，右下角可以合上书页">
</p>

这三张图来自 Windows x64 客户端在 Wine 11 下的自测，昵称均为虚构示例。

</details>

## 星月的 86 段动作和 8 张过渡姿势

![星月 86 段动画按清单顺序分六组展示，每组有 96 和 104 点两种尺寸](docs/images/actions.png)

每组从左到右最多 16 段。浅底为默认的 96 × 96 逻辑点，深底为可选的 104 × 104。最后一组有六段。星月共有 262 个逻辑格，含 8 个过渡格。复用相同画面后占用 256 个物理格。点击图片可放大，手势与边界见[桌面试玩清单](docs/desktop-playtest.md)。

### 给星月增添新反应

星月的每个反应都可以沿着「事件 → 动作 → 序列帧」查到。例如点击脸颊会触发星星喷嚏，清单决定用哪几格画面、每格播多久。给已有事件换动作，或给菜单和触摸区增加一段表演，都可以只修改星月自己的包。

[用星月的画面编排一次挥爪](docs/character-packs.md) · [角色包格式](libs/contracts/PACK.md) · [星月动作清单](assets/starmoon/manifest.json)

## 下载与启动

| 适用系统 | v0.15.0 启动方法 |
| --- | --- |
| [macOS 14+ · Apple Silicon](https://github.com/lyhxiangyang/PetVerse/releases/latest) | 下载文件名中含 `macOS-arm64` 的 ZIP，解压后打开 `PetVerse.app`。应用内含两个角色包，采用临时签名，未经公证。 |
| [Windows 10 1703 及以上版本或 Windows 11 · x64](https://github.com/lyhxiangyang/PetVerse/releases/latest) | 下载文件名中含 `Windows-x64` 的 ZIP，完整解压后双击 `PetVerse.exe`。请保留同目录的 `pet_core.dll` 和两个完整的角色目录 `starmoon/`、`qingya/`。程序未签名。 |

在[正式发布页](https://github.com/lyhxiangyang/PetVerse/releases/latest)核对版本、验证范围和 `SHA256SUMS`。系统可能限制运行，请保留系统安全设置。日常提交只做检查。候选打包与正式发布均按仓库所有者的明确要求分别进行。

**找不到伙伴了？** 在 Mac 菜单栏点月亮，选「找回桌宠」。在 Windows 通知区域单击伙伴头像。也可以重新打开应用。昵称和互动状态保存在本机，两台电脑各自领养。

**伙伴能看到什么？** 客户端在本机处理伙伴自身的鼠标事件，拖动时短暂使用松手前的位置来计算速度。窗沿和全屏判断使用窗口几何、前后顺序与系统状态通知。它不截屏，不后台追踪鼠标，不保存窗口标题或操作历史，也不上传档案。圆角、透明窗口、无边框全屏以及系统漏发的显示状态通知都可能影响判断。找不到可用窗沿时，伙伴仍可在桌面底边活动。

双击的 12 句本地预设回应与主动交流的 36 句互不占用。习惯记录的是互动偏好，不读取聊天内容。成长外形、自主跨屏、模型自由对话和用户长期记忆仍在规划中。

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
| Windows x64 | Visual Studio 2022 C++ 桌面开发工具、Windows SDK、PowerShell 7、MSVC x64 Rust 工具链，在 x64 开发者终端执行 | `dist/win/PetVerse.exe`，保留同目录的 `pet_core.dll`、`starmoon/` 和 `qingya/` |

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

开发版在 `profiles-0.16.sqlite3`（`PV16`，`user_version=4`）保存一位伙伴。`pet_life` 保存个体状态，`pet_proactive` 保存开关、最近显示时间、未回应次数和去重记录。手动试读不更改这些值。节拍、跨窗路线和提示进度只在本次会话有效。详见[本地个体和离线结算](libs/contracts/LIFE.md)、[主动记录](libs/pet-core/src/store/PROACTIVE.md)。

共享核心提供 55 个导出函数，接口见 [pet_core.h](libs/contracts/pet_core.h)。同一会话串行调用，以绝对逻辑点传入可用区和拖动位置。宿主按松手前 48 毫秒的指针位置差计算双轴速度，短甩用实际有效跨度。向右、向下为正，停稳 50 毫秒传零。通过 `pv_release_2d` 松手。`pv_windows` 提交前后有序的窗口矩形，`pv_support` 返回当前落脚窗口。`pv_roam_scene` 按需确认起飞和着陆条件，采样失败时放弃这次飞行。`pv_ledge` 负责窗边动作、角落及手动和自主跨窗，`pv_ledge_pair` 提供动作前两拍的物理格，`pv_ledge_api_version` 返回 1。`pv_chain_api_version` 返回 1，`pv_chain` 用于启用接龙、确认提示实际出现及在操作中断时撤回提示。`pv_bubble_api_version` 返回 1，`pv_bubble` 处理面板、每轮输入和状态读取。

`pv_companion_api_version` 返回 1。`pv_companion` 分别启用自主跨窗、托泡泡和听拍，处理地面自玩时的状态、按下与取消。沿用两份内置包及 102 个非零公开事件码。详见[自玩与加入](libs/contracts/COMPANION.md)。

正常启动用 `pv_local_identity` 只读查询。首次打开时显示两位伙伴的肖像，确认后才加载所选图集。`pv_pack_create` 按 Pack API 6 编译 schema 7 清单，也能读取合规的 schema 6 包，`pv_pack_is_bundled` 校验内置清单，宿主再核对目录、包编号和图片摘要。`pv_open_pack_ex` 以 `PV_OPEN_SINGLE` 打开正式会话。`pv_identity` 提供当前伙伴编号和激活代次，`pv_life_sync` 同步时钟与可见状态。普通触摸按下时 `pv_probe_touch_v2` 记录画面和部位，确认单击时调用 `pv_commit_touch`，双击或拖动时调用 `pv_cancel_touch`。`pv_step_v2` 返回实际事件、片段、图格、朝向和输入印记。`next_ms` 为零时等下一次事件。鼓面通过 `pv_echo` 传入点拍并取回进度。拖动与敲击前按清醒时间结算一次，切屏等同步边界通过 `pv_play_reset` 撤销临时动作，地面自玩另用 `pv_companion` 取消。详见[交互契约与回放用例](libs/contracts/POINTER.md)。

`npm run test:core` 运行 Rust 测试及 C11、C++17 联库检查。构建核心后可用 `node --test assets/tests/author-core.test.mjs` 运行真实制包回归。双端自测在临时目录分别领养星月和晴芽，验证重启、偏好与禁止切换。从同一份星月素材生成挥爪与单帧对照，另用几何色块核对图格、基线与动作时钟。测试包不随应用分发。

</details>
