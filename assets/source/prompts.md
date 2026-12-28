# 星月幼年动作的生成记录

使用内置 `image_gen`，所有调用均开启 `transparent_background`。以下按依赖顺序标明参考图，编号指本页的生成结果。提示词用于记录制作过程。离线重建使用 [01–12 整理后的分层源图](poses.png)、[13 贴边姿势](edges.png)、[15 地面姿势](ground.png)、16–19 与 21–26 的十张透明源图，27–30 的四张分层稿和 31–33 整理的过渡原画。角色素材与衍生创作的授权范围见[项目许可](../../LICENSE)。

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

## v0.4.0 逗猫棒

内置 `image_gen` 开启透明背景，引用 `e222d16` 的 [头像](../starmoon/portrait.png)、[正面图](front.png) 和 [扑星图](pounce.png)。以下为四次独立调用的完整提示词，姿势按左上、右上、左下、右下排列。原始输出摘要用于溯源。

仓内保留合成所需的四张 512 × 512 透明分层稿，共 16 个 256 × 256 姿势。首次整理时，[原画整理脚本](../tools/prepare-chase.mjs) 在预乘 alpha 下按覆盖面积缩小，清除 alpha 小于 16 的底噪。`brace.png` 另有半透明底雾，阈值为 100。高分辨率中间图不参与日常重建。需要重新整理原画时，以对应的文件名放入原画目录，运行 `node assets/tools/prepare-chase.mjs 原画目录 输出目录`。分层稿的像素位置已套准，姿势和节奏由 [chase.mjs](../tools/chase.mjs) 控制。

### 27 低位探爪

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

### 28 正坐衔接

[turn.png](turn.png) 先输入 16 的正面图，再输入原画头像。抬眼转头、前倾、落下屈膝和坐回去。原始输出 SHA-256 为 `3a0869ee8d8560d2ccaf5f326a34adb35e82aace350792c1cd4ae1aea1d015f5`。

```text
Use case: identity-preserve. Edit our original four-pose square sheet into four NEW kitten poses with true transparent alpha. Image 1 is the EDIT TARGET. Keep the exact size, eyes, materials, model, lights and full body of the UPPER LEFT kitten. Image 2 is our identity reference. Make a 2 by 2 animation sheet in exactly this plush 3D style, deep indigo-violet fluffy short silky fur, lilac chest, soft furry cheeks tinged pink. Bright honey-amber irises with white sclera and catchlights, tiny pink nose and tiny W mouth, two short curved gold horns, golden crescent moon opening RIGHT with three dots either side on forehead, tiny lavender bat wings, thick curling purple tail with one attached gold star at its end. PAWS anatomically a kitten, two front and two back, lilac tips, coral paw pads. Head is large and round.
Show a brief turn from sitting to a kitten pounce and landing back into a sit. Keep torso mostly facing viewer, nose and BOTH EYES directed clearly to screen RIGHT but NOT full profile. Keep face CENTERED over hips, steady size across poses. NO jumping, all on the ground. Four new poses:
TOP LEFT: upper left seated pose of input 1, with BOTH FEET still planted facing forward with the big pads out exactly like that drawing, tail curled on right, but now kitten turns ONLY its head a little toward screen RIGHT and pricks ears, both big eyes looking eagerly HIGH to the RIGHT, front paws just lifting toward chin.
TOP RIGHT: still facing mostly front, but now coiling about to pounce, body turned a little to the RIGHT, crouching on BOTH front paws, body lifting behind to left, tail curving up on LEFT, nose high and looking UP and to RIGHT, chin lifted; like a cat just spotting a toy above it.
BOTTOM LEFT: almost FRONTAL landing crouched on two forepaws, ears splayed and head LOW to absorb impact, butt low, eyes happily squint CLOSED and mouth tiny smile. Thick tail swooping behind on left.
BOTTOM RIGHT: sitting back onto bottom on hind legs like top left with hind paws returning to position, tail back on right, looking to right, chin just above chest, front paws still hanging DOWN from the shoulders, returning to front sit with both eyes open again.
One single cutout per invisible quadrant with GENEROUS clear margins on all sides. Entire body and no cropped tips, NO overlap. Genuine transparent background with zero alpha outside fur. NO lettering, floor, glows, shadows, grid, effects, backdrop, toys, extras or unattached stars.
```

