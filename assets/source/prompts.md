# 星月幼年动作的生成记录

使用内置 `image_gen`，所有调用均开启 `transparent_background`。以下按依赖顺序标明参考图，编号指本页的生成结果。提示词用于记录制作过程。离线重建使用 [01–12 整理后的分层源图](poses.png)、[13 贴边姿势](edges.png)、[15 地面姿势](ground.png)、16–19 与 21–26 的十张透明源图，27 的轻拨分层稿、31–33 整理的过渡原画、34–36 的透明修订稿、37–39 的三张窗沿原画、40 的接龙原画和 41 的星尾托泡原画。角色素材与衍生创作的授权范围见[项目许可](../../LICENSE)。

## 01 站立与初步步态

依次输入透明原画、三联图。左上站姿用作待机。其他步态供拆分关节时对照。

```text
Use case: identity-preserve. Asset type: transparent 2 x 2 quadruped animation sprite sheet.
Image 1 is the approved 3D plush character identity and facial materials. Image 2 is the approved pose guide. Redraw ONLY the standing little baby in pose A from image 2 as FOUR separate WALK-CYCLE keyframes on ONE square transparent canvas. All four figures have precisely pose A's proportions and 3/4 side view, facing RIGHT with the body extending LEFT. Use the same camera, same head angle, same face and exact same scale in every cell. Big round baby face, expressive honey-amber almond eyes with whites and catchlights, tiny nose and W mouth, pink blush, curved short fuzzy gold horns, a gold crescent opening RIGHT with three tiny golden dots per side. Rich deep indigo-violet silky dense fluffy fur with individually lit hairs, pale lilac muzzle and bib and toe ends. Small folded pale lilac bat wings on its upper back, thick purple question-mark curled raised tail on the left with a single plump golden five point star on its very end. No collars or extras.
Layout: square canvas split into 2 rows of 2 equally sized invisible square cells. Center each complete cutout inside its own quadrant with a transparent safety margin on ALL sides. Perfectly clear gaps. No gridlines, no labels, no numbers, no words, no human, no floor or cast shadow, no effects. Clean genuine alpha.
Only change leg poses between the four sprites. Keep the head level and size, near wing and smile consistent. Top left: still standing, four short plush legs upright with all four paws planted, watching up and right, as in A. Top right: walking to the right, nearest FRONT paw reaches FORWARD to the right and nearest rear leg extends BACK to left. Bottom left: walking passing position, nearest front leg supports, nearest back paw lifted under the belly. Bottom right: reverse stride, nearest FRONT leg angles BACK under belly toward left, far front paw reaches forward to right, nearest rear paw reaches forward. Show all four legs with clear negative space. All noses point right. Cinematic soft top-left studio light as in the references, tactile full 3D plush voxel-free realism. No cartoon outlines. No sheets of poses B or C.
```

## 02 反向步幅

依次输入01、三联图。对照前爪主动伸出和后腿蹬地。

```text
Use case: identity-preserve. Image 1 is an in-progress transparent walking sheet, image 2 the original 3D plush look reference. Complete the OPPOSITE half of this little baby's WALK CYCLE. Render four new full-body transparent frames which fit perfectly with Image 1. Same camera, direction and height of head, pose A right-facing quadruped. EXACTLY match the big round kitten face, gold horns and crescent, tucked lilac bat wing, little smiling W mouth, silky deep violet hair, lavender toes and gold star-tipped question mark tail curling up on the left. Keep the torso still and knees short and chubby. The legs MUST STEP, do not make four identical poses.
In EVERY frame, show the NEARER FRONT PAW (the one just to the right of center, below the ear and wing) REACHING FORWARD toward screen RIGHT. Keep the OTHER FRONT LEG behind it, foot more to the LEFT under the chest. Similarly show NEAR HIND PAW moving FORWARD below belly, far hind paw behind it toward the left.
Top left: nearest front leg bent and lifted in a cute high step reaching forward to the RIGHT, far front planted, hind foot pushing back. Top right: nearest front leg stretching FAR FORWARD on a diagonal to the RIGHT with lilac paw about to land, far front planted beneath chest further left, rear legs apart. Bottom left: contact pose, nearest front foot has touched ground ahead, far front foot behind it is just about to push off, far rear foot starts to lift. Bottom right: near front paw supports weight, FAR front foot raised BENT UNDER THE CHEST and the nearer hind leg takes a big stride forward below the belly, far back foot on ground. Show all four legs. These are STEPS, not leaps.
Exactly a 2x2 sheet on a square transparent canvas. Keep the same head in all four views. Leave clean fully transparent space all around all four silhouettes, generous safety margin, no cropping. No accessories, no lettering or lines, no floor, no shadows, clean alpha cutouts with visible fluffy fur.
```

## 03 行走分层

依次输入01、02。使用上半身和下方四个独立腿件。

```text
Use case: precise-object-edit. Production rigging assets for an animated plush toy. Image 1 is the EDIT TARGET, a 2-by-2 animation sheet. Image 2 is the same toy walking, reference for the legs. Recreate ONLY the TOP LEFT standing toy of Image 1 as separate reusable transparent parts for a cutout puppet. One square canvas of separated components.
In the UPPER HALF of the image: one complete TOP LEFT pose of Image 1, with its FOUR PLUSH LEGS REMOVED. I need the exact same head and face at the exact same size relative to the torso as the top left figure of Image 1, same rich deep purple fur, eyes with whites looking up and RIGHT, gold crescent, horns, lilac cheeks, chest and same small bat wing, same large upright curly star-tipped purple tail on the LEFT. The plush torso stops at the smooth, horizontal, softly curved furry belly, with NO LEGS and NO PAWS OR FEET at all, just uninterrupted rounded plush between rump and chest. This is a layer for animation. No holes or seams. Keep its whole fluffy tail and its star.
In the LOWER HALF: four INDIVIDUAL separate matching stuffed plush leg pieces laid out in one horizontal row with clear gaps and transparent space around each. Each is a single fluffy rounded deep bluish-purple bean-like limb with rounded lavender paw at bottom, smooth continuous fur, no visible seams. First a slightly chunky plump bent hind leg with a lilac foot, then a straight front leg with a soft lilac foot, then a curved foreleg reaching diagonally RIGHT with a lilac paw, then a hind leg stepping back with its foot extending to the LEFT. All leg parts are as in the reference, large enough to clearly see their soft 3D fur.
CRITICAL: one upper body without legs above, four separate leg parts below. True transparent empty pixels between every cutout and all around them. No text, no borders, no outlines, no flat art, no shading below the pieces, no cast shadows, no ground plane.
```

## 04 抚摸表情

依次输入01、透明原画、三联图。四个表情经 05 清理底色后使用。

```text
Use case: identity-preserve. Asset type: 2 x 2 clear-alpha keyframe sheet, square.
Image 1 is the EDIT TARGET. Take the TOP LEFT standing pose from Image 1 and show four subtle consecutive changes in its expression while being petted, as four separate full-body cutouts in the same layout. Images 2 and 3 are original fur, facial identity and pose A reference only. All four babies stay standing on four legs and look to the RIGHT, tail on LEFT. Keep every paw on exactly the same spot in each invisible square cell, same body, same perspective, identical baby head proportions, distance, lighting, rich deep indigo-purple fluffy fur, lavender cheeks and chest and folded bat wing, two small curved gold horns, a gold crescent and two trios of gold dots, tiny W smile. A single gold five-pointed star must cap its thick curling tail on the left in EVERY frame.
Top left: upright like the original top left, both honey-colored almond eyes half-lidded in a soft contented squint, smile. Top right: close both eyes into adorable relaxed upwards arcs while smiling, small pink blush, lift nose. Bottom left: eyes shut happily, pronounced soft cheek blush, tip head farther up towards an invisible stroking hand, ears relaxing slightly back, smile open a little with tiny pink tongue. Bottom right: still happily eyes-closed, nuzzle the face forward to the right with the head nestled slightly LOWER than the first pose and ears angled sideways. Keep eyes visibly closed in three of the cutouts and a gently varied head angle.
True transparent canvas. Precisely two rows and two columns. Four equal scale complete figures, clean gaps all around each one, no overlap, generous clear space to all edges. Absolutely no hand, no heart, no text, no effects, no trail, no floor, no cast shadow, no labels, no borders. Lush fine-hair 3D plush realism, no drawing or outline.
```

## 05 清理抚摸透明底

依次输入04、01。四格均使用。

```text
Use case: background-extraction. Image 1 is the edit target: preserve the exact four poses, faces, layout and colors of these four 3D fluffy purple baby pets in the same 2-by-2 sheet. Remove all of the background and all haze from Image 1. Deliver each figure as a clean isolated full body alpha cutout with genuine empty transparent pixels everywhere outside its fur silhouette. The gaps between the sprites and between legs must be 100 percent transparent, no white, no glow, no shadows, no floor, no tint, no noise, no gradient, no visible texture outside the character, zero opacity around them. Keep the exact fur edge hairs on the figures. Preserve the tail star on the left and every gold horn, the leg poses, the four different eye and mouth expressions, the delicate hair detail and original proportions. Image 2 is a reference for the clean transparent background only, use the poses of Image 1. Do not add text, borders or a checkerboard.
```

## 06 空中姿态

依次输入透明原画、三联图。确定垂爪与抱爪的差异。

```text
Use case: identity-preserve. A square 2-by-2 animation keyframe sheet made of FOUR complete, isolated cutouts with clean genuine alpha.
Image 1 is this exact fluffy baby dragon-kitten's approved head, face, fur and colors. Image 2 shows original pose A for its standing body and B for its front paws and pink paw pads. Draw them in NEW airborne poses. Match the luxurious cinematic 3D fine silky fur and lit golden details of Image 1. Baby-short legs, round body, huge head, two rounded ears, TWO stubby gold curved horns, deep indigo-violet plush, softly blushing cheeks, light lilac muzzle and tummy and paw tips, golden crescent opening toward the RIGHT flanked by little golden freckles, amber almond eyes with dark pupils and visible whites and catchlights, tiny nose and W mouth. A pair of small fuzzy lavender bat wings. Its one thick curved purple TAIL trails out to the LEFT, with a single golden five-pointed star fixed at its very tip.
Layout: two rows, two columns, four independent equal square cells. Lock the character size and camera: slight front three-quarter view facing RIGHT (nose just right of center, both eyes and both wings visible) in ALL four. Clear space surrounds the entire silhouette of each, DO NOT CROP.
Top row: dangling baby suspended by the scruff like a kitten, vertical body, both short front paws hanging limply just below chin and both back legs dangling straight down, hind paws BELOW body. Irresistibly cute surprised tiny 'o' mouth, round wondering amber eyes looking up, little bat wings folded at sides. Top left: relaxed dangling, tail low and swaying toward bottom left. Top right: same head in same position, feet kicked slightly outwards and tail swung further to the left.
Bottom row: the same pet just released and FALLING, a COMPACT distinct ball pose. Tuck both front paws close to the chest, pull knees up, show the little pink pads of both hind feet curled up toward viewer. Eyes open looking DOWN. Tail curves UP behind on image LEFT, star near ear height. Bottom left: wings still tucked, ears up and surprised tiny 'o' mouth. Bottom right: first small opening of both wings, easing toward smile and preparing to glide.
Transparent pixels everywhere around all four figures. No human, no fingers, no strings, no accessories, no extra objects, no motion lines, no background, no floor, no shadows, no halo. No words or borders or numbers.
```

