# 晴芽的逐帧原画

晴芽是 PetVerse 原创的雨天信使。她戴着有两片嫩芽的黄雨帽，穿着红雨靴，手里有一把短青伞。以正视初稿为起点，用内置 `image_gen` 开启 `transparent_background` 绘制独立姿态，核对左右脚交替、伞柄方向、手指数目和水滴。姿态按每行从左至右、从上至下读取。原画保留选帧前的完整画纸，成品只收录[动作表](../tools/qingya/motion.mjs)实际使用的格子。已选画纸随[仓库许可](../../LICENSE)提供。

[合图工具](../tools/qingya/build.mjs)离线重建时直接读取本目录的 PNG。生成提示用于记录创作过程，重新生成会产生差异。

## 共用角色描述

从打招呼到送一封晴天，除初稿与修订说明外，分镜在这段英文描述后接各自的排格要求。

```text
Use case: identity-preserve, production-quality hand-drawn cel animation sprite art. Reference 1 is the exact approved anime rain messenger character, Qingya. Keep her identity, proportions, and tight, colorful ink-and-cel style PERFECTLY. Jewel honey amber eyes, expressive rosy face, short outward-swept dark teal bob, glossy saturated sunflower YELLOW hood always up, TWO emerald leaves on a thin sprout from crown of the hood, yellow bell raincoat with TWO dark brown toggles and pockets, navy shorts, big bright RED rain boots. One short teal turquoise umbrella with curved J-handle. Same chibi proportions as model, hooded head width just over half the standing height. Simplified strong shapes, stable high-contrast silhouette, fine dark colored linework, soft rich painted cel highlights. NOT a sticker, no white borders. Never change outfit. No labels, text, markers, motion lines or frame dividers, no floor or shadows. REAL transparent background, individual isolated figures with crisp edges, generous empty alpha margins between rows and columns and around all edges. No extra characters or objects. No clipping anywhere, keep all sprout tips and shoes completely inside. All frames are at a single scale, one character once per cell. Show animation keyframes, with genuinely different gesture and acting, no camera changes.
```

## [打招呼、站立与坐下](home.png)

参考图为项目原创的晴芽正视初稿。

```text
Use case: identity-preserve, game sprites. The LEFTMOST original character in the supplied casting lineup is the chosen heroine. Create her first transparent hand-painted cel animation keyframe sheet. ONLY THE LEFTMOST YELLOW RAINCOAT GIRL repeated nine times in a strict 3 x 3 evenly spaced grid with invisible squares. No other characters.
Keep the exact same adorable Q version of a little rain courier: charismatic honey amber sparkling anime eyes, rounded face and rosy cheeks, big dark ocean-teal short outward flick bob framing her face, hood worn up, golden sunflower yellow waterproof A-line raincoat with EXACTLY TWO chunky brown toggles and two low square pockets, a clearly visible fresh green two-leaf sprout standing out from the top of the hood, shiny cherry red wellington rain boots, tiny navy shorts. ONE closed short turquoise teal umbrella with a J curve handle in her right hand (on viewer's LEFT), point down with the tip near her foot. The umbrella always remains at her side. Preserve the reference chibi proportion, head height roughly 45% of full standing height. Outstanding clean anime game sprites; saturated colors, crisp smooth dark colored outer ink lines, opaque graphic cel shading with beautiful highlights. Human character. No writing, labels, shadows, floors, stickers, or scenery. Genuine transparent background.
Composition critical: square canvas subdivided mentally into nine equal SQUARE slots, one full-body centered sprite in each with at least 9 percent transparent margins on all four sides of each cell, NO cropping. Top and bottom generous negative space. Aligned feet at 91% of each cell height. Preserve exactly the SAME head size across standing, bending and seated frames. The seated positions are LOWER and have empty space above. Each row is a related sequence; tiny controlled changes and consistent character design. Camera locked straight on.
ROW ONE, left to right: (1) neutral standing portrait exactly the reference, joyful open smile, free hand at hip, furled umbrella vertical. (2) EXACT SAME standing pose, gentle closed-mouth smile and eyes open. (3) EXACT SAME standing pose blinking, eyes shut with curved lashes, relaxed little smile.
ROW TWO: (4) transition to sit: bends both knees in a half crouch, free hand out for balance; (5) sinks into a low squat with boots planted and knees together, still holding the umbrella; (6) sits down, bottom on ground, both chunky red boots facing forward, left hand on her knee.
ROW THREE: calm sitting pose for desktop idle animation. (7) Sitting comfortably on the ground, boots forward, her closed turquoise umbrella propped to the viewer's left in her right hand, big shiny eyes open and small happy smile. (8) Identical seated pose blink with closed eyes and rosy cheeks. (9) Identical seated pose with an open happy smile looking slightly up at her own sprout which bends a little to one side. DO NOT make a chair, a shadow, any pedestal or any background at all. Maintain animation model consistency, genuine clean transparent cutouts with total isolation.
```

## [被提起与在空中调整姿势](air.png)

参考[home](home.png)。

```text
Output SQUARE canvas equally subdivided into an invisible 3 x 3 grid, exactly NINE full-body sprites. Each centered in the middle of its own square at x and y of 16.7%, 50%, 83.3%. Occupy up to 80% per cell both dimensions, leave a margin on ALL four sides of EVERY sprite.
Make NINE distinct hand-drawn airborne reaction cels of the rain courier. HOLD and FALL. Nothing hooks her clothes. Her whole body is airborne, supported off-screen by the mouse cursor, do not draw any cursor, hands from the sky, string or suspension props. ONE closed teal umbrella in one of her hands, no open canopies. Modest fully covered outfits. Do not draw a floor. Sprout is green with two leaves, and big yellow hood remains on. Animated highlights, jewel eyes, true human gestures and clear readable boot poses.
ROW 1 (1,2,3) quick pickup from sitting into the air: (1) startled sitting with wide eyes, holds the closed umbrella horizontally against her chest, soles tilted forward. (2) both knees start to extend under her raincoat, still hugging the turquoise closed umbrella across her chest, mouth a little O. (3) front-on, dangles weightlessly with legs down, arms hugging the same closed umbrella diagonally at chest, her sprout stands up.
ROW 2 (4,5,6) continuous held reaction: frontal, squishy lower cheeks. She hugs the same FOLDED teal umbrella diagonally across her chest with both hands. (4) legs dangle to the left, curious gaze to the upper right. (5) legs directly under her, toes inward, eyes blink and her sprout bobs down. (6) legs swing gently to the right, looks UP at viewer with impatient, puffed rosy cheeks, little pout.
ROW 3 (7,8,9) dropped from height, startled and about to pop open the umbrella. Her body rotates toward the RIGHT in the air. (7) shocked, arms go wide, legs fly out, closed umbrella to our RIGHT. (8) tightens her grip on the curved handle near right shoulder, raises the furled umbrella pointed up to the viewer's RIGHT, boots bend underneath with the air rushing upward. (9) lifts the vertical teal folded umbrella high on viewer's RIGHT, opens her mouth in determination; tip of furled umbrella just beginning to bloom above the hood. These are AIRBORNE floating weightless character poses.
Separate all nine fully. No touching, no cropping, leave transparent padding.
```

## [张伞和随风摆动](glide.png)

参考[home](home.png)。

```text
Output SQUARE canvas equally subdivided into an invisible 3 x 3 grid, exactly NINE full-body sprites. Each centered in the middle of its own square at x and y of 16.7%, 50%, 83.3%. Occupy up to 80% per cell both dimensions, leave a margin on ALL four sides of EVERY sprite.
Animate Qingya unfurling her teal parachute umbrella and sailing in a breeze TO THE RIGHT. Facing front-right three quarters. Full body airborne, feet NEVER planted, flying to viewer's right. Critical: each umbrella is held by its shaft in a real hand at one side of the face, hand CONNECTED to its own shaft, canopy ABOVE the entire head, do NOT intersect the head. Same oversized beautiful richly TURQUOISE paneled rain umbrella with little scalloped edges in every fully opened frame, a simple compact arc shallow dome, wide as one and a half times her hood, so that it actually looks like a parachute. Both red boots fully visible in air. Keep scale CONSISTENT in ALL cells including those with closed umbrella. Each of the THREE ROWS is part of ONE sequence:
Top left to right: (1) ascent, surprised, legs drawn up, one hand holding the FURLED upright umbrella upward like a wand with point above head, free arm out. (2) near apex, umbrella begins to open in a narrow inverted V shape above her, both hands lifting its handle, astonished eyes. (3) umbrella is half-open above her head, knees drifting back, eyes squeezed shut, anticipating lift.
Middle left to right: (4) pop! fully open above, she squints with glee, her body hanging straight down on its handle. (5) eyes open in delight, umbrella tilts slightly to the right, both boots stream back toward LEFT a little as the wind carries her to the right. (6) strongest forward drift, open smile and big amber eyes, yellow hem and legs arc back to the LEFT, with knees bent, dangling from the open umbrella.
Bottom left to right: (7) happy gentle pendulum swing beneath the SAME fully open umbrella, legs bent, slightly apart. (8) both boots now swing forward to screen RIGHT beneath the same canopy, amber eyes bright. (9) prepares to land, feet forward/down, knees slightly flexed, fully open teal umbrella still overhead.
All nine silhouettes separate. Strict THREE columns exactly THREE rows.
```

## [跳起踩水](splash.png)

参考[home](home.png)。

```text
Output SQUARE canvas equally subdivided into an invisible 3 x 3 grid, exactly NINE full-body sprites. Each centered in the middle of its own square at x and y of 16.7%, 50%, 83.3%. Occupy up to 80% per cell both dimensions, leave a margin on ALL four sides of EVERY sprite.
A charming, fluid one-shot animation sequence 'the puddle stomp' in NINE distinct drawings. Entire character facing directly at viewer, centered, all with the same closed folded teal umbrella held outward on viewer's LEFT in her right hand, and other arm reaching to viewer's right for balance. Keep her face, hood size, and sparkly eyes EXACTLY as the model. Consistent red rainboots with grips. One single umbrella per drawing, always furled. Both soles and the blue water splash need to be inside the same frame. Show only clean bright saturated turquoise and sky-blue stylized water with white specular highlights and thin outline; transparent outside droplets. No floors, no dark shadows and no glows.
Row 1 = anticipation; (1) front standing looks down and bends knees slightly. (2) lifts one boot high, one leg supporting, free hand spreads wide in preparation. (3) little airborne hop, big smile both legs bent, boots clear of ground; no splashes yet in this row.
Row 2 = 3 consecutive frames of heel impact. (4) lands on BOTH boots, knees starting to bend, a tiny triangular blue splash on each side at sole level. (5) crouches low and closes her eyes, IMPACT, the biggest single frame of two very distinct bold turquoise arcs of water springing OUTWARD from the soles on BOTH sides, NEVER covering her face or red boots. (6) deep squatting stance, opens eyes, pretty curling crest separates into bold blue droplets at waist height on both sides, boots planted. The water is a compact sprite-bound effect, never reaching the edge of the slot.
Row 3 = follow through. (7) still low, back straightens, several simple rounded blue droplets fall on both sides reaching boot level, smiling eyes. (8) crouching, last two blue drops at boot tips, delighted open mouth, hair settles. (9) she settles to SIT on the ground with boot soles forward and a laughing eyes-closed smile, holding the closed umbrella on her right, matching the seated pose in the model, water gone.
Use a wider silhouette as needed by making ALL the drawings a little smaller in the frame. Do not crop a single droplet. Nine distinct key drawings. There must be generous transparent air between rows and columns.
```