### 29 蓄力与蹬地

[brace.png](brace.png) 先输入原画头像，再输入 18 的扑星图。屈腿起身、伏低翘臀、两脚蹬直和屈膝收爪。原始输出 SHA-256 为 `56153db12a2cb6f9a24f778fde6a5453fd00347e2013a932d54729cf0f4acb25`。

```text
Use case: identity-preserve. Edit the pose sheet of our project PetVerse into a new kitten animation key sheet. True transparent PNG alpha. Image 1 is our character identity reference, image 2 is the sprite sheet to re-pose. Match the exact same character model, soft white studio lighting, cheerful amber eyes, beautiful 3D textile rendering and short dense fluffy indigo-violet fur with silky individual fiber highlights. Three quarter side view, always face RIGHT. Plump kitten with one large round head, golden crescent moon opening RIGHT with three gold dots on each side on the forehead, two curved golden plush horns, two ears with light lilac inside, expressive honey irises, white sclera and white eye catchlights, tiny pink nose, W mouth, blush, pale lilac muzzle, bib, toes and tiny bat wings. Cute pink paw pads. One thick velvety purple curled tail behind on LEFT with a single attached gold plush five point star at its tip. Two forepaws, two hind paws, anatomically clear and separate.
Precisely FOUR separate full-body cutouts on ONE square 2x2 transparent sheet, one centered in each equal quadrant. Maintain same camera and same character in all. Head about 55–60% total width. Clean negative space and transparent gutters on ALL sides, especially around the tips. No cropped parts, no central overlap. NO text, lines, grid, decorations, glows, motion lines, terrain, shadows, loose or extra stars, mouse, pointer, wand or toys.
Redraw ALL FOUR poses as new animation keys. This is a kitten preparing for a pounce on an invisible spot at the UPPER RIGHT, excited, determined, all four poses grounded. Signal direction with eye gaze. Strong silhouettes, anatomically believable on haunches. Never put any extra star on the ground.
TOP LEFT: going from sitting upright to rocking forward onto haunches and looking up, turned just a little toward screen RIGHT, both paws poised, weight low, heels planted. See both eyes, ears perked.
TOP RIGHT: very feline 'play bow' pose, head and chest crouched LOW on the right almost at floor, both front paws braced, hind toes grounded, butt UP on left with a lifted curling tail. Eyes looking UP RIGHT from the deep crouch.
BOTTOM LEFT: sudden spring upright off the same spot on powerful planted hind legs, front paws LIFTED from ground and bent poised high at chest, nose and both eyes pointing UP and RIGHT, starting to extend back, tail arcing out toward the left.
BOTTOM RIGHT: squishy landing, kitten turning back toward sitting frontally, almost front on but leaning a bit to RIGHT. Rounded haunches folded beside belly, both front paws on the ground, chin close to paws, ears tipped to the sides, BOTH EYES squint closed with a sweet happy expression, little pink tongue.
```

### 30 空中扑抓

[jump.png](jump.png) 先输入原画头像，再输入 18 的扑星图。后腿伸展、双爪捞合、双臂张开和扑空后蜷腿。原始输出 SHA-256 为 `ddce7c65b5bda83157975174df6283fbc4acdfcdcc48d012f18636f7541e8aca`。