## 07 清理空中透明底

依次输入06、01。作为 08、09、10 的角色参考。复用 05 的提示词。

## 08 悬垂

依次输入07、透明原画。使用右下姿态分离尾部与后爪。

```text
Use case: identity-preserve. Transparent 2 x 2 seamless dangling action sheet for a tiny furry creature. EDIT TARGET Image 1's TOP LEFT cutout ONLY. Image 2 is the baby character identity reference. Recreate the dangling top-left figure of Image 1 in all four cells with just the tail swaying and feet gently kicking. Make sure its two short golden horns are fully visible with generous clear margin above both of them. Every figure must hang in the air, hind legs extended straight DOWN, hind feet point down with no visible paw pads, front legs droop from the shoulders, front and hind paws fully separate. Curved indigo furry tail with ONE plump gold five-pointed star attached at its very end trails at left side of the body.
Lock the exact same irresistible, slightly surprised open-mouthed little face and fur, chin tilted looking UP RIGHT with huge amber almond eyes and whites, two stubby curved gold horns, crescent with tiny gold dots, deep blue-violet fuzzy plush and pink blush, little folded pale lilac bat wings at the sides, toes palest lavender. Keep the camera and its big round head in EXACTLY the same position in each frame. Only vary the tail swing and feet. Top left: tail curves down then left, star low by left foot. Top right: tail extends outward to left with star rising to hip level, feet drift right. Bottom left: tail swinging out far left and UP to shoulder height, both feet in the air. Bottom right: tail curling a little to left at knee height, feet drift a little left. Each separate figure centered in its own equally sized square quadrant of a square canvas. 12 percent transparent safety margin around EACH entire silhouette to avoid cropped horns and toes, NO clipping or touching. No text or symbols. No hands, strings, items, effects, no floor or shadows. Clean alpha with empty transparent space around each sprite, ultra-fine dimensional silky fur.
```

## 09 抱爪下落

依次输入07、透明原画。保留四个关键姿态。

```text
Use case: identity-preserve. Image 1 is the edit target. Recreate just the BOTTOM LEFT curled-up falling baby from Image 1, with exactly the same surprised expression, amber eyes looking down and to RIGHT, both lavender front paws tucked to chest and both hind paws pulled in with pink pads showing, fluffy starred tail raised behind and to LEFT, its short pale lilac bat wings tucked low. Image 2 is the approved character reference for plum-purple fine silky fur, facial features including crescent, gold horns and freckles. Make a transparent 2x2 animation sprite sheet with four separate isolated full body cutouts in four invisible squares.
In all 4 cells: the exact same compact silhouette in free fall, same relaxed downward-looking amber eyes with catchlights and whites, little surprised O mouth, same scale, same camera, consistent golden crescent and golden star tipped tail curving up beside head on the left. Only small changes in ears, feet and wings to show the wind in its fur, do not change the pose or direction. Top left: both tiny bat wings tucked close at the sides, knees pulled up. Top right: wings lift a little as tail gently curls upward and legs tuck in closer. Bottom left: both feet slightly extended toward viewer, a little further apart, wings rise to sides, still tucked. Bottom right: relax the knees together and same two small wings half open at its sides, preparing to fly. Wings never stretch wider than its tail.
Perfect clean zero-alpha background. Center each fully isolated silhouette in its own quadrant of a square canvas, 10 percent transparent margin on all sides of each body, wide clear gaps, no cropping, no gradients, no ground, no lighting spill, no shadows, no trails, no extra stars, no letters, text, grid or lines. High-end 3D plush, detailed dimensional hair, baby proportions intact.
```

## 10 展翼

依次输入07、透明原画。取得四个不同翼角，交 11 调整翼展。

```text
Use case: identity-preserve. One wide LANDSCAPE transparent animation sprite sheet in a 2 by 2 layout. Image 1 is the EDIT TARGET: use the exact curled, tucked-paws, big amber-eyed smiling baby in the BOTTOM RIGHT of image 1. Image 2 is the approved single portrait identity and rich fine purple plush material. Animate this baby spreading both wings to glide, FOUR separate airborne cutouts on the same sheet. ALL four are the same cute pet, paws drawn to chest and back feet dangling just in front, pink paw pads visible, face looking slightly DOWN and to the RIGHT, tail curving out to the LEFT with a plump gold five-point star at the tip, indigo-purple silky fur, lilac chin and bib, amber almond eyes with whites, little W smile, two short warm gold furry horns, 3D gold crescent opening RIGHT with a few tiny gold dots.
Main change: BOTH its pale lavender bat wings now fan out VERY WIDE past both sides of its head, with a firm curved leading edge and soft scalloped membrane like the original. Put the wings BEHIND the shoulders. Wingtip to wingtip is about twice the character's height. Make four clear wingbeat phases, all same scale and same body.
Top left: strong upstroke, BOTH big open wings stretched diagonally UP in a V with tips higher than horns. Top right: spread both wide in a gentle upward arc with wingtips at ear height. Bottom left: maximal HORIZONTAL wings, extended left and right, show the two scalloped lavender membranes. Bottom right: pronounced DOWNSTROKE with both wings arcing downward, wingtips reaching the height of the feet, underarm membranes visible, same width of wing bones.
Four separate full figures evenly spaced in a 2-column, 2-row grid, each centered in its own wide rectangular cell with empty space all around it and ample transparent margins. Wings and tail star must be completely visible and never touch or overlap neighboring figures. Real transparent empty background all around each fur cutout, alpha zero. Soft studio light within the character. No shadows outside, no glow, no speed lines, no accessories, no letters or text, no borders, no labels, no ground.
```

## 11 幼年短翼

依次输入10、透明原画。保留四个翼角，配合重心变化往返播放。

```text
Use case: precise-object-edit. Image 1 is a transparent animation sheet to edit. Image 2 is the approved 3D furry baby character and reference for shorter wings. Re-render the same four phases of wing action from Image 1, but give all the babies MUCH SHORTER LITTLE WINGS as in Image 2, to keep body large and consistent with its other animation poses. Make the sheet on a SQUARE canvas containing exactly TWO columns by TWO rows of separate, evenly spaced, full-body isolated cutouts, all perfectly contained with ample transparent margins and whitespace, no clipping.
Preserve Image 1's forward-facing slight right pose EXACTLY including the lowered honey eyes with whites, cute smile, fur, shape of round fluffy head, gold horns and crescent, legs and paws and pink paw pads, and curved tail with gold star to the left. Each little lavender scalloped bat wing extends just a LITTLE beyond the ears, so tip-to-tip width of the whole baby with both wings open is only about 1.2 times its height, like Image 2. Lock the scale and face/body in all four. Top left both wings reaching HIGH upward, tips at horn level. Top right wings lifted with tips at eye level. Bottom left wings extended horizontally, tips at shoulder level. Bottom right strong downward wingbeat, tips pointing down at feet level. Make the changes in wing angle very visible, keep them short enough for a square silhouette in all four cells. ALL FOUR FULL BODIES AND TAIL STARS VISIBLE entirely within their own square, each its own transparent margin, no clipping, do not let horns or toes touch the edges. Keep transparent background, alpha zero outside fur. Absolutely no text or grid or effects, no ground or cast shadows. Cinematic beautiful fine silk plush fibers.
```

## 12 落地

依次输入01、三联图。保留四个落地姿态，接 01 的站姿收尾。

```text
Use case: identity-preserve. Asset type: transparent 2 x 2 animation sprite sheet.
Image 1 is the EDIT TARGET. Make FOUR new landing poses of only the TOP LEFT standing dragon-kitten of Image 1. Image 2 is the approved reference for its 3D silky plush look, colors and standing pose A. Match the exact view, lighting, tail star on the left, folded lilac bat wing on the back and face to the RIGHT, head dimensions and four paws of the top left standing pose of Image 1. Stay at the same scale throughout, the four paws keep the same contact positions on an invisible ground line in ALL four frames, no growing or shrinking, no speed effects. Each should still face an identical right three-quarter direction.
Make a pronounced squash and recover landing cycle by bending the LEGS, moving the round baby head, and following through with the curling tail, still on FOUR FEET and with the belly above the ground. Top left: just touched down, four feet still almost straight, wings lifted slightly, eyes alert, head a little lowered looking at the floor. Top right: strong LOW landing crouch with all legs bent, muzzle LOW close above the front paws, ears back and eyes squeezed shut in a cute smile, plump tail still curved up behind the body. Bottom left: starts to straighten up on partially bent knees, shoulder rising, both honey eyes half open, gaze forward, folded wings. Bottom right: all four paws down, standing with head lifted back up high, both big amber almond eyes open, looking upward to the right like first reference, golden star-tipped tail curling over back.
Retain the short gold horns and curved gold moon with tiny gold dots, lilac bib and cheeks, deep indigo violet soft dense fine hair, little W mouth and blush. Entire figures centered each within its own quadrant with clear empty transparent space between. 2 rows, 2 columns, on one square canvas. Genuine transparency zero alpha outside fur. No glow, no shadow, no floor, no human, no letters or text, no gridlines or border, no objects.
```

## v0.2.0 的参考关系

参考素材来自本仓库 `7a1b95a`。使用 [portrait.png](../starmoon/portrait.png)（SHA-256 `0dd1c4467a08ffde6037965d16514fc25a912521c616a78f0294d4aa2f7d1a72`）和 [poses.png](poses.png)（`627d8835a4602a0b753ea4a736c99f0bb7e328cc8ab64398cda14dc38a9b0ae7`）。以下三次均使用内置生成，未使用外部 API 或第三方美术素材。离线打包读取入选的两张原尺寸透明源图，提示词不参与构建。

## 13 双爪挂顶、探头、攀爬

依次输入头像和分层源图。保留四格 [edges.png](edges.png)（SHA-256 `4256ee8cf13f9febb99c71d3e5de32341988d5095c9adda84499a3b2814fa399`）。挂顶姿态把两只前爪套准到同一接触线。探头只保留露出边界的头、前爪和肩。攀爬两格分别用于屈膝与换脚，交替松爪和抓边由分层脚本补齐。