## [行走的起步与支撑](walk.png)

参考[home](home.png)。

```text
Output WIDE 2:1 canvas equally subdivided into an invisible FOUR COLUMNS by TWO ROWS grid, exactly EIGHT full-body sprites. Centers along x at 12.5%, 37.5%, 62.5% and along y at 25%, 75%. Fit each entire pose inside its own square with over 10% empty padding on all sides including top and bottom. No overlap.
An EXACT eight-frame normal paced WALK CYCLE in perfect right-facing SIDE PROFILE for this rain messenger, in a strict 4 by 2 grid of 8 separated full-body drawings on transparency. She is walking toward the viewer's RIGHT in EVERY frame, in a genuine two-legged human walk. NEVER looking at viewer, cute little nose right, ONE honey eye visible. One closed folded teal umbrella in the visible near hand, held low by its curved handle, pointed diagonally back down toward viewer's LEFT, trailing BEHIND her, swinging a little in counter-action to the near leg. ONE other arm swings naturally. Jacket flaps and two leaf sprout gently swing. Same smile and determined amber side gaze all frames, same scale, hands, hood and outfit. Strong red boots. Distinguish the NEAR leg by its bright red glossy rainboot with a side buckle, FAR leg by a slightly deeper red shadow. This is not running. Keep the legs cleanly separated in silhouette, only two legs and two boots. Every drawing has at least one boot on the invisible baseline.
First row: (1) CONTACT A: NEAR boot stretched far ahead to RIGHT heel down, FAR boot far behind on tiptoe, near arm trails BACK. (2) DOWN: near leg planted well in front and bends, far heel starts to lift. (3) PASS: near leg vertical under hips, far knee passes bent with foot off ground behind shin, umbrella swings through. (4) UP: near boot on toes slightly behind, far knee raised FORWARD, near hand swings toward front.
Second row: (5) CONTACT B: FAR boot stretched far out to RIGHT heel down, NEAR boot far BEHIND to LEFT toe touching ground, near hand FORWARD. (6) DOWN: far boot ahead supporting, near leg visibly behind and bending, heel lifting high. (7) PASS: far boot planted underneath the hip, near knee curled forward red foot lifted. (8) UP: far boot on toe slightly behind, near knee in front reaching out into the next step.
Emphasize clearly different leg positions and arms. Foot baseline must fit inside each cell. Eight unique game-ready walk keys in 4x2.
```

## [奔跑的腾空与支撑](run.png)

参考[home](home.png)。

```text
Output WIDE 2:1 canvas equally subdivided into an invisible FOUR COLUMNS by TWO ROWS grid, exactly EIGHT full-body sprites. Centers along x at 12.5%, 37.5%, 62.5%, 87.5% and along y at 25%, 75%. Fit each entire pose inside its own square with over 10% empty padding on all sides including top and bottom. No overlap.
A lively, energetic eight frame RUN CYCLE of this little raincoat character looking toward screen RIGHT in EVERY drawing. Perfect SIDE PROFILE moving right. Strict 4x2 grid. Her hood stays up, the green sprout is swept toward the left, she has an excited laughing mouth and ONE amber eye. She leans forward. A short FOLDED turquoise umbrella held firmly in the near hand, pointing BACK to left and trailing like a baton with the hand swinging naturally (no blade, it has a curved hook). Slight wind lifts coat tails behind. Bright cherry-red near boot (side buckle) and shadowed deeper red far boot. Exactly two legs, two arms and two feet. Distinct from walking: running has clearly visible SUSPENDED moments. Actual jointed human running gait. Keep scale steady, do not stretch her body.
Top row from left to right, first half of sprint: (1) classic leaping EXTENSION, nearer leg REACHES to viewer's RIGHT far in front, far leg flung backward toward LEFT in air, near arm trailing left. (2) IMPACT: near boot contacting ground in front, far heel tucked high behind. (3) DOWN: low body, near boot flat under hips bent, far knee is bending FORWARD, supporting her weight with one leg. (4) PUSH: taller stance, near leg extends backward toes down, far knee brought way up to her chest.
Bottom row: (5) SUSPENDED full opposite stride: far knee and foot stretched WAY FORWARD towards viewer's RIGHT, nearer boot extended far BEHIND toward LEFT and off ground, near hand swings FORWARDS. (6) IMPACT: far foot lands in front, nearer heel flies up almost touching the back of her coat. (7) DOWN: far leg supports as near leg folds tightly under, body comes down a bit. (8) PUSH OFF: near knee in front kicked high, far boot on tiptoes behind to LEFT, heels about to lift.
Use dynamic distinct poses but same size. No illustrated wind, no marks, no droplets, no background or labels, all separated by wide transparent air. Four columns, two rows.
```

## [行走和奔跑的另一侧步态](step.png)

参考[walk](walk.png)和[run](run.png)。

```text
Output WIDE 2:1 canvas equally subdivided into an invisible FOUR COLUMNS by TWO ROWS grid, exactly EIGHT full-body sprites. Centers along x at 12.5%, 37.5%, 62.5%, 87.5% and along y at 25%, 75%. Fit each entire pose inside its own square with over 10% empty padding on all sides including top and bottom. No overlap.
Create ONLY the missing OPPOSITE STEP of an animation cycle, eight cels total. Side view profile walking to the RIGHT. All faces facing RIGHT as the references. The prior sheet repeatedly shows the same step with bright boot forward. HERE REVERSE THE LIMBS, NOT THE HEAD. ALL EIGHT images: the BRIGHT VERMILION BOOT on her visible nearest RIGHT leg with a bright buckle starts on the LEFT of the picture, trailing BEHIND below her yellow coat tail. The DARK SHADED WINE boot of her hidden FAR leg starts in front of her on the RIGHT. IMPORTANT: the near arm with folded turquoise umbrella swings distinctly FORWARD, fist just in front of chest on RIGHT of frame and the tip of the short downward umbrella angling across her coat toward image left. Give the turquoise umbrella room. No other props. The far arm is trailing to the left or hidden behind her. Draw a real change of pose between each frame; from one step in opposite phase to the next. Do not mirror, show ONE eye and nose pointing right in every frame.
TOP ROW: four poses WALKING UPRIGHT to the right, gentle closed smile, same as reference 1 in size. (1) One long step right, nearest brightly lit boot is BACK on LEFT (heel up), far shaded burgundy-red boot in FRONT on RIGHT touching on heel. (2) Shaded boot flat in front supporting her, visible bright knee bends and lifts the bright heel behind on LEFT. (3) Shaded boot on ground supporting her under hips, the bright boot from behind swings past it overlapping in front, knee bends. (4) middle of stride – bright red knee high and forward, shaded boot pushes off from back LEFT as umbrella swings back to left.
BOTTOM ROW: four poses RUNNING FAST leaning forward with open mouth wide happy smile to RIGHT, as energetic as reference 2. (5) flying leap, nearest bright boot outstretched all the way back LEFT, far boot extended in front to the right in deep shade. (6) nearest white-lit bright red boot behind kicked way up to touch the seat of her coat, FAR burgundy boot planted below chest in front. (7) nearest knee crunched under body running, on top of the far supporting darker boot. (8) raised bright knee reaching up and forward, shaded back boot pushing off ground. Motion actually comes from the joints. Two arms, two boots, one umbrella held in one hand per cel. Do not switch characters, no text anywhere.
```

## [嫩芽接住一滴雨](bud.png)

参考[home](home.png)。

```text
Output SQUARE canvas equally subdivided into an invisible 3 x 3 grid, exactly NINE full-body sprites. Each centered in the middle of its own square at x and y of 16.7%, 50%, 83.3%. Occupy up to 80% per cell both dimensions, leave a margin on ALL four sides of EVERY sprite.
A special hand-drawn reaction animation called "sprout catches a raindrop". Preserve EXACTLY the seated pose of the BOTTOM LEFT drawing of the reference throughout. Head on, sitting with both red boot soles facing us, yellow rain hood and the two green leaves fully visible; curved handle of short CLOSED turquoise umbrella to viewer's LEFT, its tip resting beside the left boot; other hand on bent knee. Camera locked, body and both boots fixed in place for nine cels; only the eyes, mouth, head inclination, and two-leaf seedling move. Keep this ONE pose at the SAME scale and baseline. Hero prop is her TWO GREEN LEAVES at the TOP of the hood, big lively fresh green shapes with a bright single blue raindrop. The leaves are a bending spring fixed to the center top of her yellow hood. NO symbols.
Top row: 1. Looking upward curiously at the two leaves upright, big amber eyes, an expectant little mouth. 2. Her eyes dart left, sprout is bending LEFT; a SINGLE visible clear, saturated blue teardrop jewel rests on its left leaf. 3. The weight of the blue drop bends that leaf all the way down toward screen LEFT, she tilts head that way, eyebrows worried.
Middle row: 4. The sprout springs straight upright, both leaves raised and the blue drop bounces just above them. Eyes startle upward. 5. The sprout bends FAR to screen RIGHT, with the same plump blue drop now sitting on its right leaf, she watches with mouth forming an O. 6. A single little blue raindrop FALLS from the right leaf ONTO THE FRONT OF THE YELLOW HOOD, her eyes close in anticipation.
Bottom row: 7. She scrunches her eyes closed as the blue rain drop pops on the hood edge above her face in a small stylized blue splash; sprout bent low. 8. She laughs, eyes happily shut, 2 tiny blue drops fly to the side of the cheek, the leaves fling upright. 9. One eye winks adorably at the viewer. The sprout is back to normal, no water. Keep graphic, clear at small scale, with room for the sprout at the very top. The drop is NOT a sweat emoji. True transparent negative space between every drawing and the margins.
```

## [抱伞小憩和伸懒腰](rest.png)