```text
Use case: identity-preserve. Edit the pose sheet of our project PetVerse into a new kitten animation key sheet. True transparent PNG alpha. Image 1 is our character identity reference, image 2 is the sprite sheet to re-pose. Match the exact same character model, soft white studio lighting, cheerful amber eyes, beautiful 3D textile rendering and short dense fluffy indigo-violet fur with silky individual fiber highlights. Three quarter side view, always face RIGHT. Plump kitten with one large round head, golden crescent moon opening RIGHT with three gold dots on each side on the forehead, two curved golden plush horns, two ears with light lilac inside, expressive honey irises, white sclera and white eye catchlights, tiny pink nose, W mouth, blush, pale lilac muzzle, bib, toes and tiny bat wings. Cute pink paw pads. One thick velvety purple curled tail behind on LEFT with a single attached gold plush five point star at its tip. Two forepaws, two hind paws, anatomically clear and separate.
Precisely FOUR separate full-body cutouts on ONE square 2x2 transparent sheet, one centered in each equal quadrant. Maintain same camera and same character in all. Head about 55–60% total width. Clean negative space and transparent gutters on ALL sides, especially around the tips. No cropped parts, no central overlap. NO text, lines, grid, decorations, glows, motion lines, terrain, shadows, loose or extra stars, mouse, pointer, wand or toys.
Redraw all four poses. Four distinct AIRBORNE keys for a playful kitten leaping UP and RIGHT and just missing something high up, OFF CANVAS. Catlike and clear silhouette. Entire body stretches along a strong steep diagonal, from hind toes LOWER LEFT to paws UPPER RIGHT. Both eyes follow the same invisible target HIGH to the RIGHT.
TOP LEFT: launching, pushing off with both hind toes but already just airborne. Back rising very steeply, forepaws bent like a kitten pulled in just under chin, gaze high right, tail lifted.
TOP RIGHT: stretchy rising pounce, hind legs extended to lower LEFT, both forearms raised and REACHING to the upper RIGHT, forepaws clearly ahead of nose. Pink pads readable.
BOTTOM LEFT: dramatic apex! Both front arms stretching out as far as possible diagonally UP and RIGHT, WIDE APART with open pink pads showing, paws as high as eyes or even higher, body an agile diagonal. Face upturned with enthusiastic focus, little open mouth. Rear feet beginning to curl in. This is the most important pose.
BOTTOM RIGHT: misses the invisible target, both front paws clap TOGETHER and curl inward past the right cheek as if clutching air. Feet tucked forward, big round surprised eyes peeking over touching forepaws, little open O mouth.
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

以 32 为唯一输入，使用内置 `image_gen` 开启透明背景重绘尾巴。选取左上、右上和左下，分别对应 227、228 和 229。原始输出 SHA-256 为 `db2ed650c19c66f0acf37d3c5419356a00d702db7fae71c458cfd2f5fdaa142c`。

```text
Use case: precise-object-edit. Edit this exact 2 by 2 cutout sheet of our own Starmoon character. Keep the four existing drawings and their scale, lighting, colors, camera, poses, exact heads and eyes, feet, crescent, horns, wings, dense plush indigo fur, all details EXACTLY IN PLACE. Keep a clean true transparent RGBA background and no shadows, props, text or lines. Do not move or crop any of the subjects. Change ONLY the curl and position of their plush purple star tails to smooth the turning motion.
TOP LEFT: Lift the tip from the floor so its attached gold star is higher, at the level of the top of the right foot. Curl the very end away from viewer and out to screen right, partly behind hip. Keep both feet and wings exactly in place.
TOP RIGHT: As it is now. Leave its entire tail hidden completely behind its body. No star here.
BOTTOM LEFT: This is the critical edit. Lift the star tip OFF THE GROUND. Curl the thick purple tail upward at screen LEFT behind the back, in a small upside-down U shape, a short hook with one attached golden plush star hanging at the height of the WING on the extreme left of frame. The star must be MUCH HIGHER up than in the input. It reaches LEFTWARDS, just outside the wing. Keep this cat in a LOW CROUCH just like it is.
BOTTOM RIGHT: Lower the existing tail arc a bit and curl to left so the single attached star is at the height of the bottom of the ear, level with the chin. Preserve the rest precisely.
Four separate complete sprites. Ensure clear transparent space around each sprite and extremities.
```

三张原始输出均为 1254 × 1254，分别滤去 alpha 小于 80、40、40 的底噪。用 [分层工具](../tools/layers.mjs) 在预乘 alpha 下按面积缩小，按脚底 y = 250 套准。坐趴分开调整颈肩和尾尖，保留双爪接触位置。转身时分开耳翼与尾巴，229 和 230 的尾尖分别比入选原画低 17 和 21 个格内像素。按两端紫绒毛校色后保存为直通 RGBA，金色部位保持原色。

## v0.5.0 逗玩过渡

[hunt.png](hunt.png) 有两行，分别是 231–234 和 235–238。使用内置 `image_gen`，开启透明背景。每次输入一张从本项目 `abd08f5` 图集按逻辑格裁出的三列两行参考拼图，以及原有的 `portrait.png`。两张输出均为 1254 × 1254，按左上、右上、左下、右下取四个独立姿势。

### 34 蹲伏摆尾

参考格按行是 95、135、136、137、138、139。原始输出 SHA-256 为 `9e32a50433b81fb0c3076e64643967b80dc52ac65c7dae657256e643c01213b5`。

```text
Use case: illustration-story. Create a production TRANSPARENT 2x2 sprite sheet of FOUR DISTINCT new inbetween key drawings of the one reference creature Starmoon. Image 1 is the on-model reference sheet: start near its top middle, progress towards the bottom left hunting crouch. Image 2 is the original portrait, reference only for exact material, markings and face. Preserve this exact childlike plush purple cat-dragon design and highly crisp fluffy 3D rendering, lighting, and proportions. NO text or backgrounds.
Four even quadrants in a SQUARE PNG, one large individual fully visible character per quadrant, ALL facing screen RIGHT in 3/4 view, the two amber eyes always visible, all looking keenly to the RIGHT and slightly upward as if tracking a toy. Design an expressive GAME ANIMATION of a kitten stalking and doing the pre-pounce rump wiggle. Each drawing MUST advance a DIFFERENT body, paw and tail pose. Read left to right, top to bottom.
TOP LEFT: just shifted forward off its haunches, body still near frontal with head turned 30 degrees to viewer's right, ears pricked, eyes bright, one front paw hovering, other front paw down, rear feet planting. Its thick curled tail just flipping up from behind to the viewer LEFT at shoulder height.
TOP RIGHT: turns to right three-quarter, settles onto ALL FOURS, front paws spread and planted, one reaches a small step farther. Shoulders lower, rear lifts a little. Thick curved tail rises behind on the LEFT, gold star tip curls inward near its ear.
BOTTOM LEFT: deep playful cat bow, elbows bent, head drops close to floor, chest low, front paws reach right staggered, haunches raised high and swung toward viewer, rear legs bent to spring, huge S-curved tail loops UP tall, gold star tip swings towards the far top LEFT.
BOTTOM RIGHT: deepest crouch a beat later, alert eyes peeking up, chin just over the two forward outstretched grounded paws, chest nearly touching ground. Backside wiggles AWAY and a little higher, rear legs braced. Tail now flicks the other way, curling high INWARD OVER its back with the gold star at the upper middle. Dramatic tail SWISH between bottom poses while head stays low.
Exactly match the plush model. Deep saturated indigo-purple fine fur, light lavender cheeks with blush, tiny cat smile, glossy huge dark amber eyes with whites and catchlights. Two short curved fluffy golden horns, gold crescent moon forehead patch OPEN TO THE RIGHT with 3 gold freckles on each side. Large round purple ears. Tiny lavender bat wings folded close. Single thick furry purple tail with one attached 5-point golden plush star on the tip. Purple feet with lavender toes. Grounded paws aligned near bottom of each cell. No floor, shadows, props, decorations, particles, stars outside the body, motion lines, outlines, UI, labels, arrows, or grid. Real alpha transparency around each pose, ample padding and clean empty horizontal and vertical gutters, never touching or cropping. Match the reference's velvety bright rim-lit individual fur strands and sharp, clean edges even at small size.
```

### 35 踏空展翼

参考格按行是 143、144、145、30、33、34。原始输出 SHA-256 为 `aa0fbfc468e56b6ea3316ec0a49708bd33f198f254aa36a1886e1e94ccf33204`。

```text
Use case: illustration-story. Create a transparent SQUARE 2x2 sprite sheet for an animation. FOUR DISTINCT fully drawn new consecutive key poses of original plush cat dragon Starmoon missing a catch and beginning to fall. Image 1 is the exact existing motion reference, the upper right leap is just BEFORE, the lower left falling pose just AFTER these new drawings. Image 2 is the exact design and high-detail fur rendering reference. Keep identity and proportions exactly. NO text, floor or background.
Four equal quadrants with a clean horizontal and vertical gap. Each quadrant shows ONE complete character FLYING IN MID-AIR with ALL FOUR PAWS OFF THE GROUND. Always facing towards screen RIGHT, three quarter view showing BOTH eyes. Airborne, never sitting or standing. Each panel is a successive new phase of a single reaching motion, advancing in reading order.
TOP LEFT: matches reference leap, airborne diagonally stretched body, hind legs trailing behind at bottom left, both forelegs still extended FORWARD TO THE RIGHT beyond the nose with pink paw pads, but head turns to look level to right in sudden surprise, mouth small O. Small lavender bat wings swept back, chunky curled star tail up at left.
TOP RIGHT: momentum tips horizontal, haunches and hind feet streaming back to left, tries desperately to SCOOP the air with BOTH forepaws extended out in front of face then diagonally DOWN RIGHT, front paws staggered and open, big amber eyes looking DOWN RIGHT after a missed catch, tiny round O mouth and ears perked. Wings begin to lift.
BOTTOM LEFT: the body curls, knees bend beneath, paws sweep DOWN apart in a futile grasp, eyes clearly down, ears up, O mouth. Wings spread outward to catch air, angled slightly DOWN. Big tail curls high behind to viewer's left.
BOTTOM RIGHT: braking fall in air, round tucked body still angled slightly forward to the right, both knees lift high under belly showing the soft pink pads, forepaws drawing together under chin. Both lavender bat wings spread OUT and DOWN. Wide eyes looking down right, surprised O mouth. Tail curls upward behind its LEFT side like reference bottom left. Make it transition seamlessly to the falling reference.
Keep big head, tiny body and short plump purple limbs. Tiny purple nose, pale lavender muzzle and blush, glossy dark amber eyes with whites. Two fluffy golden horns, ONE crisp golden crescent moon opening to RIGHT centered on forehead with three golden freckles each side, rounded purple ears. Deep indigo purple fine fluffy fur, bright lilac rim lighting, soft pale belly. One thick curled purple tail with ONE attached gold plush five-point star on tip. Preserve the exact existing 3D fur style, sharp detail and rich colors at small scale. Each sprite large and centered within its cell, clear transparent padding all around, no touching nor cropping. No extra limbs, characters, props, sparkles, motion lines, external stars, UI, text, border, grid, scenery, shadows or floor. True alpha transparency.
```

### 选片与套准

八格均入选。第四格的尾星与角过近，在原画上将尾巴绕根部 (907, 850) 逆时针转 23°，置于后胯后方。剔除 alpha 低于 30 的背景雾，用 [cut](../tools/layers.mjs) 在预乘空间作一次等比面积缩放。以 alpha ≥ 128 的轮廓为准，四格蹲伏宽度依次为 218、229、237、239，脚掌均对齐 y = 250。踏空依次宽 242、244、234、222，最低点 y = 241、211、237、238。统一使用 [finalize](../tools/pack.mjs) 处理近实心区域。仓库只保存套准后 4 × 2 格直通 RGBA 原画，不保留参考拼图和大图。离线重建无需再次生成或缩放。
