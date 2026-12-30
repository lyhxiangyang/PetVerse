import { baseline } from '../cels.mjs'

const side = { width: 1774, height: 887, columns: 4, rows: 2, edges: [0, 435, 887] }
const stride = (x, y, bottom = baseline + 1) => [x, y, 128, bottom]

// [source x, source y, optional target x, target y] in pixel edges, relative
// to the isolated slot. The lowest support ends at row 250 (alpha >= 128).
export const sheets = [
  {
    name: 'home', width: 1254, height: 1254, columns: 3, rows: 3,
    scale: () => [8, 13], grounded: true,
    anchors: [
      [220, 414], [213, 414], [205, 414],
      [220, 406], [212, 406], [213, 407],
      [228, 402], [219, 402], [214, 402]
    ]
  },
  {
    // The dangling boots run through y=421 and y=842. Cut in the clear
    // gaps above the next sprouts, then register the swing by the hood.
    name: 'air', width: 1254, height: 1254, columns: 3, rows: 3,
    edges: [0, 430, 850, 1254], grounded: [0],
    // Match the seated pose on pickup, allowing room for the legs to extend.
    scale: i => i === 0 ? [8, 13] : i === 1 ? [3, 5] : [29, 50],
    anchors: [
      [217, 393], [206, 416, 134, 245], [208, 422, 132, 246],
      [221, 420, 132, 245], [203, 424, 132, 245], [206, 424, 132, 245],
      [188, 149, 126, 99], [188, 147, 118, 102], [201, 139, 110, 96]
    ]
  },
  {
    // Follow the shaft horizontally and the canopy tip vertically. The
    // first three cels put the handle on the opposite side of the face.
    name: 'glide', width: 1254, height: 1254, columns: 3, rows: 3,
    edges: [0, 408, 824, 1254], mirror: [0, 1, 2], threshold: 40,
    scale: i => i < 3 ? [5, 8] : [3, 5],
    anchors: [
      [145, 24, 165, 11], [147, 14, 156, 6], [166, 17, 151, 7],
      [231, 14, 147, 7], [226, 13, 148, 7], [226, 15, 150, 6],
      [244, 23, 151, 5], [229, 20, 152, 6], [208, 20, 152, 4]
    ]
  },
  {
    name: 'splash', width: 1254, height: 1254, columns: 3, rows: 3,
    scale: () => [5, 8], grounded: [0, 1, 3, 4, 5, 6, 7, 8],
    anchors: [
      [224, 406], [207, 405], [190, 364, 136, 219],
      [228, 392], [209, 392], [202, 392],
      [229, 383], [210, 383], [207, 386]
    ]
  },
  {
    // The rising droplet in bud[3] starts above the nominal row boundary.
    name: 'bud', width: 1254, height: 1254, columns: 3, rows: 3,
    edges: [0, 407, 836, 1254], scale: () => [9, 16], grounded: true,
    anchors: [
      [231, 401], [222, 401], [218, 401],
      [231, 412], [222, 412], [218, 412],
      [231, 401], [222, 401], [218, 401]
    ]
  },
  {
    // In the two sleeping drawings the tip of the folded umbrella rests
    // slightly lower than the boots. Preserve it as the contact point.
    name: 'rest', width: 1254, height: 1254, columns: 3, rows: 3,
    scale: () => [9, 16], grounded: true, mirror: [2],
    anchors: [
      [231, 400], [220, 400], [208, 400],
      [227, 396], [214, 396], [219, 399],
      [233, 397], [214, 397], [208, 399]
    ]
  },
  {
    // Keep the hips over the supporting boot. The opposite leading leg
    // comes from step, not a repeat of the same stride or a flipped face.
    ...side, name: 'walk', scale: () => [3, 5], grounded: true,
    anchors: [
      null, null, null, null,
      stride(239, 424), stride(242, 425), stride(241, 428), null
    ]
  },
  {
    ...side, name: 'run', scale: () => [5, 8], grounded: [5, 6],
    anchors: [
      null, null, null, null,
      stride(229, 372, 221), stride(223, 421), stride(218, 421), null
    ]
  },
  {
    ...side, name: 'step', scale: () => [3, 5], grounded: [0, 1, 2, 3, 5, 6, 7],
    anchors: [
      stride(238, 417), stride(241, 418), stride(237, 418), stride(236, 417),
      stride(226, 379, 229), stride(221, 421), stride(219, 421), stride(220, 422)
    ]
  },
  {
    ...side, name: 'middle', scale: () => [10, 17], grounded: [0, 1, 2, 3, 4, 6, 7],
    anchors: [
      stride(252, 424), stride(226, 423), stride(247, 424), stride(246, 425),
      stride(247, 432), stride(222, 392, 234), stride(224, 433), stride(225, 433)
    ]
  },
  {
    name: 'land', width: 1254, height: 1254, columns: 3, rows: 3,
    edges: [0, 433, 836, 1254], grounded: [1, 2, 3, 4, 5, 6, 7, 8],
    scale: i => i === 0 ? [10, 17] : i < 6 ? [8, 13] : [9, 16],
    anchors: [
      [214, 414, 124, 245], [194, 411], [181, 411.75],
      [235, 372], [203, 372], [192, 372],
      [232, 398], [216, 401], [207, 400]
    ]
  },
  {
    name: 'greet', width: 1254, height: 1254, columns: 3, rows: 3,
    scale: () => [4, 7], grounded: true,
    anchors: [
      [225, 394], [218, 394], [213, 394],
      [225, 394], [218, 394], [213, 394],
      [225, 394], [218, 394], [213, 394]
    ]
  },
  {
    // Neither the held palm nor the foreshortened high five moves the root.
    name: 'palm', width: 1254, height: 1254, columns: 3, rows: 3,
    scale: () => [9, 16], grounded: true,
    anchors: Array.from({ length: 9 }, () => [220, 398])
  },
  {
    name: 'turn', width: 1254, height: 1254, columns: 3, rows: 3,
    edges: [0, 423, 836, 1254], grounded: true,
    scale: i => i < 3 ? [3, 5] : i < 6 ? [8, 13] : [10, 17],
    anchors: [
      [212, 412], [209, 411, 132, 251], stride(208, 405),
      stride(222, 402), [203, 399], [204, 395],
      [225, 396], [215, 396], [207, 400]
    ]
  },
  {
    name: 'play', width: 1254, height: 1254, columns: 3, rows: 3,
    edges: [0, 401, 828, 1254], scale: () => [16, 25], grounded: true,
    anchors: [
      [217, 384], [214, 384], [209, 383],
      [231, 403], [218, 403], [211, 403],
      [236, 398], [216, 399], [209, 399]
    ]
  },
  {
    name: 'post', width: 1254, height: 1254, columns: 3, rows: 3,
    scale: () => [9, 16], grounded: true,
    anchors: [
      [229, 399], [213, 399], [217, 399],
      [230, 400], [214, 401], [217, 401],
      [229, 401], [214, 401], [216, 401]
    ]
  },
  {
    // Register the boots in the first five drawings, then the eyes. The
    // last row suspends her weight from the hood, never from a moving boot.
    name: 'ride', width: 1254, height: 1254, columns: 3, rows: 3,
    grounded: [0, 1, 2, 3, 4], scale: i => i === 2 ? [3, 5] : [8, 13],
    anchors: [
      [217, 412], [196, 413], [198, 414],
      [205, 406], [211, 402], [208, 147, 132, 88],
      [230, 141, 132, 88], [213, 140, 132, 88], null
    ]
  },
  {
    // Anchor the small ring at floor level. It follows the supporting
    // boot twice, then the umbrella. The upbeat is dry.
    name: 'echo', width: 1254, height: 1254, columns: 2, rows: 2,
    grounded: true, scale: () => [8, 19],
    anchors: [[333, 597], [275, 597], [363, 596], [304, 590]]
  },
  {
    // The lifting pose has the shaft on the opposite side. Keep her hands
    // just right of her face, in line with the existing open canopy.
    name: 'qingya-breeze', width: 1254, height: 1254, columns: 3, rows: 3,
    mirror: [1], grounded: [0, 3, 4, 6, 7],
    scale: i => i === 1 ? [5, 8] : [3, 5],
    anchors: [
      [259, 416, 155, 251], [165, 8, 150, 7], null,
      stride(195, 408), stride(175, 408), null,
      [219, 399], [172, 401], null
    ]
  },
  {
    // Contact is at the fingertips for the peek and the tip of the hook for
    // all three swings. The middle pair of boots extends below y=836.
    name: 'qingya-hook-high', width: 1254, height: 1254, columns: 3, rows: 3,
    edges: [0, 418, 856, 1254], threshold: 96,
    contact: ['left', 'left', 'left', 'top', 'top', 'top'],
    scale: i => i < 3 ? [8, 13] : [59, 100],
    anchors: [
      [101, 166, 0, 101], [90, 166, 0, 101], [92, 166, 0, 101],
      [157, 10, 94, 0], [141, 9, 94, 0], [155, 8, 94, 0],
      null, null, null
    ]
  },
  {
    // Alternate grips. The last pose lets go of the wall and plants both
    // boots, so its hand must once again clear the left gutter.
    name: 'qingya-wall', width: 1254, height: 1254, columns: 3, rows: 3,
    threshold: 120, grounded: [8], contact: Array(8).fill('left'),
    scale: () => [3, 5],
    anchors: [
      [114, 13, 0, 7], [97, 12, 0, 7], [82, 13, 0, 7],
      [118, 12, 0, 8], [102, 11, 0, 6], [92, 16, 0, 8],
      [122, 9, 0, 7], [95, 11, 0, 7], [209, 402, 116, 251]
    ]
  },
  {
    // One hand is free and the hook is clear of the ceiling. This drawing
    // comes from the original sheet, whose lower row has intact boots.
    name: 'qingya-hook', width: 1254, height: 1254, columns: 3, rows: 3,
    scale: () => [3, 5],
    anchors: [null, null, null, null, null, null, null, [128, 9, 86, 7], null]
  },
  {
    // The two horizontal silhouettes cross the nominal first column seam.
    // Ground on the hip, shoulder and back as she rolls through the turn.
    name: 'qingya-roll', width: 1254, height: 1254, columns: 3, rows: 3,
    xEdges: [0, 370, 840, 1254], edges: [0, 400, 800, 1254], threshold: 64,
    scale: i => i < 6 ? [3, 5] : [1, 2], grounded: true,
    anchors: [
      stride(187, 382), stride(230, 327), stride(170, 353),
      stride(200, 381), stride(253, 322), stride(199, 359),
      [201, 444], [252, 444], [194, 445]
    ]
  },
  {
    // Anchor the boots as stars leave the sleeve and bounce off a finger.
    // Only the middle jump drawing lifts off the baseline.
    name: 'qingya-sparks', width: 1254, height: 1254, columns: 3, rows: 3,
    threshold: 96, grounded: [0, 1, 2, 3, 4, 5, 6, 8],
    scale: i => i < 6 ? [7, 12] : [5, 8],
    anchors: [
      [229, 404], [212, 404], [204, 403],
      [225, 396], [210, 394], [202, 395],
      [224, 400], [192, 373, 136, 226], [211, 400]
    ]
  },
  {
    // Plant the boots as the umbrella opens. Leave room for the entire
    // balancing pole on both sides, then register the nest on the coat.
    name: 'qingya-hide', width: 1254, height: 1254, columns: 3, rows: 3,
    grounded: true, scale: i => i === 4 || i === 5 ? [14, 25] : [3, 5],
    anchors: [
      [236, 407], [205, 406], [193, 407],
      [207, 391], [154, 390, 120, 251], [235, 390, 132, 251],
      stride(222, 379), stride(196, 376), stride(186, 373)
    ]
  },
  {
    // Keep the bead above the sprout intact. Hold the boots still while
    // fishing and follow the hood when one boot tips up in the nap.
    name: 'qingya-fishing', width: 1254, height: 1254, columns: 3, rows: 3,
    edges: [0, 413, 836, 1254], grounded: true, scale: () => [9, 16],
    anchors: [
      [218, 405], [185, 403], [187, 404],
      [229, 406], [218, 406], [213, 406],
      stride(221, 396), stride(209, 396), stride(199, 395)
    ]
  },
  {
    // Cut above the final leaf tips. Register the arc on the torso so
    // the closed umbrella can swing clear of the trailing boots.
    name: 'qingya-bridge', width: 1254, height: 1254, columns: 3, rows: 3,
    edges: [0, 413, 827, 1254], grounded: [0, 1, 2, 3, 7, 8], scale: () => [8, 13],
    anchors: [
      stride(222, 401), stride(201, 401), stride(185, 401),
      stride(214, 400), [217, 193, 129, 128], [228, 181, 128, 119],
      [235, 211, 129, 128], stride(209, 398), stride(208, 401)
    ]
  },
  {
    // Register the seated boots below the moving sprout, then the planted
    // boot during the kick. The last bead falls just below the sole.
    name: 'qingya-drop', width: 1536, height: 1024, columns: 3, rows: 2,
    grounded: true, scale: i => i < 3 ? [1, 2] : [11, 25],
    anchors: [
      [285, 477], [260, 476], [257, 476],
      [248, 482, 132, 251], [208, 483, 134, 251], [211, 485, 131, 251]
    ]
  },
  {
    // Cut through the clear strip above the second row of leaves. Follow
    // the supporting boot as the head leans in to inspect the other toe.
    name: 'qingya-welcome', width: 1536, height: 1024, columns: 3, rows: 2,
    edges: [0, 475, 1024], grounded: true,
    scale: i => i < 3 ? [1, 2] : i === 4 ? [23, 50] : [43, 100],
    anchors: [
      [312, 461], [264, 461], [219, 461],
      [212, 517, 104, 251], [187, 517, 95, 251], [283, 517, 150, 251]
    ]
  },
  {
    // Anchor the boots as a pair so only the umbrella and the bubble
    // rise. The second row sits five source pixels lower than the first.
    name: 'qingya-bubble', width: 1536, height: 1024, columns: 3, rows: 2,
    grounded: true, scale: () => [9, 20],
    anchors: [
      [255, 496], [255, 496], [257, 496],
      [258, 501], [251, 501], [232, 501]
    ]
  }
]