参考[home](home.png)。

```text
Output SQUARE canvas equally subdivided into an invisible 3 x 3 grid, exactly NINE full-body sprites. Each centered in the middle of its own square at x and y of 16.7%, 50%, 83.3%. Occupy up to 80% per cell both dimensions, leave a margin on ALL four sides of EVERY sprite.
Sequence of NINE cels of her growing sleepy, hugging her umbrella, waking up and stretching. EXACTLY same character, BOTTOM LEFT pose of model is your start. She is always seated directly on the ground with her red boots clearly visible, both soles downstage, chibi raincoat closed over her knees. Hood and double sprout stay on. A SINGLE short closed teal umbrella stays with her, held close. Separate square composition for each frame, no objects touching neighbors. Keep scale consistent across postures.
Top row: (1) Yellow-hooded girl sits as model, holding closed teal umbrella on viewer's LEFT with right hand, rubs one sleepy eye with her free fist. (2) eyes half-closed, big adorable yawn, little free hand in front of mouth. (3) smiling, holds the CLOSED teal umbrella diagonally across her chest with both hands as if a favorite soft pillow, starting to get cozy.
Middle row: (4) opens eyes wide and looks at us tenderly while nuzzling the closed umbrella, knees brought up to her chest. (5) half lidded, curls up a little more, hugging her knees and the same umbrella, rests a cheek on the handle, tiny smile; two leaves begin to droop. (6) Same curled up seated pose as 5, eyes closed asleep, head leans and chin rests on her forearms, the two leaves curl down softly. Umbrella tip on ground. Warm snug feeling.
Bottom row: (7) Still asleep, huddled beneath her yellow hood with both boots together and the umbrella in the crook of her arms like 6, her head nods a little deeper and sprout droops. (8) Lifting sleepy head, blinks one eye open, hair a little tousled, still cuddling the closed umbrella. (9) Seated happy wake-up BIG STRETCH, mouth open, eyes closed happy curves. BOTH hands holding the CLOSED teal umbrella flat across high ABOVE HER HEAD like a baton. Keep tip, hook, elbows, sprout and soles fully within her cell. Absolutely NO letters, no sleep bubbles, no "Z"s, no hearts, no symbols, no floor dots. Solid animation cels on true transparency.
```

## [手臂换向与过脚](middle.png)

参考[walk](walk.png)和[step](step.png)。此处保留原始分镜说明和修正多余手部的要求，只收录修订稿。

```text
Output WIDE 2:1 canvas equally subdivided into an invisible FOUR COLUMNS by TWO ROWS grid, exactly EIGHT full-body sprites. Centers along x at 12.5%, 37.5%, 62.5%, 87.5% and along y at 25%, 75%. Fit each entire pose inside its own square with over 10% empty padding on all sides including top and bottom. No overlap.
Draw real IN-BETWEENS for a little girl in rain gear walking and running to the RIGHT of screen in PROFILE. Create the missing BRIDGE from reference 1 to reference 2. Most important: VARY THE NEAREST HAND POSITION, ALL UMBRELLAS SHOULD HANG NEARLY VERTICAL underneath her hand, pointing downwards, the halfway point in an arm swing, in front of or overlapping the knee. One SHORT folded teal umbrella with a J-hook. Always a side view, one side of hood visible, 1 amber eye. Never change her face, boots, coat, sprout or body proportions. Near leg in the light has the VIVID SCARLET boot and visible gold BUCKLE, far leg wears the MUCH DARKER burgundy shaded boot.
TOP row = WALK, torso upright, gentle smile, steady pace.
(1) PASSES over the bright scarlet foot which is FLAT on the ground BELOW HER HIPS in the center, far darker heel lifted behind. Hand over pocket, holds umbrella swinging down a little toward the left. (2) RISE, pushes off from bright toe at LEFT BEHIND her, bent darker far knee now swinging forward on right, hand swings at hip in front, folded umbrella hanging down. (3) PASSES over the darker boot FLAT on ground UNDER HER, nearer bright heel lifted behind left, hand coming BACK from front, umbrella hanging down over the leg. (4) rises, pushing off dark toes, nearer knee and bright boot raised high moving forward across body, umbrella swings back a little from hip.
BOTTOM row = RUN, torso leans forward, excited wide-open smile, hair and coat fly up. (5) low passing, bright boot on ground under hips, darker leg coming through, hand holding folded umbrella directly at SIDE near front pocket. (6) springing off bright boot extended behind LEFT, dark knee and boot lifted in front. Hand just swung forward, umbrella near vertical. (7) low passing pose over planted dark boot under hips, bright heel kicked back towards her bum. (8) launches off dark toe at the back, bright scarlet boot on raised forward bent knee. Nearest arm partway back near pocket.
Every character has two correctly attached arms and 2 feet, one folded umbrella held in near hand moving through its arc with her. 4 across, 2 down. All isolated on transparency. No smear or symbols or markings.
```

```text
Task: image editing and continuity repair. Keep this exact production sprite sheet, the same 4 columns x 2 rows, eight separate sprites standing in precisely the same pose and place. Keep everything EXCEPT THREE small mistakes. TOP ROW is perfect -- preserve it. BOTTOM ROW: first girl (bottom left) is correct with exactly TWO HANDS. On the other THREE sprites of the bottom row an extra unattached hand or arm is visible! REMOVE the unwanted EXTRA hand in ALL THREE bottom sprites as follows: bottom row, second from left: REMOVE the forward fist and the yellow cuff pointing RIGHT from front of chest, retain the one hand holding the umbrella and the open hand behind her pointing LEFT. Third from left and fourth from left on the bottom row: REMOVE the whole rear hand and sleeve sticking out pointing toward image LEFT and keep the fist bent toward the right and the arm holding the teal umbrella. No limbs should stick out behind the back of these last two bottom sprites. Each figure must have precisely two arms, two hands, two legs, two boots. Preserve poses, direction, umbrella positions, facial expressions, style, and hood designs. No text, no ground, no inter-frame elements. Keep the same sprite scale across the page, generous spacing at edges; real transparent background. All eight figures isolated and uncut, same aspect ratio.
```

## [触地、收伞与坐稳](land.png)

参考[home](home.png)和[glide](glide.png)。

```text
Output SQUARE canvas equally subdivided into an invisible 3 x 3 grid, exactly NINE full-body sprites. Each centered in the middle of its own square at x and y of 16.7%, 50%, 83.3%. Occupy up to 80% per cell both dimensions, leave a margin on ALL four sides of EVERY sprite.
This is a specific continuation of the aerial umbrella glide in reference 2, ending in reference 1's seated resting stance. Show the wonderful springy impact of the character touching down on both red boots and deftly folding her canopy in one continuous action. Keep the release, umbrella handle, and both boots legible. Quiet clean DRY landing with no droplets, no ground shadows, no dust or sound or action marks. Face front. Her weight should convincingly go DOWN on contact. Keep the two-leaf sprout on her yellow hood throughout. Each pose has just one umbrella and every shape is completely within the cell.
Top row in order from left (1) END of glide EXACTLY as reference 2 lower right, held up by fully open turquoise canopy overhead, shaft to RIGHT of face, both boots straightening facing ground to land, looks down. (2) both red boots touching down, knees beginning to bend, sprout bobbing, still gripping OPEN umbrella at screen RIGHT. (3) crouches LOW, boots planted, amber eyes squeezed closed as knees take weight; the turquoise umbrella is FOLDING down to a narrow bell shape to right of the hood, ends gathered.
Middle row (4) FULL DEEP SQUAT landing with a CLOSED short umbrella now in both hands diagonally pointing up toward her RIGHT, eyes closed. (5) a little rebound, eyes open, both hands bring the folded umbrella horizontally across her chest, tip points to RIGHT, hooked handle is on LEFT. (6) Still crouching, hands bring the folded umbrella down, hook at image LEFT and now tip pointing down.
Bottom row (7) sets the tip of upright closed umbrella on ground to LEFT, one knee on the floor and one knee up like kneeling to tie a shoe. (8) slides one red boot forward while sitting down, smile returning. (9) settles seated with boots forward and one hand on folded umbrella to LEFT, exactly as reference 1 bottom left, with contented smile. Clear varied individual poses. Match the original youthful round face of the model. Transparent space with generous gutters. No captions.
```

## [挥手、掀帽与笑场](greet.png)

参考[home](home.png)。

```text
Output SQUARE canvas equally subdivided into an invisible 3 x 3 grid, exactly NINE full-body sprites. Each centered in the middle of its own square at x and y of 16.7%, 50%, 83.3%. Occupy up to 80% per cell both dimensions, leave a margin on ALL four sides of EVERY sprite.
Acting sheet, three distinct mini-sequences of three key poses. Every drawing front-on SEATED on ground with both chunky boot soles forward as bottom left picture in reference, one short turquoise FOLDED umbrella propped at her side on image LEFT, its handle under her resting right hand. Communicative free hand on viewer's RIGHT. Genuinely adorable. Stable same-body sitting posture with no changes to umbrella and feet scale. FACE EXPRESSIONS MUST READ LOUD AND CLEAR! Real human hands.
TOP ROW: greeting wave. (1) lifts free hand from her knee halfway to chest in surprise, amber eyes widen. (2) BIG joyful open smile looking at us, waves her single open bare hand high beside her cheek, palm visible fingers pointing up. (3) waves the hand outwards to viewer's right, happy playful wink and big laugh.
MIDDLE ROW: a shy affectionate head pat reaction. (4) amber eyes glance shyly up, blush on cheeks, lifts free hand toward her yellow hood edge. (5) pulling down hood brim with free hand, nestles chin down, eyes close contentedly and cheeks pink, a timid little smile. (6) peeks out from under the hood brim, one eye open with a tiny bashful smile, looks at viewer.
BOTTOM ROW: a goofy giggle from being poked on cheek. (7) cheek puffed out, brows furrowed as if pretending to be cross, one fingertip touching her own cheek. (8) she loses her poker face, little hand covering mouth, eyes closed in happy arcs, shoulders lift. (9) head tips back with a big genuine laugh, eyes squeezed closed, free hand on her tummy.
Match source perfectly with separate transparent air. Nine fully visible characters, no scenery, no symbols or marks or effects, only the girl and her folded umbrella per frame.
```

## [等待击掌和回应](palm.png)

参考[home](home.png)。

