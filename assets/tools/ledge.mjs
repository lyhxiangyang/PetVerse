import { baseline, readSheet } from './cels.mjs'

const planted = (x, y, targetX = 128) => [x, y, targetX, baseline + 1]

// Keep the original order within each 3×3 sheet. All anchors are local to
// their slots. Only the three bridge drawings in flight leave the baseline.
const sheets = [
  {
    // The first four drawings share a seated root. Keep the feet together
    // as the two balance poses lean in opposite directions.
    name: 'star-hide-clear', grounded: true,
    scale: i => i < 4 ? [3, 4] : i < 6 ? [18, 25] : [7, 10],
    anchors: [
      planted(274, 372, 152), planted(239, 370, 152), planted(208, 369, 152),
      planted(266, 354, 152), planted(212, 359), planted(168, 359),
      planted(228, 292, 130), planted(210, 298, 130), planted(188, 305, 130)
    ]
  },
  {
    // The lower left horn starts above y=836, the lower right ear crosses
    // x=836 and the middle right horn touches y=418. Split in clear space.
    name: 'star-fishing', grounded: true,
    xEdges: [0, 416, 819, 1254], edges: [0, 404, 813, 1254],
    scale: i => i < 6 ? [8, 13] : [3, 5],
    anchors: [
      planted(218, 387), planted(195, 387), planted(213, 386),
      planted(230, 389), planted(211, 395), planted(227, 397),
      planted(199, 418), planted(190, 419), planted(206, 411)
    ]
  },
  {
    // Keep the same scale from the pointing paw through the landing.
    // Follow the torso in flight, leaving room for toes and trailing star.
    name: 'star-bridge', grounded: [0, 1, 2, 3, 7, 8], scale: () => [16, 25],
    anchors: [
      planted(216, 367), planted(205, 366), planted(210, 359),
      planted(200, 369), [213, 196, 135, 129], [209, 163, 128, 122],
      [226, 189, 132, 140], planted(216, 357), planted(211, 359)
    ]
  }
]

export function ledgeFrames() {
  return sheets.flatMap(spec => {
    const art = readSheet(new URL('../source/', import.meta.url), {
      width: 1254, height: 1254, columns: 3, rows: 3, ...spec
    })
    return spec.anchors.map((_, i) => art.frame(i))
  })
}