```text
Use case: identity-preserve. Asset type: ONE square transparent 2x2 production key pose sheet. Image 1 is our approved baby pet portrait, face and materials. Image 2 is the same character's existing sprite sheet, reference only. Create 4 separate new poses of EXACTLY this tiny plush pet, one in each equally-sized invisible quadrant. No other creatures. Precise luxurious 3D fine furry fibers in deep indigo-purple, pale lilac fluffy muzzle chest and fingertips, blush, very large head, two round ears, two short golden curved horns, puffy metallic-gold crescent opening to screen RIGHT and tiny gold freckles, shiny amber eyes with dark pupils and whites, a tiny W smile. Short baby limbs, two little lilac bat wings, one thick purple curling tail with one golden 5-point star on its very tip. Each is a clean cutout with clear space on all four sides. True fully transparent background. Soft lighting like image 1, no cast shadows outside.
TOP LEFT: HANGING by BOTH FRONT PAWS high OVERHEAD from the same invisible horizontal ledge, front view. Both arms stretch straight UP left and right of face, two curled lilac furry gripping paws clearly ABOVE both horns at the SAME HEIGHT, far apart. Round belly and both little hind feet dangling down, tail sweeps down to right, star on end. Looking upwards with small delighted open mouth. Paws are highest part, no visible ledge or bar!
TOP RIGHT: PEEKING AROUND a vertical corner. Lean the head inquisitively to screen RIGHT, huge gleaming eyes looking toward the right, one little front paw above the other on the LEFT as if holding the same INVISIBLE vertical edge at the left of its chest. Head and both eyes to the RIGHT of the paws. Body leans diagonally, peeking around the corner. No actual corner or wall, just creature.
BOTTOM TWO: two successive frames of the pet CLIMBING DOWN an INVISIBLE vertical wall on the LEFT of the pet. Upright in profile facing screen LEFT with body and star-tipped tail hanging off towards the RIGHT, face turned a little to us, eyes looking down, both front paws stretched out LEFT at different heights to grip the same invisible vertical edge. Hind feet braced against same invisible wall, knees bent. Show TWO distinct forelimbs, staggered, one above the other. Hugging the edge like a koala. BOTTOM LEFT: near forepaw grips HIGH by ear, far paw low at chest height, near hind knee tucked, far hind foot stretched lower. BOTTOM RIGHT: take a step DOWN: near front paw now reaches LOW, far front paw grips HIGH, near hind foot extended downward, far knee tucked. Keep both bodies same dimensions, position and view. No visible wall.
Every figure entirely visible, complete, even margins around all edges including gripping paws, no overlap. Absolutely NO objects, no ledges, no bars, no lines, no text, no labels, no borders, no effects, no floor, no shadows or halos, no checkerboard. Empty space between the separate plush sprites is genuinely transparent.
```

## 14 地面动作排姿

依次输入头像和分层源图。初稿（SHA-256 `cccdf0344eea7fa137017e3f22f0a7e589f15c5cb2bbb29028ce1e1a2d23e209`）的角形和额饰与原画有差异，仅为 15 提供姿势参考，不参与打包。

```text
Use case: identity-preserve. Asset type: ONE WIDE transparent 3-column, 2-row animation key pose sheet. Image 1 is our baby pet identity and fur reference, Image 2 is the existing action guide. Make SIX clear isolated new poses of this exact original pet. Each centered in one equally sized invisible square with a generous margin. Two rows of three. Full bodies, show every paw, horn and tail tip, no overlap.
Keep reference's very large round baby head, two round ears, two small golden horns, plush gold crescent opening to screen RIGHT with tiny gold freckles on both sides, expressive large honey amber eyes with whites, tiny W smile, blushing cheeks. Tactile 3D fine silky fur in rich deep indigo-violet, pale lilac fluffy cheeks, chest, toes, tiny pale lilac folded bat wings. Short chubby legs. ONE purple fluffy curling tail with ONE gold 5 point star attached to its end in every figure. Camera eye level, same lighting, size, proportions and floor height. No accessories, no lettering.
Read LEFT to RIGHT:
TOP LEFT: Same quadruped STANDING with its body facing RIGHT and high curling tail to the left as Image 2 top left, but baby has turned its whole FACE to look curiously directly at the viewer with both ears pricked up, eyes wide and little surprised 'o' mouth. Keep all four paws on ground.
TOP MIDDLE: Identical four paws and torso facing right. Turn head to glance BACK over shoulder toward the LEFT at the raised star on its tail, tilting ears and smiling.
TOP RIGHT: Sitting up on its round haunches with hind paw pads showing, three-quarter view toward right. Gazes with fascination to the RIGHT at the golden star of its OWN TAIL curling round from its bottom UP ON THE RIGHT at eye level. Raises one little front paw toward the star to play with it. ONE star on tail only.
BOTTOM LEFT: Same seated playing pose as top right, leans to the right to actually TAP the star on its own tail with a front paw extended to the right, eyes joyfully squeezed shut. Its thick purple tail curls UP at the right, gold star at tip is still visible.
BOTTOM MIDDLE: Lying flat on belly facing RIGHT, head up but sleepy half-lidded eyes, both front paws stretched forward to RIGHT. Curved star-tipped tail on left curled around flank, tiny wings relaxed and folded. This is a quiet little cat about to nap.
BOTTOM RIGHT: Same lying baby now fast ASLEEP, chin RESTING DOWN on its two extended paws, closed eyes curved in sweet sleepy smile. Horns tilt forward, ears lowered. Plump sleeping body and tail curl to the LEFT, tail star lies on ground beside it. Make the whole pose low and horizontal.
Make SIX full detailed 3D furry plush cutouts. True empty TRANSPARENT alpha between sprites and outside all shapes, no cast shadows, no glow, no extra stars, no scenery, no floor or rug, no text, no lines, no grid or background, no cropping.
```

## 15 张望、拨尾星和休息

依次输入头像、14 和 13。保留六格 [ground.png](ground.png)（SHA-256 `5c139141454ac209a0f9f7f3533d9414f32582c3536fd02ef0e06c45d10d6525`）。采用两种视线、抬爪与拨到星尖、半睁眼与伏睡。按各格轮廓裁切，脚底套准到 y = 250。挂顶时另从 01 的尾尖提取原有星星部件。星芒由离线脚本绘制。

```text
Use case: identity-preserve. Image 1 is the exact approved character and plush material. Image 2 is our guide for SIX POSES ONLY. Recreate the exact deep indigo baby from Image 1 in ALL SIX distinct poses from Image 2. Match Image 1's face, its stubby CURVED furry yellow-gold horns bending IN towards each other, its honey-amber round eyes with whites, plush gold raised crescent with 3 gold dots on each side on the FOREHEAD (never on cheeks), fluffy lilac cheeks, lilac toes, pink paw pads, and its deeply saturated blue-violet fur with bright rim highlights on long individual silky hairs. Image 3 shows this same character from some other angles. The first image is the correct face, eyes, shininess, fur and colors, NOT the second one. Keep Image 1's wing and star shapes, no accessories.
Three columns by two rows on a wide canvas, SIX COMPLETE separate plush cutouts with an even transparent margin all around, plenty of space between figures. Exactly follow the actions of Image 2, top left standing on all fours and face turned to camera with little o expression, top center same standing looking back at star to LEFT, top right sitting and raising paw to play with its own tail star to the RIGHT. Bottom left same sitting with eyes shut happily tapping the star on right, bottom center LYING down with sleepy eyes half shut, bottom right fast ASLEEP chin on paws and eyes closed. One attached GOLD STAR on the end of the purple tail of each creature. Each baby stays entirely within its own cell.
Clean transparent background, alpha ZERO outside the fur contours. Absolutely no backdrop, no light or star glow or shadow outside the figures, no gradient, no decorations, no grid or letters or words, no cropping.
```

## v0.3.0 的参考关系

16–18 依次引用 `26aee87` 的 [原画头像](../starmoon/portrait.png) 和 [分层源图](poses.png)，两者与上节记录的校验值一致。19 引用 16 和原画头像。四次调用均使用内置 `image_gen` 的透明背景模式，保留四张输出。[动作脚本](../tools/curiosity.mjs) 记录裁切坐标、分层范围、支点与节拍。

## 16 正面坐、惊喜与伏趴

依次输入头像和 01–12 的分层图，使用上排的收爪坐姿与抬眼歪头、下排的清醒伏趴与微抬头。保留内置工具的原始透明输出 [front.png](front.png)（SHA-256 `e308ad4da7cf58d3a05a03ce18ae717d5ee3a5b760d07a3d6fe3bd675e672c97`）。

```text
Use case: identity-preserve. One transparent production key-pose sheet for our original 3D plush baby moon dragon kitten. Image 1 is the approved character and exact face, fur color, horns, proportions and lighting to match, Image 2 our prior variation and pose guide. Fresh artwork for FOUR specific straight-on frontal poses. Camera directly in front at baby eye height. The face and body both face the viewer, symmetrical left and right, eyes look into our eyes. Keep the same huge round kitten head in all four. Soft deep saturated royal indigo-violet plush, luxurious individually lit fine silky fur, fluffy lilac cheeks with blush and belly, tiny nose and W smile, amber eyes with deep pupils, whites and white catchlights exactly like Image 1. Two stubby curved golden plush horns bending inward toward one another, gold crescent opening to the right centered above nose with 3 small gold dots on each side, two small folded lilac bat wings. ONE thick purple tail curls low to screen RIGHT with a plump gold five-point star attached to its tip beside baby on the ground. No accessories.
Layout: square 2 by 2 equal invisible cells, one COMPLETE isolated character centered in each quadrant, generous clear gaps around each figure, no clipping.
TOP LEFT: calm sitting upright, head perfectly level and straight, centered on body. Tuck both little forepaws together against the chest, both feet in front showing pink paw pads. Attentive warm direct eye contact and tiny W smile.
TOP RIGHT: the same seated body and foot positions. Notice us overhead in surprise! Both ears stand sharply UP, tip head curiously 16 degrees to one side, tip nose UP, both pupils lifted and looking UP with bright highlights, tiny adorable open round o mouth. Forepaws pulled a bit higher.
BOTTOM LEFT: lying FLAT ON BELLY like a cat, straight toward camera, both forepaws under the cheeks, fluffy chin resting heavily on both little lavender paws on ground, eyes wide OPEN looking straight at viewer. Hind feet are hidden behind. Tiny folded wings just visible behind ears on either side, tail curls on right. Head very low. Sweet awake smile.
BOTTOM RIGHT: same lying pose and paws supporting chin with eyes still OPEN, ears relaxing out sideways, tilt head a few degrees, chin slightly raised.
TRUE TRANSPARENT EMPTY ALPHA outside every silhouette. No glow, no floor, no ground shadow, no gradients, no backgrounds or checkerboards, no decorative elements, no lines, no numbers or text. Plush photorealism with soft studio key from upper left.
```

## 17 四足小跑

依次输入头像和 01–12 的分层图。左上伸展、右上前爪支撑、左下收腿、右下后腿蹬地。保留透明源图 [run.png](run.png)（SHA-256 `22376efe3896fe45b7f6fdd66955ed549e5160a3ea8986542777ba891551620a`）。