```text
Output SQUARE canvas equally subdivided into an invisible 3 x 3 grid, exactly NINE full-body sprites. Each centered in the middle of its own square at x and y of 16.7%, 50%, 83.3%. Occupy up to 80% per cell both dimensions, leave a margin on ALL four sides of EVERY sprite.
Animate a seated high five with the viewer. All 9 drawings in the very same sitting pose and camera angle as BOTTOM LEFT of the reference. Short closed teal umbrella with its tip on the ground on the LEFT of the image, held in her other hand. Seated firmly in yellow coat with red boots forward. Her ONLY free hand (the hand at image RIGHT) moves in an arc and eventually points its OPEN PALM toward camera for a friendly high five, do not draw the viewer or their hand. Make her raised bare palm graphic and legible at thumbnail size: cute round fingertips with one thumb, four other fingers, plausible anatomy. Communicate through eye contact. No text, signs, floating symbols, other objects or effects.
Top row in time order: (1) anticipates a game with a giddy smile, free hand curled in a fist ON KNEE. (2) LIFTS the HAND NEXT TO CHIN, fist starting to open. (3) Bare raised hand opens into a visible PALM beside her cheek, a happy expectant smile.
Middle row is the HELD WAITING POSE: (4) looks right at us with amber eyes shining, ONE bare hand presented for a high five, palm out flat, fingers straight and a little apart, wrist right beside the yellow hood on the right, smiling. (5) EXACT same held hand position, eyebrows lift and mouth opens in a friendly invitation. (6) same raised palm pose, she blinks both eyes in a delighted smile. Keep palm large, fingers pointing upward.
Bottom row is a SUCCESSFUL HIGH FIVE: (7) She LEANS FORWARD with playful energy and EXTENDS ARM toward viewer, palm faces viewer next to her face, enlarged by perspective, like high-fiving the camera! Eyes open, joyful wide grin. (8) the hand recoils above the shoulder as she closes her eyes laughing hard, tumbling back slightly. (9) satisfied wink, raised hand pulled down to her heart as a small triumphant fist. No accidental third arm. No floating hands. All feet present. Generous margins.
```

## [转身、停步和碰靴尖](turn.png)

参考[home](home.png)和[walk](walk.png)。

```text
Output SQUARE canvas equally subdivided into an invisible 3 x 3 grid, exactly NINE full-body sprites. Each centered in the middle of its own square at x and y of 16.7%, 50%, 83.3%. Occupy up to 80% per cell both dimensions, leave a margin on ALL four sides of EVERY sprite.
A little original chibi raincoat girl. Draw three different STORY STRIPS, each of three still princess-precise cels, no text. 3x3 evenly spaced, in this order.
TOP ROW: "get up to walk". Standing, as reference 1 top middle with her closed turquoise umbrella beside her on image left. (1) LOOKS screen RIGHT: turns her eyes, then turns her head toward the right of the screen while body still front. (2) PIVOT: turns whole torso to a right-facing three-quarters view as red rain boots pivot, the umbrella is swept back toward left. (3) START: full RIGHT-facing PROFILE, one foot starts to step in front of the other, in near hand folded umbrella trailing almost to the ground behind her to viewer's LEFT.
MIDDLE ROW: "brake and look here". (4) A quick stop while running in right profile, both boots in front skidding toward the right, her back leans back, umbrella pointing behind. (5) Quickly turns her surprised face to look at viewer, both arms open for balance, one boot raised, closed umbrella in right hand on image LEFT. (6) A visible sigh of relief, both feet planted front, eyes closed arms out, sprout flopped forward, umbrella on left.
BOTTOM ROW: "tap your red rain boots together". All three drawings SEATED exactly like reference 1 bottom left, umbrella to left, nice warm face and a clear hilarious change in the legs. (7) Seated looking down, both red rain boots kick outward in a wide V. (8) Seated, cheers, brings red boots up together, both toes bump, a few clean tiny BLUE splash droplets jump up from boot tips. (9) One boot points jauntily up, the other down, she looks up and laughs, droplets coming down. Her head, arms and boots must be complete in each pose and naturally attached. No symbols or effects except for blue water droplets in final two cels, only one complete character per isolated square. Keep consistent with reference 1 in front, and 2 in side profile.
```

## [伞下听雨](play.png)

参考[home](home.png)。

```text
Output SQUARE canvas equally subdivided into an invisible 3 x 3 grid, exactly NINE full-body sprites. Each centered in the middle of its own square at x and y of 16.7%, 50%, 83.3%. Occupy up to 80% per cell both dimensions, leave a margin on ALL four sides of EVERY sprite.
Nine successive grounded key drawings for a playful anime performance "Raindrop Drum". Identical original costume and face. She stays SEATED. Hold on the SAME seated position as reference bottom left, both soles toward viewer, leaves on hood. The SAME one SHORT closed turquoise hooked umbrella to her LEFT becomes a miniature fully open glossy teal parasol (no line art on canopy), just wide enough to fit the two leaves under it with room for the edges. A single arc of three small luminous blue drops patters onto it. Keep canopy INSIDE each separate square with enough alpha margin, fully visible, separate from any adjacent drawing. No ground. Do not crop any sprout, canopy tip, small raindrop or red boot. No scenery or connector marks.
Top row from left: (1) She glances up, poised, still seated, gingerly lifting the CLOSED teal umbrella vertically to left of face with hook in one hand. (2) lifts umbrella up, opens narrow pleats partly like a bell. (3) Umbrella opens FULLY above her yellow hood. She looks up delighted. Single straight shaft to left, in her little hand. She presents free hand to right side under the sky, palm up to feel for rain.
Middle row from left: (4) seated exactly as before, full teal open canopy directly overhead, her head inclines slightly as she hears ONE vivid blue bead land on its left side. (5) TWO blue water beads patter on its right side, tiny blue splash flecks at the contact points, she tilts her head curiously to that side. (6) three small sparkling blue water beads jump up off the canopy as it bobs, she looks at us, a delighted O mouth.
Bottom row: (7) she throws her head back and laughs beneath open umbrella, drops falling to sides. (8) umbrella tilts left, half closed, last blue bead rolls off its edge. (9) she is back in the pose of the model, folded umbrella planted at left, free hand to ear, eyes closed, contented smile, droplets gone. Nine full separate poses, same scale. All parts of the umbrella really connect to each other. No speech/action marks, sound effects, word balloons, splashes beyond tiny blue water beads.
```

## [送一封晴天](post.png)

参考[home](home.png)。此处保留原始分镜说明和修正多余手部的要求，只收录修订稿。

```text
Output SQUARE canvas equally subdivided into an invisible 3 x 3 grid, exactly NINE full-body sprites. Each centered in the middle of its own square at x and y of 16.7%, 50%, 83.3%. Occupy up to 80% per cell both dimensions, leave a margin on ALL four sides of EVERY sprite.
Nine successive key drawings of a bright little rain courier sending sunshine. Maintain the EXACT seated pose of the model at bottom left in every drawing. Both red rain boots pointing towards us and folded teal umbrella propped neatly at her side on viewer's LEFT, tip firmly on floor. All facing head-on. Same size and position for all nine. The prop is a single tiny rectangular CREAM PAPER ENVELOPE with one bold CORAL HEART WAX SEAL at the center and NO WRITING. Charming expression, strong contrast at small size. Absolutely no words or symbols anywhere except the sealed heart.
Top row (1) she pats one of the yellow pockets, looks down with curious surprise, smile. (2) pulling out a small ivory envelope from her pocket. (3) Looks at front and holds sealed cream envelope HORIZONTALLY with BOTH hands below chin, seal visible and eyelids soft.
Middle row: (4) closes eyes and hugs the envelope at chest close to heart. (5) peeks one eye open looking at viewer, starts to offer the letter with both hands at the corners. (6) Excited smile, holds up envelope toward the viewer with both hands, large through foreshortening, but doesn't cover her shining eyes! Seal facing camera.
Bottom row: (7) eyes closed smiling she EXTENDS ARMS and releases it GENTLY in the direction of the viewer, letter a little bigger with two TINY GOLD SUN RAYS around its upper corners. (8) letter has turned into a burst of three small yellow FOUR POINT SPARKLES in her upturned palms, delighted open mouth; keep fingers together, expressive. (9) Seated back on the floor with hands clasped together to chest, smiles shyly at us with cheeks flushed. No sparkles and no envelope. Light cream-colored paper not a white object. Strong brown ink outline. No fluttering paper, no captions, no arrows, no extra humans or animals. Full-body isolated characters only.
```

```text
Precisely EDIT this image to correct an anatomy mistake. The first two cels are anatomically fine. Every OTHER sprite has an impossible detached extra human hand on the left umbrella. On SEVEN sprites (top right, middle three and bottom three) ERASE EVERY EXTRA HAND HOLDING THE CLOSED UMBRELLA. The umbrella should have just a plain smooth curved turquoise hook handle with NO fingers or stray sleeve and NO HAND AT ALL, propped by itself leaning against her left side ON ITS OWN, no one holding it, both hands of the girl already busy. Preserve the poses and the actual hands in front holding the letter and the sparkles! On the first two (top left and top center) only, keep the hand on the umbrella since she needs those as her second hand. Exactly TWO human hands per girl in every sprite. Correct pink detached floating hands completely. Keep all nine figures exactly as the reference in a square 3x3 evenly spaced sprite sheet. Keep the sprout, dark teal bob, face and clothing, cream envelope with red wax heart, twinkling stars and boots exactly as they appear. Preserve PERFECT TRANSPARENCY and padding all around on all four sides of each complete isolated figure. No floor, shadows or lines, no background, no text. Do not crop the shoes or sprout.
```

## v1.1.0 [乘窗、接窗与摇摆](ride.png)

本节和下节记录完整提示。两张原画各为 1254 × 1254。[取格表](../tools/qingya/cels.mjs)按行选前八格放在 123–130，跳过右下备用格。前五格沿用站姿脚锚 (136, 251)，靴底末行 y = 250。下行格略缩小以保留芽尖。悬空三格按眼睛中点 (132, 88) 对齐，左摆、收膝、右摆、收膝分别持续 145 / 75 / 155 / 85 ms。

原画 SHA-256 为 `a33d31e1ba3b5a26570084910c017d668aabcb77d7a76aeca6b6b4058af2dab2`。

```text
References: qingya/portrait.png, qingya-source/air.png

Production animation sprites for PetVerse. Reference 1 is the EXACT approved original anime rain courier Qingya, reference 2 is her animation model. Match her precise compact chibi proportions, trim lively fine colorful ink outlines, beautiful glossy soft cel shading. Identical face, expressive big honey amber anime eyes, rosy cheeks, short outward flick dark teal bob, hood always up, bright golden sunflower YELLOW glossy hood, TWO green leaves on a slender sprout from her hood, flared yellow raincoat with TWO brown toggles and patch pockets, navy shorts and bright lacquer RED rain boots with buckles. Holding exactly ONE short FOLDED teal umbrella with J handle. Human character, two hands and two boots only. Every frame has the same character size with head width just over half her standing height. Excellent silhouette clarity at 96 px. Crisp detail, no white border, no sticker. No other objects or characters, no labels, text, lines, frames, shadows, ground, watermark or scenery. True transparent alpha background, clean sharp edges. Include every leaf, boot and umbrella tip. Create exactly NINE full-body renders in a STRICT 3 columns by 3 rows square sheet, invisible grid of equally-sized SQUARE cells. One full cutout centered on every cell, clear 8% completely transparent gutters at all four boundaries of EACH cell. Make all body parts stay well inside their own cell. Consistent camera, head size and proportions. Each is a distinct key gesture for 2D animation. Follow row order precisely.
She always holds the folded teal umbrella with her hand on viewer LEFT. Other hand at viewer RIGHT.
ROW 1, standing, face turns slightly to viewer RIGHT. (1) Her footing begins to move like a little train going to the right, she reaches her free hand up to steady the front of her hood, boots planted, a small lean left. (2) Her hand now firmly grasps the top of her hood, the sprout trails LEFT, she leans a little further LEFT into the acceleration, knees softly braced, coat hem flies to the left, smiling, umbrella at her hip, pointed away from boots. (3) Elevator dropping, body lengthens on tiptoes, eyes and mouth round, sprout and bob lift, coat flares gently, firm grip on the umbrella.
ROW 2. (4) Train brakes, momentum clearly leaning to the RIGHT of planted boots, balanced on toes, eyes scrunched shut, hand on hood, leaves flopping forwards. (5) Deep squat on landing, boots planted firmly as she checks them looking down, red boots wide apart, shoulders lowered, hugging her folded teal umbrella diagonally against her chest with both hands. (6) Suspended IN THE AIR, face front, free hand holding brim, boots together swinging out to viewer LEFT, joyful.
ROW 3. (7) Middle of airborne swing, chin up and eyes shut in a happy grin, one hand still at her hood, knees tucked, boots close together beneath her chest. (8) Same head position and hand on hood, both legs sweep clearly to viewer RIGHT, toes up, eyes sparkling. (9) After swing, slightly dangling boots now hanging straight down, hand readjusting brim of hood. Never draw actual swing equipment, hands picking her up, or string. Closed umbrella stays in her one hand. Exactly 9 isolated cutouts, each entirely inside own cell. Wide even transparent breathing room.
```

## v1.1.0 [雨靴和伞尖打拍](echo.png)

四格依次占 131–134。回演前三格分别用左靴、右靴、伞尖点水，水纹随接触点移动。每拍触地 85 ms，再回到同一无水花的站姿 75 ms。落点和回弹共用 y = 250 脚线。原画右下角的 alpha 为 1。[采样工具](../tools/cels.mjs)沿用小于 32 的底噪过滤阈值，保留独立的亮色水滴。

原画 SHA-256 为 `89b8c86a791e76e72f51cb814d0f0f74c06bbbb4a5ad5b6df35982a7aad131f9`。

```text
References: qingya/portrait.png, qingya-source/home.png

Production animation sprites for PetVerse. Reference 1 is the EXACT approved original anime rain courier Qingya, reference 2 is her animation model. Match her precise compact chibi proportions, trim lively fine colorful ink outlines, beautiful glossy soft cel shading. Identical face, expressive big honey amber anime eyes, rosy cheeks, short outward flick dark teal bob, hood always up, bright golden sunflower YELLOW glossy hood, TWO green leaves on a slender sprout from her hood, flared yellow raincoat with TWO brown toggles and patch pockets, navy shorts and bright lacquer RED rain boots with buckles. Holding exactly ONE short FOLDED teal umbrella with J handle. Human character, two hands and two boots only. Every frame has the same character size with head width just over half her standing height. Excellent silhouette clarity at 96 px. Crisp detail, no white border, no sticker. No other objects or characters, no labels, text, lines, frames, shadows, ground, watermark or scenery. True transparent alpha background, clean sharp edges. Include every leaf, boot and umbrella tip. Create exactly FOUR complete full-body renders evenly spaced 2 across, 2 down on a SQUARE sheet. Invisible grid with 4 identical square cells. Exactly one centered full character per cell, leave clear 8 percent empty transparent alpha margin around all 4 sides WITHIN each cell, especially between figures. Lock the front-facing camera, size, head position and foot baseline. 4 DIFFERENT animation poses of the same creature showing the precise contact moment of three distinct rhythmic taps plus one upbeat. Read in rows left to right.
She faces FRONT standing in all four and holds the same CLOSED teal umbrella on the viewer's LEFT in her right hand by the hooked handle at all times, with the teal pointed tip DOWN toward her boots exactly like the first portrait. Show FOUR clearly different key contacts like tap dancing in the rain. The only effect is a tiny very readable arc of two cyan teardrop splashes and a short thin turquoise half-ring directly attached to the one ground contact per beat. No disk, no scenery, no puddle, no trailing drops.
TOP LEFT. First beat, leans toward viewer LEFT as the red boot on the viewer's LEFT taps a little splash, boot on viewer RIGHT clearly lifted off the ground with knee bent. Free hand extended for balance and a joyful grin, closed umbrella floats clear of the ground.
TOP RIGHT. Second beat, weight shifted to viewer RIGHT, the red boot on viewer RIGHT firmly taps the tiny splash, boot on viewer LEFT is now clearly lifted, opposite of first pose. Focused gleeful face. Same umbrella on same side hovers off the ground.
BOTTOM LEFT. Third beat, she leans LEFT beaming with both eyes shut and plants the very tip of the folded umbrella into a tiny water splash on the ground to the viewer LEFT of her two evenly planted red boots. Both hands pushing the one umbrella handle, no splash at feet.
BOTTOM RIGHT. Recovery. Same stance as the portrait. Smiling, eyes open. Lightly raising her umbrella, tip lifted slightly ABOVE the ground, no splash.
No additional items. Distinguish left/right weight clearly. Each cutout fully inside each equal square cell, with 8% empty transparent margins at every edge.
```

## v1.2.0 借风上窗、贴边和邀请应答

[定位表](../tools/qingya/cels.mjs)从完整的 3 × 3 画纸提取 40 格。选片按 1 起，成品逻辑格按 0 起。保留旧格 0–134，只有指定的手指和伞钩可以接触画布边缘。成品按面积缩放，动作由[节拍表](../tools/qingya/motion.mjs)驱动。

除升高伞钩的修订稿外，本节五张原画使用同一组参考图和以下角色描述，再分别接各自的分镜。

```text
References: qingya/portrait.png, qingya-source/glide.png

Production animation sprites for PetVerse. Reference 1 is the EXACT approved original anime rain courier Qingya, reference 2 is her animation model. Match her precise compact chibi proportions, trim lively fine colorful ink outlines, beautiful glossy soft cel shading. Identical face, expressive big honey amber anime eyes, rosy cheeks, short outward flick dark teal bob, hood always up, bright golden sunflower YELLOW glossy hood, TWO green leaves on a slender sprout from her hood, flared yellow raincoat with TWO brown toggles and patch pockets, navy shorts and bright lacquer RED rain boots with buckles. Has ONLY ONE small jade-teal umbrella with a curved J handle, folded when not in use. Human character, two hands and two boots only. Every frame has the same character size with head width just over half her standing height. Excellent silhouette clarity at 96 px. Crisp detail, no white border, no sticker. No other objects or characters, no labels, text, lines, frames, shadows, ground, watermark or scenery. True transparent alpha background, clean sharp edges. Include every leaf, boot and umbrella tip. Create exactly NINE full-body renders in a STRICT 3 columns by 3 rows square sheet, invisible grid of equally-sized SQUARE cells. One full cutout centered on every cell, clear 8% completely transparent gutters at all four boundaries of EACH cell. Make all body parts stay well inside their own cell. Consistent camera, head size and proportions. Each is a distinct key gesture for 2D animation. Follow row order precisely.
```

### [迎风、送风与回望](qingya-breeze.png)

选第 1、2、4、5、7、8 张为 135–140。撑伞的 135 保持靴底触地，136 在取格时水平翻转一次，让伞杆在脸右侧，衔接 23、22 借风上升。137、138 斜举开伞来回送风。139 蹭帽，140 扭身回看。

原画 SHA-256 为 `e3ffdba13611580db8d1830d4d32af249218c65fc801b15a8dde457ec2cbb474`。

```text
Only the TOP and MIDDLE rows have a fully OPEN small round teal umbrella canopy, delicate green radial ribs and teal curved handle in her hands. In the bottom row it is closed again. The sprout stays attached to her yellow hood! This is a flying and wind animation sheet. Same clear, high quality, glossy outlines and saturation. Short chibi legs. No painted effects or decorations.
TOP ROW: Front three-quarter view in the same direction as the action sheet. The umbrella center sits just slightly to viewer RIGHT above her head and the shaft goes beside her cheek, NOT through her face or hood. (1) Preparing for takeoff, tall stance on tip toes, boots still touching ground. She raises her open canopy, wind starting to billow yellow coat, eyes looking up. (2) Wind pulls her straight up by her open umbrella. BOTH hands holding on tight high overhead. Body hanging, smiling open mouth. Both knees bent and red boots tucked behind her, coat hem flaring, sprout pressing down. (3) Stronger lift with canopy pitched slightly right, leg extended, leaves bent sideways.
MIDDLE ROW: (4) On the ground in a wide stance, waving umbrella down to one side like a fan, canopy tilted to viewer RIGHT, coat and sprout ruffle to left. (5) Same view, sweeping open umbrella UP on a diagonal to viewer RIGHT, delighted squint, coat and leaves blowing to viewer right. (6) As she lands, feet reaching down in front, canopy level, eyes looking towards her boots.
BOTTOM ROW: Sitting on the ground legs in FRONT of her body, teal umbrella tightly folded. (7) Snuggling her yellow hood to one shoulder, eyes shut, cuddly smile, hand on hood. (8) Twisting at shoulders, turning and looking back down over her shoulder at the ground behind her with an inquisitive expression. (9) Further twist, stretches arm behind toward ground as if her shadow stepped on her heel. There is no visible shadow. ALL silhouettes and open umbrellas completely separate, contained in respective squares.
```

### [举钩与松手](qingya-hook.png)

只取第 8 张为 156。伞尖和叶片均留出空隙，举起及松开伞钩时一只手能自由活动。挂住后的摆动用下一张修订稿。

原画 SHA-256 为 `5109fa1adc304e1eafa70289975336a9dd410d4e44cbefb12219ee9a1d85f67c`。