```text
Use case: identity-preserve. A 2x2 transparent sprite sheet. Image 1 is our approved original baby plush dragon kitten, Image 2 shows our poses. Redraw the SAME baby from the TOP LEFT picture in Image 2 running FAST ON ALL FOURS in a close side view facing screen RIGHT. Make FOUR different phases of a springy kitten gallop. Keep the sweet enormous round head in exactly the same horizontal RIGHT-facing profile (mostly one eye visible), same camera scale and focus in all frames. BOTH ears point back a little, intent amber eyes open with glossy highlights, cute determined little smiling mouth. Large head, short chunky little body, rich deep blue-purple indigo fluffy fur with fine silky individual hairs, lit like Image 1, fluffy lilac muzzle, cheeks, ruff and paws. Short gold crescent and golden dots on forehead, two small curved gold horns, tiny folded lilac bat wings on back. Short thick curved purple tail sweeps up at LEFT with a SINGLE yellow gold plush five point star attached on tip.
Four clearly DIFFERENT leg poses like a cat running, not walking:
TOP LEFT: FLYING, extended gallop, both forelegs REACH FAR FORWARD to the right below the chin, hind legs stretched BACK toward the left. All four feet OFF the ground. Long stride with air beneath belly.
TOP RIGHT: Landing front paws first. Both front paws reaching DOWN, legs straight nearly vertical below head, forequarters LOW. The rear is still UP with hind legs kicking back in the air.
BOTTOM LEFT: very ROUND and GATHERED, hunched back, chin tucked, both front paws pulled BACK and bent underneath chest, both rear feet swing dramatically FORWARD underneath belly to meet them. A compressed ball, legs tucked up.
BOTTOM RIGHT: springing UP, hind legs push DOWN and slightly back, front legs are bent and curled UP together at chest about to reach forward, nose a bit higher.
All legs are short fat plush covered in purple fur with lilac toe ends. Keep body, wing, tail and horn sizes consistent. Soft key light from top left. Make four clean fully separate full-body cutouts on a TRUE TRANSPARENT canvas. Two rows and two columns, generous blank margins, ALL horns, tails, stars and paws entirely inside the picture with wide clear gaps around them, no cropping. No labels, lines, motion trails, glow, shadows, ground, symbols, words, furniture or scenery. No outline or flat art.
```

## 18 原地扑星

依次输入头像和 01–12 的分层图，采用蓄力、上扑、收腿与笑着着地。扑到的星取自本图左上格的金色尾尖，作为独立图层套准爪垫。保留透明源图 [pounce.png](pounce.png)（SHA-256 `c79222336532699d5a50537f649afe3352f711464a9d97beef14793d4415979a`）。

```text
Use case: identity-preserve. A playful POUNCE, four different 3D animation key poses on one truly transparent 2 by 2 sheet. Image 1 is our approved character and exact fur materials and lighting, Image 2 contains our baby on all fours at top left and its expressive cute smiles. Use the same original fluffy baby moon dragon kitten. In ALL four cells baby faces to the RIGHT in a three-quarter view with both eyes visible. Keep head the same generous size, same camera angle, rich dark indigo violet silky fur with lit fine hairs, huge glossy amber eyes with whites and highlights, fluffy lavender cheeks with blush and lavender toes, two short curved golden horns, gold crescent opening RIGHT on forehead with three gold dots each side, tiny lavender bat wings, purple tail curling UP behind on the LEFT with ONE five-point plump gold plush star attached to the tip.
The baby is about to catch an INVISIBLE toy that is bouncing in front of it on screen RIGHT. We will add the toy in software. Do NOT draw the toy. Four VERY DIFFERENT frames, left to right:
TOP LEFT: low alert playful CAT CROUCH on the ground with rump up and chest low, front paws on floor, eyes focused DOWN RIGHT, closed smiling W mouth, preparing to spring.
TOP RIGHT: JUMP straight UP for the toy. Rising into the air, delighted open smile, both front paws reaching out diagonally UP to the RIGHT above shoulder height, one paw a little further than the other, both eyes looking at paw tips, hind legs kicking down, wings open.
BOTTOM LEFT: catches it in MID-AIR. Both forelegs now reaching out to the RIGHT and DOWN just below chin, both hind paws curled under body, eyes follow paws DOWN, tiny o mouth.
BOTTOM RIGHT: PLOP! lands on belly, front paws stretched out low to the RIGHT as if pinning a toy against the floor, cheeks low, eyes squeezed SHUT in happy laughter, little pink tongue peeking out. Big smile. Tail still curled UP at left.
No extra gold stars anywhere except attached to each tail, NO toys, no accessories, no glows, no effects, no background, no floor, no cast shadow, no grid, no text or numbers. Each complete fluffy figure has its own quadrant surrounded by generous EMPTY alpha padding on ALL sides. Four clean separate cutouts. No cropping or overlaps.
```

## 19 眨眼与竖耳抬眼

依次输入 16 和头像。提取左侧的眨眼、右侧的抬头和收爪，脚掌和尾巴沿用 16 的正坐。保留透明源图 [expressions.png](expressions.png)（SHA-256 `f1088ab22ed2d5ae623af8a5b9346cdf8ed61a64b30a94c002b457753ca090d8`）。

```text
Use case: identity-preserve. Make two matching animation in-betweens side by side of the TOP LEFT SEATED baby in reference 1. Image 2 is for the accurate luxurious violet plush look only. Reproduce the exact same centered level front pose from the top left of Image 1 in BOTH images. Only change the facial expression, ears and little forepaws. A wide horizontal two-column single-row animation cel sheet on a clear transparent background. Two separate full-body cutouts. Same precise size, same feet with pink pads, same lilac wings, curled purple tail at the bottom with a single five-pointed gold star at right. Deep dark indigo violet fluffy fur with individually lit silky hairs, pink blush, fluffy lilac cheek and belly fur, two stubby curved gold horns, gold crescent opening to the right with three little gold freckles each side.
LEFT BABY: a soft blink. Both eyes are CLOSED in placid gently curved relaxed arcs, little contented W smile. Forepaws tucked together exactly like top left of reference 1.
RIGHT BABY: at attention, suddenly notices us above. Open both large amber eyes WIDE with whites, glossy irises looking UP and a tiny little o mouth. Both ears perked straight UP and taller than before. Both front paws raised up halfway from belly to under chin but still tucked together. Head upright and level.
Both babies seated frontally with head perfectly straight, both facing directly at the viewer, nose on body centerline. Soft top left light. Give each cutout a very generous border of empty alpha all around, do not crop. No lying down views. No letters, outlines, floor, drop shadows, glows, background or grid. Actual transparent cutouts.
```

## 21–26 表演动作

六次独立的内置 `image_gen` 调用，均使用透明背景模式。每次依次引用 [16 正面姿势](front.png) 和 [原画头像](../starmoon/portrait.png)。保留全部原始分辨率和透明通道。每张图按左上、右上、左下、右下的顺序列出姿势。击掌和洗脸另取正面坐姿的脚垫和尾巴，短亮星在打包时单独合成。运行时无需生成服务。

每次的完整提示词由公共开头、对应动作段落、公共结尾顺序拼接。开头以一个空格连接动作段落，结尾另起一行。

公共开头

```text
Use case: identity-preserve. Draw FOUR new original keyframes as ONE transparent 2 by 2 sprite sheet of the exact baby moon dragon kitten. Use IMAGE 1 upper left as the identity and proportions anchor, IMAGE 2 to match plush material, facial detail and colors. Preserve the round baby anatomy with two huge rounded cat ears, dark violet silky plush, pale lilac cheeks and fluffy heart bib, a pair of inward curving soft golden horns, golden crescent with three tiny freckles on either side, large warm amber eyes when visible, tiny lavender bat wings, thick curled purple tail ending in ONE sewn golden star. Soft studio light high on the left. Peach-pink bean pads only on the soles of the four paws. Rich indigo shadows and fine individual fibers, readable facial features at icon scale.
```

公共结尾

```text
Layout is critical. FOUR full body drawings of the exact same character, one centered inside each equal square quadrant. Consistent head size and camera across all four keys. Leave clear transparent space around every silhouette, including tail, horns and all wing tips. A clear gap separates the two rows and two columns. Transparent RGBA background, zero alpha in the margins. No crop, no cast shadow, no floor, no text, no grid, no motion lines, no sparkles, no clouds, no detached stars or other props.
```

### 21 击掌

[highfive.png](highfive.png)（SHA-256 `0f78131b712a8033650a3e12486622053cb1e7b9f68463b0cb14a2c12f1b3d8c`）。抬爪、举至脸旁、亮爪邀请、击中闭眼笑。

```text
This action is offering the viewer a HIGH FIVE. Facing straight at the viewer, sitting in the exact upper left position of IMAGE 1, both large hind soles planted facing us throughout, star tail curled to screen RIGHT. Always use the SAME front paw on screen RIGHT to reach. Keep the OTHER front paw tucked over the heart. Focus on the progressively raised arm.
TOP LEFT: arm starting to lift outwards at chest level. Paw curls up revealing the little peach pads. A little expectant smile.
TOP RIGHT: smiling, extending the arm forward and UP by the right cheek, raised paw at mouth height with pink pad turning towards us.
BOTTOM LEFT: clearly offering a HIGH FIVE! Large foreshortened paw held high BESIDE the face to the right of the eye at eye level, flat sole facing the viewer with ONE large peach palm pad and THREE round toe beans in a row. Direct excited eye contact, inviting warm smile, one ear slightly perked. Keep BOTH eyes fully visible.
BOTTOM RIGHT: high five contact, same arm extended straight towards us with large palm still beside face and a little higher, delighted closed happy crescent eyes, wide open laughing mouth and pink tongue. Hind feet and tail remain exactly still.
```

### 22 洗脸

[wash.png](wash.png)（SHA-256 `bc167136e0a9425c5e15d5889d03bf4c32668d13c6bce25c0ff2c6b80b176ec5`）。舔爪、揉脸、双爪遮眼压耳、向两边抹开。

```text
The kitten is washing its own face with BOTH front paws. Same straight front camera and seated posture of IMAGE 1 upper left, hind feet with little peach toe beans planted, star tail tucked on the right. Keep both back feet and tail in the exact same place. Front paw backs are pale lilac matching the reference. Two front paws, two hind feet.
TOP LEFT: bringing both fluffy little front paws TOGETHER just underneath its nose, tiny pink tongue licking the fur of one paw, slightly sleepy half open eyes.
TOP RIGHT: both front paws rub the cheeks, one paw over each cheek just UNDER the eyes, eyes gently closed with relaxed curved dark eyelids, ears drooping out sideways.
BOTTOM LEFT: rubs HIGH with BOTH front paws, right and left paws actually covering its two closed EYES completely. Kneading the eyes in a peekaboo pose. Head ducks, with both soft ears pressed low almost horizontal. Tiny smile.
BOTTOM RIGHT: wipes outwards in a sweep to either side, paws have slid toward the bases of the two ears leaving eyes squeezed happily shut and little open grin fully visible. Ears springing back upright. Visible distinction in the arms between all four keys.
```

### 23 伸懒腰

[yawn.png](yawn.png)（SHA-256 `9e60cfd3b0144901944444a52436e6fff0d1ea7b3192295c0a4d505ddfcd8152`）。打盹、前伸、哈欠、收爪。

```text
A big cat YAWN and long play-bow stretch. Turn slightly three quarters towards screen RIGHT. Keep the huge sleepy kitten head the focus, body trailing behind toward screen left, star-tipped tail curling behind on screen LEFT. No hand pads on top of the paws. Four sequential poses of one action.
TOP LEFT: Sitting sleepy, half-lidded golden eyes, mouth slightly open in a little pink O, leaning forwards and planting both front paws on the floor.
TOP RIGHT: drops chest forward, lightly closed eyelids, mouth opening, both front paws sliding forward across floor, rump going UP.
BOTTOM LEFT: maximum unmistakable CAT STRETCH and huge yawn! Rear end up, star tail up and curled back. Low chest near the floor, BOTH forelegs stretched LONG diagonally forward along the floor towards the right, paws out in front of head. Eyes squeezed shut, round head tipped UP and mouth wide open in a large dark oval with soft pink tongue and two tiny baby fangs. Make tongue and yawn clearly readable at small size.
BOTTOM RIGHT: stretch unwinding, still bowed low over extended forepaws, chin pulled down, eyes closed peacefully with contented little smile, one paw drawn back under chest. Tail relaxing.
```