```text
All nine poses are FULL BODY and display the exact sunflower yellow raincoat and ONE FOLDED teal umbrella, like portrait in reference 1. The second image is for character consistency only. All umbrella canopies are tightly folded. Absolutely NO walls, scaffolding, string or visible ground.
TOP ROW: Three poses peeking AROUND the left edge. Her little hands grip an INVISIBLE vertical edge at the far LEFT of each sprite, no painted wall. Boots against that same left edge, body angled outward, face looking outwards toward the viewer's RIGHT. (1) Shy, hands at shoulder height, shoulder close to cheek, looking sideways with a mischievous squint. (2) Leaning much further to the RIGHT, eyes wide and smiling brightly, one hand holds on at far left, other holds folded umbrella. (3) Lean back a little and look straight down at her red boots, a concerned pout.
MIDDLE ROW: Three related swing poses. She is hanging in midair suspended by the inverted J-shaped HOOK of her CLOSED teal umbrella. This hook is the very TOPMOST part of each sprite, pointing down like a candy cane. The umbrella is long and folded, absolutely vertical beside her head to viewer LEFT and kept fully in frame. Both small hands clutch the handle above the folded canopy. Her face is turned forward. Legs swinging (4) BOTH dangling boots swing LEFT towards her umbrella, joyful. (5) Boots dangling down, close together, looking down. (6) Knees swing RIGHT far away from her umbrella, grinning.
BOTTOM ROW: (7) Letting go, the J hook is now at shoulder height, legs dangle straight, other hand protecting hood. (8) Holding J hook up HIGH above head in one hand as if about to hook it onto the top edge, free palm raised, eyes looking up. (9) Exhausted happy squat on red boots, holding on to closed umbrella like a cane, eyes shut, sprout drooping. No cropped parts. No fixtures or visible edges. Keep 9 figures fully separated with generous transparent gutters.
```

### [探头和举伞悬挂](qingya-hook-high.png)

第 1–3 张为 141–143，手指贴左缘，向外探身再看下方。第 4–6 张为 144–146，在 y = 856 分开后两行，保住中间下垂的靴底。三格伞钩对齐 (94, 0)，双手握伞，双腿向两边摆。第三行碰到画纸底边，整行不用。

修订稿 SHA-256 为 `44c477e08a29ee6877ad4fef78a69956e77f6fdb7ae6c1e6a5a702a379a049cf`。

```text
References: qingya-source/qingya-hook.png

Edit this PetVerse sprite sheet, keeping the original artwork and the exact proportions.
Make ONLY one precise change to the THREE characters in the MIDDLE ROW, cells 4,5,6. They are hanging from the top of a screen by the curved hook of their folded green umbrella. The handle hook must reach MUCH HIGHER than the little green sprout above their heads. Raise and extend the bright teal umbrella's slender handle upwards above their hands by about half the height of the yellow hood, stop the hook 10 pixels before the top of the cell and lower their bodies very slightly. Let the sprout leaves bend to the side, lower than the hook. TOP of teal hook is the highest point of their silhouette. Keep both hands clasped tightly on the shaft, natural arms, the small shiny teal folded canopy and the three distinct leg swings. Do not paint the edge of the screen or any line. Protect the exact yellow raincoat, hood, tiny green leaves and red boots, original small body proportions and expression, hair and lighting. Preserve the first and third rows and the square 3 by 3 layout with wide clear spaces, nine distinct full sprites isolated on fully transparent alpha background. No frame or shadow.
```

### [交替换握与落脚](qingya-wall.png)

前八张为 147–154，画面左边缘定位在指尖，右侧由核心指定翻转。每阶第一张停住，接下来三张随下滑进度切换，两组交替。过滤 alpha 低于 120 的微弱外沿，避免把接触点定在指尖外。155 松手离墙，双靴落地再起身。

原画 SHA-256 为 `44baa3ff9aba7d10cbaa628cb8416c60ef941b604d4ca3270932754bb0605f79`。

```text
ANIMATION SHEET FOR CLIMBING DOWN the LEFT edge of a screen. Body remains fully visible. View from behind her RIGHT shoulder in three-quarter side view, her face in LEFT profile, hands and feet extending to viewer's LEFT touching an invisible vertical wall. The grip boundary is the leftmost part of the entire cutout, both hands can be seen extending LEFT of her hood. No drawn wall or ladder or footholds! Chin tipped down towards the next foothold, focused and playful. A short CLOSED umbrella hangs by its strap from her wrist or back on the RIGHT of her body, never towards the wall. All leaves, sleeves, shorts, boots are present. Short chibi proportions, compact hands and feet. Show distinct but connected poses, like a tiny rock climber.
ROW ONE: (1) Hold tight high near hand and lower far hand, near red knee bent up high with boot against wall, other boot low. (2) Near hand releases to chest as the high near boot slips down; far hand still touching wall. (3) Knees draw up, shoulders drop, far hand extends higher, near red boot searches lower.
ROW TWO: (4) Near hand reaches down to LEFT past far wrist to a new lower grip, near boot braced low. (5) Both hands touching wall again but reversed, far hand high, near hand low, far knee up and near leg straightened. (6) Far hand begins to release to chest. Near hand holds, far boot slides down.
ROW THREE: (7) Knees bent, still clinging to wall with near hand alone. (8) Far hand reaching down beyond near, legs extend one at a time, ready to grip as in pose 1. (9) At bottom of wall, standing slightly crouched on both planted red boots with one hand out to viewer LEFT for balance and other holding closed umbrella, turning face outward with a relieved happy smile. No painted wall, floor or shadows. Exactly three isolated figures per row.
```

### [抱伞打滚和整理衣帽](qingya-roll.png)

第 1–6 张为 157–162。身体横卧时越过等分线，在 x = 370、840 和 y = 400、800 的空隙切开。依次倒向左肩、翻起靴子、仰面、向右翻身、撑肘坐起。第 7–9 张为 163–165，整理嫩芽、拉齐帽沿、拂去袖上水珠。

原画 SHA-256 为 `915a1f14fb719feb818126c3749a8b2f53bf5f3cd511848dbc047a3175b57dd5`。

```text
All nine poses keep her familiar hood up, OPEN eyes or squinted joyful smiles. ONE folded small teal umbrella hugged tightly across her chest or gathered in her hands. Clear outline. Same proportions throughout. Her dark navy SHORTS and red rain boots are always visible, fully dressed, long yellow jacket. First six poses are an active, joyful, family friendly gymnastics side roll across a flat floor, camera level with her face. Rotate the WHOLE BODY including sprout and head. No drawn floor. Use true foreshortening and changing contacts. Maintain a compact ball as she tumbles.
TOP ROW: (1) Sitting, round back and chin tucked, hugging both knees in, leaning far to viewer LEFT about to roll. (2) Has fallen sideways. Whole body and head now HORIZONTAL, cheek all the way down on LEFT, bottoms of red boots on RIGHT. (3) Curled tighter, head at bottom LEFT, both boots pointing diagonally upwards to the RIGHT, rolling onto rounded back.
MIDDLE ROW: (4) Lying flat on upper BACK, knees tucked towards chest, red boots both point straight UP into the air, laughing upside down face, sprout near the ground. (5) Rolling over, whole body HORIZONTAL the other way, head down on RIGHT, red boots pointing LEFT, winking. (6) Pushing up on elbow and righting herself, head reaching upward to the RIGHT and boots close together on the LEFT, sitting on right hip, happy dizzy expression.
BOTTOM ROW: 3 related SITTING grooming poses in front view. Legs stretched out ahead, two red boots visible, closed umbrella on lap. (7) Both hands on yellow hood, leaning forward tidying bright green sprout on top. (8) Carefully pulls her yellow hood straight, two green leaves now upright. (9) Brushes rain droplets from her sleeve with other hand, pleased with the result. NO drawn ground or motion trails, clean separate sprites.
```

### [喷嚏星雨、拨星和跳高](qingya-sparks.png)

第 1–3 张为 166–168，从吸气到袖边冒出四颗星再落至胸前。过滤 alpha 小于 96 的背景颗粒，保留独立星形。第 4–6 张为 169–171，星星在掌心、指尖和脸颊之间弹动。第 7–9 张为 172–174，屈膝、起跳、落地仰望。173 的靴底抬离地面，星星始终在上方。

原画 SHA-256 为 `16fd6dad3968b3f87a427103dc3e06570a9c65abe3c25d3e55c64c56aa5d5be7`。

```text
Sparkly playful expression key poses. Holding ONE folded short teal umbrella. In these poses she has a little golden FIVE-point star toy like a tiny gold cookie, approximately the size of her eye. Every star shape must stay near the body well inside the sprite, no surrounding effects, no graphic symbols, no glowing mist. Same body size and position within each row.
ROW 1, sitting in front view on her bottom with both boots in front. (1) About to sneeze. Nose lifted and wrinkled, tiny eyes nearly closed, mouth parted, shoulders shrug. No stars yet. (2) Sneezes into one sleeve, eyes tightly shut, head dips and sprout whips forward, four little yellow stars with dark golden edges pop out close to her face, at shoulder level. (3) Sitting upright, surprised round mouth, five gold stars drifting down by her chest and on her shoulders like a tiny shower.
ROW 2, sitting with both red boots in front, umbrella under left arm. (4) A single tiny gold 5-point star rests in her upturned palm on the viewer RIGHT, holds it at shoulder height and looks at it closely, smile. (5) Flicks the single shiny star with the tip of her index finger, looking to the right in wonder. (6) Same single shiny star bouncing back toward her cheek, other hand trying to catch it.
ROW 3, excited jump with a tiny star that always stays over her head. (7) Starting the jump with her folded umbrella, knees bent, eyes sparkling, the little GOLD STAR floats just a bit above and to the right of her sprout. (8) In mid jump trying to reach out and touch that same little gold star, both red boots off the ground, left leg tucked up. (9) On her feet looking up at the golden star, one hand shading her eyes, head tilted up in wonder. Every character and every gold star must stay inside its own square, with a generous transparent EMPTY perimeter on ALL four sides of each cell.
```

## v1.3.0 窗沿与桌角

本次只收录以下三张 1254 × 1254 的透明原稿和对应提示。三张均参考[头像](../qingya/portrait.png)和[滑翔原画](glide.png)。[定位表](../tools/qingya/cels.mjs)按行取全九格，按锚点等比缩放，保留原画朝向。原画从 1 数，图集从 0 数。除腾空三格外，最下方 alpha ≥ 128 的像素均对齐 y = 250。

### [撑伞躲藏、探头、平衡和小窝](qingya-hide.png)

第 1–3 张为 175–177，伞从身前撑开，逐渐遮住脸。第 4 张为 178，从伞边探头后接 175 收伞。第 5、6 张为 179、180，收拢的伞横向伸出，用 14/25 的比例给两端留足空间。第 7–9 张为 181–183，抱膝坐下，拉起雨衣裹住身体。

原画 SHA-256 为 `d57e133d111902de643e3ac31940e7491797d07835b5ee5af0b6f2461cc3c7f5`。

```text
References: qingya/portrait.png, qingya-source/glide.png

Production animation sprites for PetVerse. Reference 1 is the EXACT approved original anime rain courier Qingya, reference 2 is her animation model. Match her precise compact chibi proportions, trim lively fine colorful ink outlines, beautiful glossy soft cel shading. Identical face, expressive big honey amber anime eyes, rosy cheeks, short outward flick dark teal bob, hood always up, bright golden sunflower YELLOW glossy hood, TWO green leaves on a slender sprout from her hood, flared yellow raincoat with TWO brown toggles and patch pockets, navy shorts and bright lacquer RED rain boots with buckles. Has ONLY ONE small jade-teal umbrella with a curved J handle, folded when not in use. Human character, two hands and two boots only. Every frame has the same character size with head width just over half her standing height. Excellent silhouette clarity at 96 px. Crisp detail, no white border, no sticker. No other objects or characters, no labels, text, lines, frames, shadows, ground, watermark or scenery. True transparent alpha background, clean sharp edges. Include every leaf, boot and umbrella tip. Create exactly NINE full-body renders in a STRICT 3 columns by 3 rows square sheet, invisible grid of equally-sized SQUARE cells. One full cutout centered on every cell, clear 8% completely transparent gutters at all four boundaries of EACH cell. Make all body parts stay well inside their own cell. Consistent camera, head size and proportions. Each is a distinct key gesture for 2D animation. Follow row order precisely.
Nine poses, new clean sprite animation keyframes, playful little courier. No background. First four: peek-a-boo, standing in same spot with red boots together facing the viewer. 1. Looks to viewer's right in curiosity, closed umbrella in front. 2. Half open umbrella in front of body, eyes and smile clearly visible above. 3. Completely hides behind a round teal umbrella seen from the top, held like a little shield by the girl. Face totally hidden, only red boots, yellow hood top, and two leaves poke out over it. 4. Peeks from behind that teal umbrella down to viewer's right, revealing half her face with ONE bright big amber eye, the rest still hidden. One umbrella with rounded panels, no face printed on it.
5 and 6 are balance poses. She stands in her normal yellow raincoat on tiptoes with red boots squeezed close together like a tightrope walker. Umbrella fully FOLDED held out horizontally as a balancing pole. 5 leans left, one arm and umbrella extended to the right. 6 leans right, opposite arm out, wide-eyed with puffed cheeks and bent leaves.
Third row 7,8,9: the quiet nest. Seated facing viewer's right in 3/4 view on invisible ground. 7 sitting with knees up, hugs her shins, her single closed umbrella tucked at side. 8 wraps yellow raincoat over knees, eyes half closing, red boots stick out. 9 curled up like a little round yellow seed, cheeks above high collar, sleepy smile, sprout leaning to one side, boots peeking out. NO props apart from her own umbrella. Keep every full figure well inside its own square, especially the umbrella, tips and leaves.
```

### [伞柄钓珠和倚伞午睡](qingya-fishing.png)

前两行从 y = 413 的间隙分开，为嫩芽顶端的水珠留出空间。第 1–6 张为 184–189，对齐靴底，伞柄探到脚边再勾起水珠，水珠跃上嫩芽。保留第 6 张珠子两侧的晃动短线。第 7–9 张为 190–192，打哈欠后倚着伞柄入睡，按帽子的位置对齐，容许一只靴子翘起。

原画 SHA-256 为 `9f2afce0f19b10bd5bce52e0ead819c9be4e80ad48e15a49e46a9b8b79f4076a`。

```text
References: qingya/portrait.png, qingya-source/glide.png

Production animation sprites for PetVerse. Reference 1 is the EXACT approved original anime rain courier Qingya, reference 2 is her animation model. Match her precise compact chibi proportions, trim lively fine colorful ink outlines, beautiful glossy soft cel shading. Identical face, expressive big honey amber anime eyes, rosy cheeks, short outward flick dark teal bob, hood always up, bright golden sunflower YELLOW glossy hood, TWO green leaves on a slender sprout from her hood, flared yellow raincoat with TWO brown toggles and patch pockets, navy shorts and bright lacquer RED rain boots with buckles. Has ONLY ONE small jade-teal umbrella with a curved J handle, folded when not in use. Human character, two hands and two boots only. Every frame has the same character size with head width just over half her standing height. Excellent silhouette clarity at 96 px. Crisp detail, no white border, no sticker. No other objects or characters, no labels, text, lines, frames, shadows, ground, watermark or scenery. True transparent alpha background, clean sharp edges. Include every leaf, boot and umbrella tip. Create exactly NINE full-body renders in a STRICT 3 columns by 3 rows square sheet, invisible grid of equally-sized SQUARE cells. One full cutout centered on every cell, clear 8% completely transparent gutters at all four boundaries of EACH cell. Make all body parts stay well inside their own cell. Consistent camera, head size and proportions. Each is a distinct key gesture for 2D animation. Follow row order precisely.
Tiny rain courier sitting on an invisible wide windowsill. Show the entire character seated with both boots forward, all upright, 3/4 looking to viewer's RIGHT. The top two rows tell a story about fishing up ONE large luminous turquoise water bead using the J shaped handle of her single CLOSED teal umbrella. Keep the hood and sprout unmistakable. The drop touches the handle or her body at all times. No fishing rod, water surfaces or furniture.
Top row. Left: holding the folded umbrella by its folded fabric carefully, with the hooked handle pointing forward and down on viewer's right, looks down curiously. Middle: leans forward, dips the curved J handle next to a red boot, concentrating. Right: a big shiny turquoise water bead the size of her hand curls around the hook, her round eyes wide.
Middle row. Left: raising umbrella with hook up at cheek level, the turquoise bead is perched on hook, fascinated. Middle: shiny cyan bead has bounced onto the green leaves and is balanced like a pearl. Looks upward with little O mouth, holds umbrella vertically. Right: bead wobbles on bent sprout, delighted closed-eyed smile, lifted hand trying to touch her sprout, folded umbrella across lap.
Bottom row: three quiet napping sprites. No water bead. Left: adorable yawn, both hands stacked on the hook of closed vertical umbrella leaning next to her face, leaves droop. Middle: eyes closed peaceful cat-like mouth, rounded shoulders, rests cheek on folded hands on umbrella handle, one red boot tilts to the side. Right: sleeps more deeply on the folded umbrella, leans a bit further, green leaves slouch, tiny smile. NO duplicated umbrella, only one stem and two leaves. Keep 8 percent empty transparent gutters between sprites.
```

### [伸伞指向和跨窗短跳](qingya-bridge.png)

沿 y = 413、827 切开，给第三行回弹姿势的叶尖留边。九格统一按 8/13 缩放。第 1、2 张为 193、194，竖伞望向右边，再眯眼伸伞指向落点。第 3、4 张为 195、196，伞收向身后，屈膝准备。第 5–7 张为 197–199，腾空时按躯干对齐，留出前伸的靴尖和身后的伞尖。第 8、9 张为 200、201，落脚时保留靴旁水花，随后站直举拳。

原画 SHA-256 为 `576cac9bf7b91400fcf98ccfbfdf789c5bf7f50c65278c29e9014126041bdbc7`。

```text
References: qingya/portrait.png, qingya-source/glide.png

Production animation sprites for PetVerse. Reference 1 is the EXACT approved original anime rain courier Qingya, reference 2 is her animation model. Match her precise compact chibi proportions, trim lively fine colorful ink outlines, beautiful glossy soft cel shading. Identical face, expressive big honey amber anime eyes, rosy cheeks, short outward flick dark teal bob, hood always up, bright golden sunflower YELLOW glossy hood, TWO green leaves on a slender sprout from her hood, flared yellow raincoat with TWO brown toggles and patch pockets, navy shorts and bright lacquer RED rain boots with buckles. Has ONLY ONE small jade-teal umbrella with a curved J handle, folded when not in use. Human character, two hands and two boots only. Every frame has the same character size with head width just over half her standing height. Excellent silhouette clarity at 96 px. Crisp detail, no white border, no sticker. No other objects or characters, no labels, text, lines, frames, shadows, ground, watermark or scenery. True transparent alpha background, clean sharp edges. Include every leaf, boot and umbrella tip. Create exactly NINE full-body renders in a STRICT 3 columns by 3 rows square sheet, invisible grid of equally-sized SQUARE cells. One full cutout centered on every cell, clear 8% completely transparent gutters at all four boundaries of EACH cell. Make all body parts stay well inside their own cell. Consistent camera, head size and proportions. Each is a distinct key gesture for 2D animation. Follow row order precisely.
All nine are new poses of the same tiny courier as a stop-motion leap to the viewer's RIGHT. Turn her three quarters, clearly looking toward viewer's RIGHT. Keep her ONE small teal umbrella fully closed with a crook handle. Hold the folded umbrella in one hand only. Short jump with no flying. Keep toes of boots and leaves inside each grid cell.
Top row: (1) standing in profile looking to the right, head tilted, folded umbrella upright. (2) holds her folded umbrella horizontally in arm extended to the right, pointing toward a destination with umbrella tip, squints one eye to measure the distance. (3) steps into jump preparation, red boots together, leaning forward right, folded umbrella swept behind.
Middle row: (4) deep crouch knees bent, leaves bent, red boots planted, arms back ready to spring. (5) springs up toward upper right with a big skip, raincoat flares, boots trail behind. (6) JOYFUL leap in midair, knees tucked up, red boots together, stretches free hand to our RIGHT, umbrella closed trailing to the left.
Bottom row: (7) descending, stretches both boots forward to land, leaves swept back. (8) squashes into knees deeply bent on landing, eyes closed, two tiny aqua splashes touching the outer soles of her red boots. (9) pops back up proudly, hands up, smile, two little drops sticking to her boots, umbrella still firmly closed. Do not put a sheet of water, lines or effects under the boots. Keep umbrella short so every pose stays inside its own square.
```

## v1.4.0 接龙、重逢与回应

两张画纸均以晴芽的形象和动作原画为参考，用内置 `image_gen` 制作。每张 1536 × 1024，分为三列两行。[定位表](../tools/qingya/cels.mjs)按行选择原画，沿用原朝向。[采样器](../tools/cels.mjs)过滤 alpha 小于 32 的底色，等比采样，最下方 alpha ≥ 128 的像素对齐 y = 250。

### [嫩芽弹水和雨靴踢水](qingya-drop.png)