### 24 打滚

[roll.png](roll.png)（SHA-256 `9666743c28eecea3ffb387c9b1a262a339796d8763e551b12a4dc40f2f8a486c`）。左倾、侧卧、仰躺露肚、右倾。

```text
This kitten is rolling over on the floor ON ITS BACK in delight! A full tumbly sideways roll. Clearly show plush pale-lilac furry tummy and four short pudgy legs, with big pink paw beans on the soles. All four poses lying on the floor. Keep the camera still. Follow from one shoulder to the other.
TOP LEFT: falling onto its LEFT SIDE like a playful kitten, head tipped far towards screen LEFT, lying on its left shoulder, paws curled into its tummy, eyes bright, hind feet on right.
TOP RIGHT: lying lengthwise on the ground, head on screen left, belly tilting up towards us, paws waving in the air. Eyes closed in a happy squint, little smile, tail tip on right.
BOTTOM LEFT: sprawled fully upside down, lying ON ITS BACK, HEAD UPSIDE DOWN at the bottom looking out at us, pale fluffy belly fully up above head, ALL FOUR legs waving in the air showing the pads of four tiny feet, horns near the floor. Tail curling to the right side, delighted laughing face.
BOTTOM RIGHT: rolled onto OTHER SIDE, head resting on screen RIGHT, hind feet on screen LEFT, legs tucked up to chest. Face playful but now a slightly dizzy surprised look. Each image must be a different pose. Do not simply rotate or flip a seated kitten.
```

### 25 扇翅膀

[flutter.png](flutter.png)（SHA-256 `a0d1b9f1cc9424b0d150512205d431cb8f81093ee41fb17bfd243536714765bc`）。蹲伏、上举、展翼、下拍。

```text
The baby is learning to fly, using BOTH lavender bat wings, flapping just above the ground. STRAIGHT FRONT view as IMAGE 1 upper left. Same little tail curling round on screen RIGHT. Each wing joins the SHOULDER behind arm. Maintain dark violet plush leading edge and silky lavender scalloped membranes of the reference wings. Make the wings clearly visible on both sides of head and body. Different wing position on each frame!
TOP LEFT: low crouch on all fours about to take off, paws firmly on floor, wings cocked up by ears in a V, eager little smile.
TOP RIGHT: full strong upstroke, BOTH wings raised really HIGH in a steep V either side of the head with tips level with ear tips. Body upright, both hind legs dangling, both short front paws bent in front of heart, eyes wide open, little excited O mouth.
BOTTOM LEFT: flying proudly, front arms out, BOTH wings fully extended FAR OUT TO EACH SIDE as a horizontal line, big lavender membranes. Both hind paws tucked in showing little pads. Happy wide eyes and joyful open mouth.
BOTTOM RIGHT: full DOWNSTROKE, both wings boldly sweeping DOWN to either side toward feet. Upright hovering body, both forepaws lifted, both hind legs drawn up, happy closed crescent eyes and laughing mouth. Keep wings broad and visible away from body.
```

### 26 星星喷嚏

[sneeze.png](sneeze.png)（SHA-256 `a12f5937f14d2c0b28775dde4ea1210b7212526a74402dd1721d5b8540d14759`）。鼻痒、吸气、喷嚏、发愣。

```text
An expressive funny kitten SNEEZE, inhaling a huge breath then a sudden face scrunch and recovery. Sitting slightly three-quarters facing screen RIGHT. Keep both seated hind feet and star tail fixed on screen LEFT, free space in front of nose to screen right. NO effects, no stars in the air. Only the one star on the tail.
TOP LEFT: a tickle in the nose, looking slightly up, squint with one eye still partly open, nose wrinkled and one forepaw near nose.
TOP RIGHT: giant inhale, head tipped way BACK, muzzle and nose pointing up to the right, eyes squeezed shut, mouth in a big round O with little pink tongue, puffed chest, shoulders and paws lifted, ears back.
BOTTOM LEFT: ACHOO! A strong forward sneeze. Body folded hard forward and head thrust DOWN and forward to screen RIGHT, nose pointing diagonally down and mouth wide open, eyes tightly scrunched into angular closed eyelids, ears flying sideways, both little paws bracing against floor. The face and open mouth must be fully visible. No vapor or props.
BOTTOM RIGHT: pops back into a sitting position, both paws together at chest and ears upright, dazed wide round amber eyes with surprised tiny pupils and tiny round open mouth, staring forward in disbelief.
```

## 27 低位探爪

使用内置 `image_gen` 开启透明背景，参考 `e222d16` 的[头像](../starmoon/portrait.png)和[扑星图](pounce.png)。仓内保留已套准的 512 × 512 透明分层稿，按左上、右上、左下、右下排列。首次整理时清除 alpha 小于 16 的底噪，在预乘 alpha 下按覆盖面积缩小。日常重建仅用分层稿，由 [swat.mjs](../tools/swat.mjs) 合成。

[swat.png](swat.png) 先输入原画头像，再输入 18 的扑星图。四格分别是盯住下方、屈肘、向右下方探爪和收爪。原始输出 SHA-256 为 `8b40c598b54b18d991a9d03cc7fa63fa7404a3e6a909e7528b6e8e13957a43b0`。

```text
Use case: identity-preserve. Edit the pose sheet of our own PetVerse character into new animation key drawings, PNG with genuine transparent alpha. Input 1: reference for character identity, short dense fluffy indigo-violet fur with silky individual fiber highlights, bright natural soft lighting, color and proportions. Input 2: pose sheet to re-pose. Keep the exact same character model and beautiful soft 3D textile rendering, right-facing 3/4 side view, round tiny kitten with big cheeks, wide amber eyes with white sclera, bright white eye catchlights, tiny pink nose, W mouth, blush, two curved golden plush horns, gold crescent opening toward the RIGHT with three tiny gold dots on each side of forehead, lilac muzzle, bib and paws, coral pink paw beans on underside, two small pale lavender bat wings, one single curled thick purple tail LEFT behind it with ONE attached gold plush five point star AT its tip. No floating stars.
ONE 2x2 sheet with precisely FOUR whole cutouts, all facing RIGHT, same distance to camera. One full body centered in each of four equal quadrants, with a clear transparent margin around every sprite. Large lively face, readable silhouette when small. Keep body foreshortened and chubby, large head about 60% total width. Four limbs in total, two forepaws and two hind paws. Never cut off tips, never overlap the cells. NO letters, labels, lines, scene, floor, shadow, props, toys, mouse, pointer, wand, speed lines, glints, floating objects, or extra decorative marks. Subject only, no outlines.
Redraw ALL four poses as a NEW low sideways cat batting sequence, eye-line DOWN toward an invisible spot in the air by the lower RIGHT corner. Playful concentrated predatory kitten, plump rump on left stays planted, chest lowers and the SAME near forepaw flicks out, ONE paw only. Other forepaw planted directly under chest. Both ears perked. Do not jump. Tail hooks upward behind back. Emphasize the projecting paw with clearly readable negative space under it.
TOP LEFT: From sitting lean low toward screen right, body turned three quarters to right, head tracking something DOWN RIGHT, near paw bent up catlike ready to swat.
TOP RIGHT: Low hunting crouch, one long near arm thrust outward HORIZONTALLY well past the nose toward RIGHT with round open paw showing its pink pads in profile. Head stays back, watching paw. Other paw planted. Arm reaches FARTHER right than face.
BOTTOM LEFT: Same low kitten, completing a swift DOWNWARD bat just above the floor with one unusually long near arm extended diagonally far RIGHT and DOWN past the face, show the pink pads turned slightly down, nose following it, rump raised, playful. Keep the paw in the air.
BOTTOM RIGHT: Now rocking back to an almost sitting pose, body more frontal but still staring down to the right, single batting paw curled under its chin, tender delighted smile. Keep eyes open on all four.
```

## v0.4.1 正坐衔接

[八张过渡原画](transitions.png) 是 4 列 × 2 行的透明分格稿。第一行正坐到正趴，第二行正坐转向右侧站立，均按时间从左到右排列。工具离线读取这张 1024 × 512 源图，不依赖高分辨率中间稿。

31 和 32 各用内置 `image_gen` 编辑一次，均开启透明背景。第一张输入为 [16 正面图](front.png)，第二张将 `4a62ee7` 的起止逻辑格按原尺寸左右并排，第三张为[原画头像](../starmoon/portrait.png)。以下是两次共有的提示词开头。

```text
Use case: identity-preserve. Original PetVerse Starmoon animation production artwork. Edit the poses ONLY in image 1, the 2 by 2 plush sprite sheet. Image 2 shows the required START pose (left) and END pose (right), from our actual game. Image 3 is the master identity and lighting reference. Draw the FOUR missing IN-BETWEEN key poses in reading order, without repeating the start or end. ONE square true transparent RGBA sheet, exactly 2 x 2 isolated complete full-body cutouts of the SAME character. One centered per equal quadrant with empty transparent margins all around. Big clear silhouettes with no clipping or overlap. Locked camera, steady head size and soft bright lighting. Match the references EXACTLY: adorable plump kitten, short dense indigo violet fur and fine silky fibers, round puffy lilac muzzle, blush, little dark rose nose, tiny closed W smile. Luminous OPEN honey-amber eyes with white sclera, dark pupils, a single white highlight each. No blink, tongue or open mouth. Same large round ears with lilac centers, two short curved golden horns, little embroidered GOLD CRESCENT opening to screen RIGHT, three gold freckles either side on forehead. Two tiny lavender bat wings, lilac chest bib, two hind legs, two front legs with pale lilac tips. One fat plush purple curled tail with a single gold five point star attached to its TIP. No props, stray stars, lines, shadow, floor, border, effects or text. Genuine alpha with clean edges.
```

### 31 正坐到正趴

参考格 95、103。四格均入选。原始输出 SHA-256 为 `bddce66a38cb5bf87e7bf4c27f9fc987df84b78fa0866957eaacdd3a7bdbf7a8`。

```text
Redraw all four as ONE continuous motion of folding forward from sitting to lying down. Strictly symmetrical FRONT VIEW looking right at viewer on ALL FOUR. Keep tail curled on floor on screen RIGHT, the gold star always on the floor at same right edge. Head moves steadily lower. Keep wide round cheeks and ears perked up like input. Important: change the paws and bend elbows over the four drawings. Keep body weight and same head size!
TOP LEFT: Still mostly sitting tall, leaning a little forwards, both big round soles with peach-pink paw pads visible, but little arms reaching DOWN apart toward the ground between the hind feet. Chin has lowered a little.
TOP RIGHT: Halfway down, round rump still on ground. Both little front paws NOW just touched down, straight front arms supporting the chest high over paws. Hind legs roll out to sides, partial soles visible to sides behind the front feet. Head lower than first.
BOTTOM LEFT: Now low on all fours, back legs folding underneath and out of view, no pads showing anymore. Elbows bend halfway as front feet reach forward, a triangle of chest fur still showing below face, wings dropping to sides.
BOTTOM RIGHT: Belly almost on floor, both little front paws stretched forward, elbows deeply bent, chin now just hovering ABOVE both paws, tiny bit of bib between paws. Almost as low as END reference but still slightly raised.
```