采用第二版透明修订稿。上排 202–204 按 1/2 取格，眼睛追着水珠，嫩芽受压后弹起。下排 205–207 按 11/25 取格，对齐支撑靴，保留踢出的水花和最后一滴靠近地面的水珠。减弱动效分别取 204 和 206。

透明修订稿 SHA-256 为 `c5244963ab35e1f9f605e5c24492d80b57a80a3498dc79de49e00070537d94ee`。

先安排六个姿势。

```text
Production animation sprites for PetVerse. Reference 1 is the EXACT approved original anime rain courier Qingya, reference 2 is her animation model. Match her precise compact chibi proportions, trim lively fine colorful ink outlines, beautiful glossy soft cel shading. Identical face, expressive big honey amber anime eyes, rosy cheeks, short outward flick dark teal bob, hood always up, bright golden sunflower YELLOW glossy hood, TWO green leaves on a slender sprout from her hood, flared yellow raincoat with TWO brown toggles and patch pockets, navy shorts and bright lacquer RED rain boots with buckles. Has ONLY ONE small jade-teal umbrella with a curved J handle, folded when not in use. Human character, two hands and two boots only. Every frame has the same character size with head width just over half her standing height. Excellent silhouette clarity at 96 px. Crisp detail, no white border, no sticker. No other objects or characters, no labels, text, lines, frames, shadows, ground, watermark or scenery. True transparent alpha background, clean sharp edges. Include every leaf, boot and umbrella tip. Create exactly SIX full-body renderings on a landscape 3:2 transparent canvas, STRICTLY three columns and two rows. Each rendering centered on its own equal SQUARE cell with an 8% fully transparent gutter on all edges, one whole head, body, two feet and two green leaves fully within EACH square. No props except her one neatly folded turquoise umbrella and the indicated droplets of turquoise water. No text or decoration. This is still illustration of six lively key poses from this original character's own approved model, consistently polished and expressive.
TOP ROW: seated facing the viewer, exactly like the second reference with her boots pointed forward, folded umbrella clasped with two hands. She follows a single aqua droplet with her eyes. Upper left: the weight of the glossy water bead on the green sprout bends the leaves down to the viewer's left, eyes crossed upward, pursed lips. Upper middle: bends her head down with eyes squeezed shut, the two leaves folded low and bent right by the splash of water, just a few bright droplets. Upper right: her head springs back up, leaves stand proudly skyward again, eyes closed in laughter, one round turquoise water bead pops up barely above the leaves. No droplet is allowed to clip the edge.
BOTTOM ROW: red boots kicking off a splash. Each is a standing three-quarter view turned toward the viewer's right, holding a single fully visible closed green umbrella at her side, one support boot on ground. Lower left: bends knees and lifts right knee, surprised to spot water on her toe. Lower middle: playful full forward kick to right at waist height, bright turquoise water beads fly from the TOE OF HER BOOT; other foot planted. Lower right: settles down with two boots planted, grinning with eyes closed, a last droplet rolling off toe. Every body part isolated with comfortable clear transparent margins.
```

以同一张画纸为输入，提取透明背景上的人物和水珠。

```text
Cleanly cut out the SIX original PetVerse Qingya raincoat sprites from the supplied reference. Return an RGBA PNG with genuine fully transparent negative space everywhere between every character and every detached water drop. REMOVE ALL previous background colors, haze, shadows, ground, glow, translucent fog and halos. Do not replace with any flat backdrop or checkerboard. Preserve the same 3-column, 2-row sprite layout on a landscape 1536×1024 transparent canvas. Each figure fits inside its own 512 square, including leaves, accessories, shoes, drops with padding. Keep all 6 distinct gestures in their original order and preserve the little blue droplets completely, including detached ones. Keep the model, body shapes, proportions, dark clean edges, chibi anime style, cyan umbrella, green sprout, navy hair, yellow raincoat and red boots exactly as shown. No outlines outside the art, no border, no text, no glow or shadow, strictly transparent empty regions. True transparent cutout sticker sprite sheet.
```

### [抱伞、举伞和脚边的影子](qingya-welcome.png)

下排嫩芽高于画纸中线，沿 y = 475 的空隙分行。上排 208–210 按 1/2 取格，分别用作抱伞点头、举伞招呼和侧脸贴帽。举伞后接 79、80、79 挥手。下排 211–213 依次按 43/100、23/50、43/100 取格。211 和 212 接在回头的 140 后，目光落到脚边。213 与屈膝的 3 交替，让靴尖轻点两次，保持脚边干爽。

原画 SHA-256 为 `7edde90302d11fe115c0015280ab0fd528b4206e7258841a02998e6b714213e3`。

```text
Production animation sprites for PetVerse. Reference 1 is the EXACT approved original anime rain courier Qingya, reference 2 is her animation model. Match her precise compact chibi proportions, trim lively fine colorful ink outlines, beautiful glossy soft cel shading. Identical face, expressive big honey amber anime eyes, rosy cheeks, short outward flick dark teal bob, hood always up, bright golden sunflower YELLOW glossy hood, TWO green leaves on a slender sprout from her hood, flared yellow raincoat with TWO brown toggles and patch pockets, navy shorts and bright lacquer RED rain boots with buckles. Has ONLY ONE small jade-teal umbrella with a curved J handle, folded when not in use. Human character, two hands and two boots only. Every frame has the same character size with head width just over half her standing height. Excellent silhouette clarity at 96 px. Crisp detail, no white border, no sticker. No other objects or characters, no labels, text, lines, frames, shadows, ground, watermark or scenery. True transparent alpha background, clean sharp edges. Include every leaf, boot and umbrella tip. Create exactly SIX full-body renderings on a landscape 3:2 transparent canvas, STRICTLY three columns and two rows. Each rendering centered on its own equal SQUARE cell with an 8% fully transparent gutter on all edges, one whole head, body, two feet and two green leaves fully within EACH square. No props except her one neatly folded turquoise umbrella and the indicated droplets of turquoise water. No text or decoration. This is still illustration of six lively key poses from this original character's own approved model, consistently polished and expressive.
Only the original girl, with two green leaves, NO floating drops or marks. TOP ROW: three SEATED key poses for greeting a loved one in the same front pose as reference 2 with closed small folded umbrella between her hands. Top left: shyly leans forward against her folded umbrella with both hands clasped around it, smiling with eyes closed, cheeks pink, face tilted left in a sweet bow, leaf sprout bends along. Top middle: looking up delighted, raises her folded green umbrella with one hand slightly above shoulder level as if saluting, raises the other small hand in an exuberant open palmed greeting, all fingers together. Top right: both arms gently hug folded umbrella close across her chest, leaning forward with eyes closed and content pink blush, one gloved hand touching the edge of the hood near her cheek.
BOTTOM ROW: three STANDING key poses, clearly looking down at her red boots and the ground at her right side; no ground or shadow is actually drawn. Lower left: turns to her right, looks down curiously over right shoulder at her own heel, deep tilt. Lower middle: profile to viewer's right bending over to inspect the toe of her forward boot, points one little finger down near the red boot, closed umbrella in opposite hand. Lower right: heel raised, toe planted forward as she gently taps and points toward the spot on the ground by the toe with the folded umbrella, smiling merrily looking down. Different gestures and weight balance in each pose.
```

## v1.5.0 吹泡泡

### [伞尖顶泡和雨靴溅水](qingya-bubble.png)

以晴芽原有造型表为参考，用内置 `image_gen` 生成一张 1536 × 1024 的透明 PNG。原画整张保留。[定位表](../tools/qingya/cels.mjs)以 512 × 512 分为三列两行，按 9/20 等比采样。下排靴底比上排低五个原画像素，分排对齐 y = 250，使收伞时的身高和原坐姿接近。[采样器](../tools/cels.mjs)滤去 alpha 小于 32 的散点，保留离开伞尖的泡泡和溅出的水滴。

上排 214–216 从横伞接泡、抬高伞尖到仰头笑看泡泡飘走。下排 217–219 从俯身看泡、闭眼迎水花到睁一眼看靴面。原画破泡时有三滴水向外溅开，最后两滴落在靴面。两段都以 6 坐好，减弱动效分别用 216 和 218。

原画 SHA-256 为 `04ef0fce553aeccc0efc561801f23025f988c17dd1215ab4831485ed0aa4bd51`。

```text
Production-quality transparent sprite sheet for our original PetVerse Qingya. Use the supplied character sheet as the exact model. Create SIX NEW separate whole-body chibi anime drawings in a landscape 3:2 transparent image, exactly 3 equal columns × 2 equal rows. Each figure fits in a separate invisible square cell. Constant seated scale. Align boots near 91% of cell height. Keep 6% clear air inside each square on all edges including the sprout, umbrella tip and soap bubble. Do not crop any body part. Always the same character in each cell, with the model's SHORT teal bob, amber eyes, yellow raincoat with hood up, exactly one two-leaf sprout growing on the hood, red boots, and one closed, folded turquoise umbrella with round hooked handle and a little gold tip. Crisp dark hand-inked clean contours, glossy cool shadows, warm highlights like the reference. Same chibi proportions, face toward us, body angle slightly to viewer right. Keep hands and folded umbrella anatomically consistent.
Two short stories with the same exquisitely lustrous SINGLE airy SOAP BUBBLE, a round sphere a little bigger than one of her eyes, strong cyan rim with pink-lilac and warm gold reflections, clear blue translucent interior and two crisp white specular highlights. Clear at 96 px. Make the gestures visibly different.
TOP ROW, left to right, she sends the bubble up with the tip of her umbrella. (1) She looks down with an O mouth at the bubble settling on the gold tip of the folded umbrella which she holds almost horizontally across her knees, hook on the left and rounded tip to viewer right. (2) Lifting the tip diagonally up toward her right cheek with a playful surprised expression, bubble perched on the raised tip. (3) She beams up with an open smile at the soap bubble flying free high beside her hood, umbrella tip pointing up under it.
BOTTOM ROW, the bubble pops instead. (4) A fragile wobbling bubble very close to the tip above her right boot. Curiously bending to look down. (5) Eyes squeezed shut, surprised little grimace, umbrella lowered, as the bubble bursts into a small tight ring of 4 distinct glossy aqua drops next to her right boot. (6) One eye peeks down with an amused smile, both hands clutch the umbrella across her lap and two tiny lingering blue drops glisten on her red boot. No soap bubble in cells 5 and 6.
Use TRUE transparent negative space everywhere between drawings, no backdrop, lighting wash, white, checkerboard simulation, flat color, border, ground, shadows, glow or extra effects. No panel lines, text, lettering or watermark. Output RGBA PNG on transparent background.
```