### 32 正坐转向起身

参考格 95、0。保留右下的起身姿势，其余三格采用 33。原始输出 SHA-256 为 `991a601706a02efdfcd1018370104ec3826aef61c3168e0e67dada6370a0566d`。

```text
This sheet is ONE smooth sequence of turning from a frontal sit toward screen RIGHT and getting up on all fours. The head moves FIRST then the body follows and the rump rises. Gradually turn the head farther RIGHT each time. Open eyes remain clearly BOTH visible, even when foreshortened, iris looking slightly to screen right. Match END reference, NOT full side profile. Head stays large. ONLY THE FIRST of these frames shows the star on the RIGHT.
TOP LEFT: Almost FRONTAL SITTING with pink hind paw pads visible just like start. Front paws lower, beginning to reach down. Turn just the nose and gaze a little to the RIGHT, small 10 degree head turn only. Star at bottom right curling back behind hip.
TOP RIGHT: Still mostly frontal, head now 20 degrees to RIGHT and looking right. Dips forward to plant both little front paws on the floor, rear feet rolling down to tuck beside them. Tail swings directly BEHIND the rump, completely hidden by body and no star visible in this pose.
BOTTOM LEFT: Three-quarter turn 32 degrees to RIGHT. Weight forward on planted forepaws, haunches assume a mid-rise crouch, both back feet pressing into the ground on screen left. Tail starts emerging from behind body LOW to the LEFT, attached gold star low at left hip. Keep head lifted, both eyes looking right.
BOTTOM RIGHT: Nearly standing like END reference, facing RIGHT about 45 degrees, back slightly crouched, FOUR short legs with delicate lilac toes. Tail curling up over back at LEFT, star at the height of ear. Little wings folded swept back, large round head at RIGHT, chin tilted up slightly, far eye narrower, looking slightly up to right.
```

### 33 回卷的星尾

以 32 为唯一输入，使用内置 `image_gen` 开启透明背景重绘尾巴。选取左上、右上和左下，分别对应 211、212 和 213。原始输出 SHA-256 为 `db2ed650c19c66f0acf37d3c5419356a00d702db7fae71c458cfd2f5fdaa142c`。

```text
Use case: precise-object-edit. Edit this exact 2 by 2 cutout sheet of our own Starmoon character. Keep the four existing drawings and their scale, lighting, colors, camera, poses, exact heads and eyes, feet, crescent, horns, wings, dense plush indigo fur, all details EXACTLY IN PLACE. Keep a clean true transparent RGBA background and no shadows, props, text or lines. Do not move or crop any of the subjects. Change ONLY the curl and position of their plush purple star tails to smooth the turning motion.
TOP LEFT: Lift the tip from the floor so its attached gold star is higher, at the level of the top of the right foot. Curl the very end away from viewer and out to screen right, partly behind hip. Keep both feet and wings exactly in place.
TOP RIGHT: As it is now. Leave its entire tail hidden completely behind its body. No star here.
BOTTOM LEFT: This is the critical edit. Lift the star tip OFF THE GROUND. Curl the thick purple tail upward at screen LEFT behind the back, in a small upside-down U shape, a short hook with one attached golden plush star hanging at the height of the WING on the extreme left of frame. The star must be MUCH HIGHER up than in the input. It reaches LEFTWARDS, just outside the wing. Keep this cat in a LOW CROUCH just like it is.
BOTTOM RIGHT: Lower the existing tail arc a bit and curl to left so the single attached star is at the height of the bottom of the ear, level with the chin. Preserve the rest precisely.
Four separate complete sprites. Ensure clear transparent space around each sprite and extremities.
```

三张原始输出均为 1254 × 1254，分别滤去 alpha 小于 80、40、40 的底噪。用 [分层工具](../tools/layers.mjs) 在预乘 alpha 下按面积缩小，按脚底 y = 250 套准。坐趴分开调整颈肩和尾尖，保留双爪接触位置。转身时分开耳翼与尾巴，213 和 214 的尾尖分别比入选原画低 17 和 21 个格内像素。按两端紫绒毛校色后保存为直通 RGBA，金色部位保持原色。

## v0.10.0 乘窗、摇摆与学节奏

两张原画各为 1254 × 1254。初稿有半透明底雾，分别用初稿作唯一参考修订透明背景。仓库只收录修订稿。[合图工具](../tools/pack.mjs)按行从左至右选格，滤去 alpha 小于 32 的底噪，按预乘面积采样。下文的原画格序从 1 开始，动作格号从 0 开始。

### 34 [乘窗、接窗与摇摆](ride.png)

选第 1–5、6、8 格，依次占 215–221。底行从 y = 808 起切，避开月角。前两格的支撑爪对齐 x = 177，给后伸的星尾留边。下行先踮脚再回落，刹停时前爪压到 x = 157，接窗时抱星伏低。着地末行均为 y = 250。悬空时眉心对齐 (145, 57)，两端之间插入原有悬挂格 25，按 145 / 75 / 155 / 85 ms 回中。原画第 7、9 格不入图集。

初稿 SHA-256 为 `8407b783e2c2f841091149c36c3c631ec94d64ba959646f66be461a3a072aaf5`。

```text
References: starmoon/portrait.png, source/poses.png

Production transparent sprite animation sheet for PetVerse. Image 1 is the EXACT official original plush baby Starmoon chinchilla dragon. Image 2 provides its action model. Match the endearing, glossy-eyed studio photograph-like 3D soft fur, deep blueberry violet fluffy fur, lilac muzzle, plump belly and paws, huge violet round ears, tiny brown nose, two golden crescent horns AND a gold crescent on forehead flanked by golden freckles, amber eyes and peach blush, a pair of pale lilac bat wings, ONE long fluffy purple tail with a single gold five-pointed star physically attached at its tip. Small paws without fingers. Preserve EXACT anatomy, palette, size and scale, one soft creature per cell. No other characters. Crystal-clear silhouette at 96px. No rim outlines or stickers. No detached stars, symbols, music notes, lines, text, labels, floors, props, smoke, speed streaks, dividers, grid, backdrop, cast shadows or halos. Fully isolated transparent alpha PNG. No clipping. Create exactly NINE full-body renders in a STRICT 3 columns by 3 rows square sheet, invisible grid of equally-sized SQUARE cells. One full cutout centered on every cell, clear 8% completely transparent gutters at all four boundaries of EACH cell. Make all body parts stay well inside their own cell. Consistent camera, head size and proportions. Each is a distinct key gesture for 2D animation. Follow row order precisely.
Top row, full body on all fours, body and head facing to the RIGHT in 3/4 profile like top left model in image 2.
1. Accelerating to the right, planted paws wide, soft ears swept left, lifts one paw, eyes widen. Tail streams low behind to the left.
2. Same view and paw placement, more emphatic counterbalance against wind, body lowers, ears flattened back, wings stretch for balance, tail stretches horizontally to the left. Joyful eyes looking right.
3. Elevator descending, stands tall on tippy toes, forepaws braced, ears lifted, both wings perk up and tail floats upward. Mouth a small surprised O.
Middle row, same right facing 3/4 profile.
4. Sudden brake, both front legs stretched forward and planted, hindquarters rise slightly, ears forward, squinting, fluffy tail curves up and OVER the back from inertia.
5. Caught by a lower ledge. Deep impact crouch with paws firmly planted, wings spread, chin lowered, relieved closed-eye smile as it hugs its own tail star at its chest.
6. Suspended upright facing forward, soft forepaws in by chest, two hind feet swing together distinctly toward viewer LEFT with pink pads visible, counter-balancing tail star to RIGHT. No support, strings or hands.
Bottom row all suspended upright front facing, same head/shoulders as pose 6.
7. Central swing tucked knees and feet together under chin, delighted closed eyes and rosy cheeks, wings relaxed, tail sweeps under.
8. Legs now swing fully to viewer RIGHT, joyous, forepaws held up and tail star counterbalances far LEFT.
9. Swing settles, hind paws dangle vertically again, little smile, tail curling slightly.
Exact full anatomy. Keep at least 8% clear transparent padding to the edges in each of the nine squares.
```

透明修订稿 SHA-256 为 `27e5aedde7c4ff31959ef0322d60644496d5c7b5df1829a1ad290be1bc95cd4f`。

```text
Reference: star-ride.png

Use case: pure background removal / exact alpha matting of this original transparent sprite sheet. This is an image edit. The source has a contaminated semi-transparent cloudy off-white backdrop and a halo around the isolated plush sprites. Remove the backdrop and all halos/shadows ENTIRELY. Output a clean transparent RGBA game sprite PNG with absolute zero alpha in all unoccupied pixels including corners AND spaces between the figures. Cut tightly to plush fabric. Retain fine fur details right up to the cutout edge, keep the interiors opaque, with no glow, lighting haze, bloom or diffuse soft aura around the edges, no shadow underneath, no color bleed. No gridlines. Pixels outside the figures must be fully transparent. EXACTLY preserve the given character images, poses, expression, size and grid placement, count and 1:1 canvas. Do not invent any artwork or change their color or style. Preserve exactly 9 figures in a 3x3 centered grid including every paw, horn, wing, ear and yellow tail star. The 9 cutouts must all remain wholly inside their respective cells.
```

### 35 [两爪与星尾打拍](echo.png)

四格依次占 222–225。以两只后爪的中点 x = 126 和脚线 y = 250 对齐坐姿。回演每拍先用 85 ms 给出左爪、右爪或尾星的触地姿势，再用 75 ms 回到同一抬爪姿势。

初稿 SHA-256 为 `1ab6af078b47adb4a068102fa5f3b77ee11b3ef64d1df8181c3a47ec3e261ad9`。

```text
References: starmoon/portrait.png, source/edges.png

Production transparent sprite animation sheet for PetVerse. Image 1 is the EXACT official original plush baby Starmoon chinchilla dragon. Image 2 provides its action model. Match the endearing, glossy-eyed studio photograph-like 3D soft fur, deep blueberry violet fluffy fur, lilac muzzle, plump belly and paws, huge violet round ears, tiny brown nose, two golden crescent horns AND a gold crescent on forehead flanked by golden freckles, amber eyes and peach blush, a pair of pale lilac bat wings, ONE long fluffy purple tail with a single gold five-pointed star physically attached at its tip. Small paws without fingers. Preserve EXACT anatomy, palette, size and scale, one soft creature per cell. No other characters. Crystal-clear silhouette at 96px. No rim outlines or stickers. No detached stars, symbols, music notes, lines, text, labels, floors, props, smoke, speed streaks, dividers, grid, backdrop, cast shadows or halos. Fully isolated transparent alpha PNG. No clipping. Create exactly FOUR complete full-body renders evenly spaced 2 across, 2 down on a SQUARE sheet. Invisible grid with 4 identical square cells. Exactly one centered full character per cell, leave clear 8 percent empty transparent alpha margin around all 4 sides WITHIN each cell, especially between figures. Lock the front-facing camera, size, head position and foot baseline. 4 DIFFERENT animation poses of the same creature showing the precise contact moment of three distinct rhythmic taps plus one upbeat. Read in rows left to right.
The small plush dragon is seated upright front-on exactly as in the first portrait in all four cells, both hind feet with pink pads facing the camera and balanced slightly apart, tail visible curling around on viewer RIGHT. Its single golden 5-pointed star is the connected furry tail tip only, never detached. Forepaws are its two cute lavender mitten paws, clearly separated from its two pink-padded hind feet. No drum, no stage. It drums on the imaginary floor directly in front between its own hind paws.
TOP LEFT: beat one, leans forward to viewer LEFT, front paw on the viewer's LEFT clearly extended down to slap the floor near the left foot, other front paw raised by cheek. Eyes follow the slap, joyful.
TOP RIGHT: beat two, leans in the OPPOSITE direction toward viewer RIGHT. Front paw on viewer RIGHT touching the floor, viewer LEFT front paw raised to cheek. Tail same side as before, tip lifted. A happy open-mouth smile.
BOTTOM LEFT: finale, both forepaws lifted to its cheeks. The end of the fluffy tail has swung right to the front, its connected gold star tip presses softly onto the ground at the viewer's right next to its foot. Happy squinting eyes, a tiny wink.
BOTTOM RIGHT: recovery, eyes open. Both paws hover ready to tap in front of its chest, star on the tip of the tail springs up to the RIGHT just above foot level.
The same character every time with the same 2 wings, 2 forepaws and 2 hindpaw pads and one star tail. Make the different paw actions in the upper pair unmistakable at small scale. No excess limbs.
```

透明修订稿 SHA-256 为 `7e34d1a73f27aee727017a640c750456d3ad3668716d50cb9733b38e9255ce6f`。

```text
Reference: star-echo.png

Use case: pure background removal, precise alpha matting. The original plush sprite sheet has a translucent gray and purple mist and fringes between its four characters. Isolate exactly these same four sitting violet plushies by removing ALL background and haze, down to the fur. Real transparent PNG RGBA. All empty areas must be zero alpha. No glow, white fringe, shadow, haze, reflection, cast shadow, filled rectangles, gridlines, backdrop or floor. Precisely preserve the four distinct seated poses, left and right paw taps in top pair, the tail-tip star touching the ground in bottom left and raised at bottom right. Each with 2 hind paw pads and two forepaws. Keep character pixels fully opaque with sharp clean hair outlines, each entire cutout with transparent breathing room in its equal cell, exactly the same 2x2 layout, square canvas, articulation, color, fur texture and scale. No redesign.
```

## v0.11.0 扇翼上窗

### 36 [扬翼、下拍、收腿及收势](star-rise-alpha.png)

[取格表](../tools/pack.mjs)只读透明修订稿前两行。原画按 1 起，成品逻辑格按 0 起。第二、三行的分界取 y = 800，避免带入下一行的角尖。仰头看向窗沿后，226 扬翼拖尾，227 下拍，228 收腿时尾星才向上追。飞行的三拍各占 105、75、125 ms。低跳只取 226、228，落脚前由 229 伸爪减速。230 遇顶护角，231 滑翔落地承重，前爪底在 y = 250。原接窗另用 219、42、45。

初稿 `star-rise.png` 有半透明白雾，仅记录来源。初稿 SHA-256 为 `43c66ddb41c2bb2df4ca8a243bb54f8aac65f5495453d53df55b6875698dce75`。

```text
References: starmoon/portrait.png, source/poses.png

Production transparent sprite animation sheet for PetVerse. Image 1 is the EXACT official original plush baby Starmoon chinchilla dragon. Image 2 provides its action model. Match the endearing, glossy-eyed studio photograph-like 3D soft fur, deep blueberry violet fluffy fur, lilac muzzle, plump belly and paws, huge violet round ears, tiny brown nose, two golden crescent horns AND a gold crescent on forehead flanked by golden freckles, amber eyes and peach blush, a pair of pale lilac bat wings, ONE long fluffy purple tail with a single gold five-pointed star physically attached at its tip. Small paws without fingers. Preserve EXACT anatomy, palette, size and scale, one soft creature per cell. No other characters. Crystal-clear silhouette at 96px. No rim outlines or stickers. No detached stars, symbols, music notes, lines, text, labels, floors, props, smoke, speed streaks, dividers, grid, backdrop, cast shadows or halos. Fully isolated transparent alpha PNG. No clipping. Create exactly NINE full-body renders in a STRICT 3 columns by 3 rows square sheet, invisible grid of equally-sized SQUARE cells. One full cutout centered on every cell, clear 8% completely transparent gutters at all four boundaries of EACH cell. Make all body parts stay well inside their own cell. Consistent camera, head size and proportions. Each is a distinct key gesture for 2D animation. Follow row order precisely.
All nine are the same character. In every render the chinchilla faces viewer's RIGHT in an upward 3/4 action view as reference 2, tiny round hind feet, two front paws, exactly one tail curving behind and down toward the LEFT. Keep both ears and both wings visible, anatomically coherent and shorter than the body length. The first six frames show powered flight with vigorous wing beats, the final three show recoil and landing.
Top row: (1) Airborne, looking UP and RIGHT in delight, ears leaning back a little, front paws pulled in, wings at the TOP of their stroke, raised behind ears. Hind legs hang down and tail trails far below. (2) Strong downstroke both wings LOW, tips angled towards ground, chest lifts high, toes pointing down, ears tipped back, tail trailing. (3) Wings bent close up behind back recovering, hind legs tuck compactly, tail star catches up, head and nose pointing upwards, determined smile.
Middle row: (4) Gliding to a stop looking down and right, wings slightly lifted and spread wide like an air brake, front paws reaching down for landing, hind feet forward. (5) Almost bumped its head! Head tucked deep into shoulders, eyes scrunched shut, both ears folded low, both front paws on head protecting crescent horns, knees tucked, legs airborne. (6) Actual landing with BOTH front paws planted and compressed, belly low, hind legs just touching, wings half closing, ears settling softly, eyes open, tail star hovering behind.
Bottom row: (7) Deeply crouched on all four paws, shoulders down, wings half-open, about to pounce upwards, big eyes angled UP. (8) A powerful upward leap with hind toes trailing, wings spread horizontally, happily looking WAY UP, fluffy star-tail streaming out low behind. (9) Tucked limbs and outstretched forepaws reaching up toward the sky, tiny closed wings, eyes bright, tail catching up behind. Each body, horn, paw, wing, tail and attached star must be completely visible. Clear empty margins throughout.
```

透明修订稿 SHA-256 为 `c72df1224d257f766a64c248195bb78f153ee3e7fb2eaac4a2ea2e3a6ede491b`。

```text
References: star-rise.png

Use case: pure background removal / exact alpha matting of this original transparent sprite sheet. This is an image edit. The source has a contaminated semi-transparent cloudy off-white backdrop and a halo around the isolated plush sprites. Remove the backdrop and all halos/shadows ENTIRELY. Output a clean transparent RGBA game sprite PNG with absolute zero alpha in all unoccupied pixels including corners AND spaces between the figures. Cut tightly to plush fabric. Retain fine fur details right up to the cutout edge, keep the interiors opaque, with no glow, lighting haze, bloom or diffuse soft aura around the edges, no shadow underneath, no color bleed. No gridlines. Pixels outside the figures must be fully transparent. EXACTLY preserve the given character images, poses, expression, size and grid placement, count and 1:1 canvas. Do not invent any artwork or change their color or style. Preserve exactly 9 figures in a 3x3 centered grid including every paw, horn, wing, ear and yellow tail star. The 9 cutouts must all remain wholly inside their respective cells.
Keep the star at the tip of the tail physically attached. Do NOT cut off the horns, the tail, or the wing tips. No shadows anywhere.
```

## v0.12.0 窗沿与桌角

本次只收录以下三张 1254 × 1254 的透明原稿和对应提示。[取格表](../tools/ledge.mjs)逐张按行读完九格。原画从 1 数，逻辑格从 0 数。使用[离线采样器](../tools/cels.mjs)按各格锚点等比缩放，保留原画朝向。着地时以最下方 alpha ≥ 128 的像素对齐 y = 250。

### 37 [合翅、探头、平衡和小窝](star-hide-clear.png)

初稿 `star-hide.png` 格间有半透明底，仅作为清底修订的参考。入库和编译只用这张透明修订稿。第 1–3 张为 232–234，双翅从嘴边抬到眼前。第 4 张为 235，探出一只眼后接 232 收翅。第 5、6 张为 236、237，脚尖位置固定，向两边倾身。第 7–9 张为 238–240，从伏低到用双翅裹紧身体，尾星收至身前。

原画 SHA-256 为 `b626fa5198c158a4be590a44db26f941debe9cbb24817a1de2601f63a20f7e7a`。

```text
Ref: star-hide.png

Edit the attached one original art sheet into a lossless professional transparent RGBA game sprite sheet. KEEP ALL NINE EXACT POSES, style, colors, props, facial expressions and gestures in exactly their order, full unclipped features. The background must be 100% fully transparent PNG throughout (pure zero alpha) like individual cut-out stickers, clean alpha around the fur with no halos. No shadow, gradient, mist, glow, backdrop, or new objects. Each pose is a separate complete character, keep proportions. Precisely regular 3 by 3 arrangement with SQUARE invisible equally sized tiles. Scale each isolated drawing down a bit as needed so that it is horizontally AND vertically centered in its tile WITH generous COMPLETELY CLEAR transparent borders on all four sides of every tile. Clear gaps between adjacent drawings. Do NOT draw tile lines. No text. Do not change the character or redesign any poses. Same bright fur texture and eye details as the original. Square image.
```

### 38 [尾星垂钓和枕尾午睡](star-fishing.png)

以[头像](../starmoon/portrait.png)和[体态原画](poses.png)为参考。沿 x = 416、819 和 y = 404、813 的透明间隙切开，避开右侧的耳朵及下行的角尖。第 1–6 张为 241–246，举起金色尾星，放下、钓到青色小星、提到脸旁，小星最后落在两角间。第 7–9 张为 247–249，打哈欠后靠在尾巴上睡着。

原画 SHA-256 为 `41fe27fd68cb8401fd6fbaa867d80a8a7bec32831f0fe359e867d584984f8a6f`。

```text
References: starmoon/portrait.png, source/poses.png

Production transparent sprite animation sheet for PetVerse. Image 1 is the EXACT official original plush baby Starmoon chinchilla dragon. Image 2 provides its action model. Match the endearing, glossy-eyed studio photograph-like 3D soft fur, deep blueberry violet fluffy fur, lilac muzzle, plump belly and paws, huge violet round ears, tiny brown nose, two golden crescent horns AND a gold crescent on forehead flanked by golden freckles, amber eyes and peach blush, a pair of pale lilac bat wings, ONE long fluffy purple tail with a single gold five-pointed star physically attached at its tip. Small paws without fingers. Preserve EXACT anatomy, palette, size and scale, one soft creature per cell. No other characters. Crystal-clear silhouette at 96px. No rim outlines or stickers. No stray sparkles, symbols, music notes, lines, text, labels, floors, props, smoke, speed streaks, dividers, grid, backdrop, cast shadows or halos. Fully isolated transparent alpha PNG. No clipping. Create exactly NINE full-body renders in a STRICT 3 columns by 3 rows square sheet, invisible grid of equally-sized SQUARE cells. One full cutout centered on every cell, clear 8% completely transparent gutters at all four boundaries of EACH cell. Make all body parts stay well inside their own cell. Consistent camera, head size and proportions. Each is a distinct key gesture for 2D animation. Follow row order precisely.
New sprites for a tiny plush creature amusing itself on an invisible windowsill. All bodies are seated with consistent base, around 80% cell height, front 3/4 looking toward the viewer's right. The top two rows tell one very clear six-pose story. Its ONE thick tail wraps forward from behind, tips in a big golden star, and acts as an imaginary fishing line. A newly caught SECOND tiny star is icy turquoise and luminous, visibly distinct and touching the fur at every instant. NO rod, no water, no surrounding glow, no furniture.
Top row in reading order. Left: seated upright, raises its curling purple star tail on the viewer's right, eyes on the golden tip. Middle: leans forward, clutches the tail like a fishing pole, lowers golden star tip beside its feet. Right: leans back startled, tail taut, one tiny TURQUOISE beveled diamond star snagged on the golden tip like a fish.
Middle row. Left: pulls up, little feet in front, looks up, tail holds the new turquoise star near its cheek. Middle: its regular golden tail star now beside its feet. Tiny TURQUOISE star lands directly between its two horns like a little hat, eyes look WAY up, O mouth. Right: delighted wide open smile, paws against cheeks, tiny turquoise star rests on the forehead between the horns, tail curled behind.
Bottom row: separate dozing animation. NO turquoise star. Left: yawns adorably with paws on chin, long tail curled as a pillow across lap. Middle: sleepy, cheek rests on curled fluffy tail like a pillow, big golden tail-tip on right, eyes shut, both wings visible. Right: deeply asleep, crouched a bit lower with a tiny smile, cheeks squash deep into own curled tail. Hands and feet and wings correct, full poses, very clear separation.
```

### 39 [抬爪指向和跨窗短跳](star-bridge.png)

参考[头像](../starmoon/portrait.png)和[体态原画](poses.png)。九格统一按 16/25 缩放。第 1、2 张为 250、251，转头看向落点后举爪。第 3、4 张为 252、253，前倾后蹲低蓄力。第 5–7 张为 254–256，伸身腾空，急落前向前送脚。第 8、9 张为 257、258，四爪落地后举爪坐起。

原画 SHA-256 为 `3adcf84d877b394fb1e98923da04b7aff0513d21cb2e0bce878c9fa84074e82f`。

```text
References: starmoon/portrait.png, source/poses.png

Production transparent sprite animation sheet for PetVerse. Image 1 is the EXACT official original plush baby Starmoon chinchilla dragon. Image 2 provides its action model. Match the endearing, glossy-eyed studio photograph-like 3D soft fur, deep blueberry violet fluffy fur, lilac muzzle, plump belly and paws, huge violet round ears, tiny brown nose, two golden crescent horns AND a gold crescent on forehead flanked by golden freckles, amber eyes and peach blush, a pair of pale lilac bat wings, ONE long fluffy purple tail with a single gold five-pointed star physically attached at its tip. Small paws without fingers. Preserve EXACT anatomy, palette, size and scale, one soft creature per cell. No other characters. Crystal-clear silhouette at 96px. No rim outlines or stickers. No detached stars, symbols, music notes, lines, text, labels, floors, props, smoke, speed streaks, dividers, grid, backdrop, cast shadows or halos. Fully isolated transparent alpha PNG. No clipping. Create exactly NINE full-body renders in a STRICT 3 columns by 3 rows square sheet, invisible grid of equally-sized SQUARE cells. One full cutout centered on every cell, clear 8% completely transparent gutters at all four boundaries of EACH cell. Make all body parts stay well inside their own cell. Consistent camera, head size and proportions. Each is a distinct key gesture for 2D animation. Follow row order precisely.
All nine show the same plush Starmoon in strict, clearly readable three-quarter side profile facing viewer's RIGHT. Begin with pointing, then a short joyous unassisted leap toward that direction. The tail trails to the left always, wings neatly furled during jump, not flying. Visually distinct silhouettes, one creature inside each cell. No second tail. Clean full-body edges.
Top row: (1) standing on hind paws, curious eyes on right, ears perk. (2) gestures with one forepaw extended, indicating a destination on our RIGHT, mouth open. (3) measures a hop, leans far right, tail lifts left, hind legs bend, ears tilting back.
Middle row: (4) deep squat a split second before springing, forepaws tucked, big smile, folded wings. (5) dynamic spring toward upper right, nose leading and feet trailing on lower left. (6) joyful ballistic arc at the peak, body elongated across, reaching paws in front, big eyes and a big smile, little feet tucked.
Bottom row: (7) descending still looking right, extends both feet forward and down, tail tip trails above on the left. (8) squashed low on all fours on landing, eyes squeezed closed, plump cheeks, ears folded low, tail arcs up left. (9) bounces back up, sits proudly with both forepaws high, eyes closed laughing. Grounded poses rest on invisible ground. Aim for natural anatomical spring, no duplicated features.
```

## v0.13.0 接羽毛与捂眼

### 40 [合爪接羽毛和捂眼](star-feather.png)

以星月的形象和动作原画为参考，用内置 `image_gen` 生成一张 1254 × 1254 的透明画纸。沿 x、y 各 627 分成四格。[取格表](../tools/pack.mjs)选左上和左下，羽毛已经落在合拢的双爪上，捂脸时两只眼睛都被遮住。两格按 3/7 等比采样，脚底对齐 y = 250，保留尾星和两侧翼尖。

第 1、3 张对应逻辑格 259、260，实格 253、254。接羽毛前用 113 抬头，捂眼前后用 150、152 把爪子举到脸边再放开。减弱动效分别停在两张新画上。两段重逢从旧画中选格，慢眨眼后伸展，或先举爪再扇翅。

原画 SHA-256 为 `90f8777bf9781d73221feca5b6840decca7aab4f42222aa5f28342285ca53c9d`。

```text
Production transparent sprite animation sheet for PetVerse. Image 1 is the EXACT official original plush baby Starmoon chinchilla dragon. Image 2 provides its action model. Match the endearing, glossy-eyed studio photograph-like 3D soft fur, deep blueberry violet fluffy fur, lilac muzzle, plump belly and paws, huge violet round ears, tiny brown nose, two golden crescent horns AND a gold crescent on forehead flanked by golden freckles, amber eyes and peach blush, a pair of pale lilac bat wings, ONE long fluffy purple tail with a single gold five-pointed star physically attached at its tip. Small paws without fingers. Preserve EXACT anatomy, palette, size and scale, one soft creature per cell. No other characters. Crystal-clear silhouette at 96px. No rim outlines or stickers. Create just FOUR full-body renderings of this same original PetVerse character on a square canvas in a rigid 2×2 sheet. Transparent PNG, clean ALPHA, no backdrop, no floor, no ground plane, no outlines, no border, no grid lines, no shadows, no watermark. Exactly 2 columns and 2 rows. One complete Starmoon sitting with feet pointing toward the viewer like reference 2 at the center of each equal-sized square. No part may cross a cell edge. Leave uninterrupted full transparency on all edges, pad 8% of each square on all sides. Round, plump body, soft paw pads, crisp details, consistent studio lighting.
The first row shows two variants of CATCHING ONE LITTLE FEATHER. Top left: sitting front-on looking down very tenderly at ONE petite pale lilac feather with a bright white shaft resting across TWO joined front paws held high in front of its chest; shoulders relaxed, both amber eyes wide. Its wings are open. Top right: same seat, tilts up with an ecstatic little open mouth and both paws together slightly raised releasing a single lilac-white feather that hovers just above its paws. No flying body, no extra feathers or accessories. Emphasise the little feather so it is visible even when small.
Second row shows two variants of bashful HIDE with NO FEATHER, only the two plump purple fluffy front paws. Bottom left: use both paws to cover its eyes, head tilted down, rosy cheeks and a tiny happy mouth peeking out, wings open behind, back feet on ground facing viewer. Bottom right: one paw still covering one eye, peeks through over the other raised paw, shy wink, very rosy cheeks. No fingers or human hands. ONE star tail per character plainly visible, each a golden five-point star at end of a purple tail. No extra stars, effects, text, numbers or particles. Preserve the luminous tiny central crescent and gold horn pair.
```

## v0.14.0 吹泡泡

### 41 [星尾托泡](star-bubble.png)

以星月原有造型表为参考，用内置 `image_gen` 生成一张 1254 × 1254 的透明 PNG。原画整张保留。离线编译时由[取格表](../tools/pack.mjs)按 1/5 等比采样，源点 (634, 1188) 对齐格内 (118, 251)。[采样器](../tools/cels.mjs)滤去 alpha 小于 32 的散点，让脚底落在 y = 250，留足尾星和泡泡右侧的透明间距。

送风先停在新逻辑格 261（实格 255），星尾托住蓝泡。再用 60、59 伸爪拨亮尾星，224 捧脸笑，95 坐好。等不到风时用 204、203、195、95 重新编排一个短反应，先愣住，接着缩头，再眨眼揉鼻。减弱动效只显示 261 或 195。

原画 SHA-256 为 `f86cc8ca2e40ea53bbb20ddeee0e1ddb59818800adcbe923849746e5e201bdd1`。

```text
A professional production transparent sprite for our original PetVerse Starmoon. Use the supplied reference model sheet to draw ONE new full-body seated pose, ONE single subject, square composition. Keep this exact baby chinchilla dragon's proportions, rich dark violet plush fur, pale lilac cheeks and belly, perfectly round purple mouse ears, a pair of small swept gold horns, a gold crescent moon and 3 tiny gold freckles on each side of the moon, peach cheeks, gleaming amber eyes, small brown nose, two lavender bat wings, pale foot tufts with peach paw pads shown. There is just ONE fluffy purple tail with a single golden five pointed soft star attached at the tip, like the top-left pose. No cyan stars. High-end 3D plush studio render.
Make a legible NEW playful moment. Sitting at the same angle as top left in the reference looking gently to the RIGHT, eyes bright and laughing, little paws tucked in anticipation, a curved-up tail on the RIGHT with the gold star at its tip, tucked close and lower than the eye line like an open palm. The top of this star balances ONE iridescent blue soap bubble almost as big as his ear. Round bubble, aqua blue with a pink and pale gold arc in a strong glossy cyan rim, two luminous WHITE highlights, blue translucent interior, vivid enough for recognition when small. The star and soap bubble are both clearly readable beside the face. Keep the whole tail, tiny wings, both horns, ears and bubble well inside the square with 6% padding. One clean silhouette. No environment, no scenery, no surface, no floor or drop shadows, no glow, no floating dots or stars, no grid lines, no lettering. Return a true RGBA PNG with full transparent alpha background all around the plush dragon, no white, grey or checkerboard background.
```
