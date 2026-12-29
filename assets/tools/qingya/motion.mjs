import assert from 'node:assert/strict'

// Source slots are in reading order. Only the atlas builder assigns logical tiles.
function sheet(frames, name, count, slots) {
  const tiles = frames[name]
  assert(Array.isArray(tiles) && tiles.length === count, `Expected ${count} slots in ${name}`)
  return Array.from(slots ?? tiles.keys(), i => {
    const tile = tiles[i]
    assert(Number.isInteger(tile) && tile >= 0 && tile < 65536, `Invalid tile at ${name}[${i}]`)
    return tile
  })
}

export function motion(frames) {
  const [cheer, stand, eyesShut, bend, squat, settle, sit, blink, lookUp] = sheet(frames, 'home', 9)
  const [startled, lift, hang, swayLeft, tuck, swayRight, slip, raise, grip] = sheet(frames, 'air', 9)
  const [furled, opening, halfOpen, open, drift, lean, swing, kick, lower] = sheet(frames, 'glide', 9)
  const splash = sheet(frames, 'splash', 9)
  const [ready, , , impact, crest, spray, drops, ripple, laugh] = splash
  const bud = sheet(frames, 'bud', 9)
  const [rub, yawn, hug, knees, sleepy, doze, sleep, wake, stretch] = sheet(frames, 'rest', 9)
  const walk = sheet(frames, 'walk', 8, [4, 5, 6])
  const run = sheet(frames, 'run', 8, [4, 5])
  const [heel, plant, leap, stride] = sheet(frames, 'step', 8, [0, 1, 4, 5])
  const [push, cross, liftKnee, load, spring, crossFast, liftFast] =
    sheet(frames, 'middle', 8, [1, 2, 3, 4, 5, 6, 7])
  const [touchDown, close, crouch, across, fold, kneel, sitBack, seated] =
    sheet(frames, 'land', 9, [1, 2, 3, 4, 5, 6, 7, 8])
  const [notice, waveIn, waveOut, brim, shy, wink, poke, giggle, grin] = sheet(frames, 'greet', 9)
  const [lap, fist, hand, palm, smile, squint, highFive, beam, victory] = sheet(frames, 'palm', 9)
  const [look, angle, stepOut, brake, balance, steady, boots, tap, flick] = sheet(frames, 'turn', 9)
  const play = sheet(frames, 'play', 9)
  const post = sheet(frames, 'post', 9)
  const [brace, leanBack, float, stop, catchLedge, left, center, right] =
    sheet(frames, 'ride', 9, [0, 1, 2, 3, 4, 5, 6, 7])
  const [leftBoot, rightBoot, tip, rebound] = sheet(frames, 'echo', 4)

  // Each landing gets four beats at 24 fps (183…350 ms). The canopy has
  // its own route to the seat, leaving the ordinary dry and wet routes intact.
  const transitions = {
    path: [drops, ripple, laugh, blink, settle, squat, bend, cheer,
      look, angle, stepOut, sitBack, kneel, fold, across],
    poses: { wet: 0, front: 4, standing: 8, side: 11, folding: 15 },
    boundary: [{ pose: 'front', toward: 'folding', at: 11 }],
    cuts: [
      { from: 'front', to: 'side', limit: 2, indices: [5, 9] },
      { from: 'standing', to: 'side', limit: 2, indices: [9, 10] },
      { from: 'front', to: 'side', limit: 4, indices: [4, 5, 8, 9] }
    ],
    turnIndices: [10, 9, 8]
  }

  const actions = [
    {
      id: 'sit', frames: [sit, blink, sit, blink], ms: [2380, 120, 3700, 110],
      loop: true, reduced: sit, pose: 'front', zones: 'seated'
    },
    {
      id: 'stand', frames: [cheer, stand, eyesShut, stand], ms: [1050, 1400, 120, 1800],
      loop: true, reduced: cheer, pose: 'standing', zones: 'standing'
    },
    {
      id: 'rest', frames: [doze, sleep], ms: [1620, 1840],
      loop: true, reduced: doze, pose: 'front', zones: 'resting'
    },

    // The near boot leads with the umbrella behind. The other half of each
    // cycle comes from step, where the far boot leads and the umbrella is ahead.
    {
      id: 'walk', frames: [...walk, push, heel, plant, cross, liftKnee],
      ms: [105, 140, 155, 95, 105, 135, 155, 100],
      loop: true, reduced: walk[1], pose: 'side'
    },
    // At 2.5 body widths/s the 35–39 px stance steps take about 70 ms.
    // Beats 0, 3 and 4 are airborne and cannot support a start or stop.
    {
      id: 'run', frames: [...run, load, spring, leap, stride, crossFast, liftFast],
      fps: 14, loop: true, reduced: run[1], pose: 'side', gait: { startOrder: [1, 5, 2, 6, 7] }
    },
    { id: 'brake', frames: [brake], ms: [130], reduced: slip },
    { id: 'balance', frames: [balance, steady], ms: [85, 95], reduced: steady },

    {
      id: 'wave', frames: [notice, waveIn, waveOut, waveIn, waveOut, waveIn, sit],
      ms: [175, 150, 190, 150, 155, 110, 70], reduced: waveOut, pose: 'front'
    },
    {
      id: 'peekaboo', frames: [brim, shy, wink, sit], ms: [280, 500, 400, 160],
      reduced: wink, pose: 'front'
    },
    {
      id: 'tease', frames: [poke, giggle, grin, sit], ms: [390, 280, 500, 140],
      reduced: giggle, pose: 'front'
    },
    {
      id: 'glance', frames: [lookUp, blink, sit], ms: [720, 120, 180],
      reduced: lookUp, pose: 'front', zones: 'seated', autoJoin: { limit: 4, fps: 24 }
    },
    {
      id: 'pat', frames: [brim, shy, wink, sit], ms: [155, 280, 175, 90],
      reduced: shy, pose: 'front'
    },
    {
      id: 'bootTap', frames: [boots, tap, flick, sit], ms: [270, 165, 300, 180],
      reduced: boots, pose: 'front'
    },

    // Only the fully raised palm accepts a tap. On timeout the core starts
    // a separate withdrawal, so the close boundary can never show success.
    {
      id: 'offer', frames: [lap, fist, hand, palm, smile, squint, smile, palm, smile],
      ms: [105, 135, 120, 530, 740, 155, 660, 500, 415],
      acceptWindowMs: [360, 3360], reduced: smile, pose: 'front'
    },
    { id: 'highFive', frames: [highFive, beam, victory], ms: [170, 220, 300], reduced: highFive },
    { id: 'withdraw', frames: [fist, lap], ms: [195, 275], reduced: lap },

    // Only a lift from a ledge gets a pickup cue. Repeating it in the hold
    // loop would keep putting the boots back on the ground during a drag.
    { id: 'lift', frames: [startled, lift], ms: [65, 95], reduced: hang },
    {
      id: 'hold', frames: [hang, swayLeft, tuck, swayRight], ms: [310, 350, 130, 360],
      loop: true, reduced: hang
    },
    { id: 'rise', frames: [raise, grip], ms: [90, 130], reduced: grip },
    { id: 'fall', frames: [slip, raise, grip], ms: [55, 55, 57], reduced: slip },

    // The apex cue covers the first 167 ms of glide, leaving 83 ms of the
    // first open canopy. A high vertical drop enters glide without the cue.
    { id: 'unfurl', frames: [furled, opening, halfOpen], ms: [50, 55, 62], reduced: open },
    {
      id: 'glide', frames: [open, drift, lean, drift, swing, lower, kick, lower],
      ms: [250, 165, 220, 150, 120, 155, 200, 160], loop: true, reduced: open
    },

    { id: 'soft', frames: [stand, eyesShut], ms: [90, 93], reduced: sit, pose: 'standing' },
    { id: 'skip', frames: [ready, impact], ms: [70, 113], reduced: sit, pose: 'wet' },
    { id: 'splash', frames: [impact, crest, spray], ms: [50, 68, 65], reduced: sit, pose: 'wet' },
    { id: 'fold', frames: [touchDown, close, crouch], ms: [58, 64, 61], reduced: sit, pose: 'folding' },

    {
      id: 'canopy', frames: [sitBack, kneel, fold, across, crouch, close, touchDown,
        close, crouch, across, fold, kneel, sitBack, seated],
      ms: [100, 125, 100, 110, 80, 90, 850, 85, 85, 110, 110, 125, 150, 180],
      reduced: touchDown, pose: 'front'
    },
    {
      id: 'nap', frames: [rub, yawn, hug, knees, sleepy, doze, sleep, doze, wake, knees, hug],
      ms: [300, 500, 300, 280, 380, 700, 850, 620, 320, 250, 180],
      reduced: doze, pose: 'front', autoJoin: { limit: 4, fps: 24 }
    },
    {
      id: 'stretch', frames: [wake, knees, stretch, hug, sit], ms: [300, 210, 640, 260, 150],
      reduced: stretch, pose: 'front', autoJoin: { limit: 4, fps: 24 }, manualJoin: { limit: 4, fps: 24 }
    },
    {
      id: 'raindrop', frames: bud, ms: [240, 240, 160, 150, 200, 110, 100, 240, 280],
      reduced: bud[1], pose: 'front', autoJoin: { limit: 4, fps: 24 }, manualJoin: { limit: 4, fps: 24 }
    },
    {
      id: 'rain', frames: play, ms: [220, 160, 360, 250, 230, 310, 390, 245, 275],
      reduced: play[2], pose: 'front', manualJoin: { limit: 4, fps: 24 }
    },
    {
      id: 'post', frames: post, ms: [230, 220, 340, 360, 250, 320, 190, 205, 365],
      reduced: post[2], pose: 'front', manualJoin: { limit: 4, fps: 24 }
    },
    {
      id: 'stomp', frames: splash, ms: [90, 120, 110, 60, 95, 100, 110, 140, 350],
      reduced: laugh, pose: 'front'
    },

    // Catch and wait only use suspended cels. The boot testing a ledge
    // and the closed umbrella absorbing a fall have distinct ways to sit.
    { id: 'drag.catch', frames: [tuck, lift, hang], ms: [60, 60, 60], reduced: hang },
    { id: 'drag.wait', frames: [swayRight, tuck, hang], ms: [60, 60, 60], reduced: hang },
    {
      id: 'land.place_ledge', frames: [balance, bend, stand], ms: [70, 55, 58],
      reduced: sit, pose: 'standing'
    },
    { id: 'land.catch_ledge', frames: [catchLedge, crouch], ms: [88, 95], reduced: sit, pose: 'folding' },

    // Right-facing originals. The core mirrors horizontal travel and its
    // brake once, and holds the last riding posture across window samples.
    { id: 'ride.left', frames: [brace, leanBack], ms: [75, 105], reduced: stand, pose: 'standing' },
    { id: 'ride.right', frames: [brace, leanBack], ms: [75, 105], reduced: stand, pose: 'standing' },
    { id: 'ride.up', frames: [bend, squat], ms: [75, 105], reduced: stand, pose: 'standing' },
    { id: 'ride.down', frames: [float, steady, float], ms: [115, 70, 105], reduced: stand, pose: 'standing' },
    { id: 'ride.stop', frames: [stop, steady, stand], ms: [90, 70, 80], reduced: stand, pose: 'standing' },
    {
      id: 'drag.swing', frames: [left, center, right, center],
      ms: [145, 75, 155, 85], reduced: hang
    },

    // Contact at t=0. Leave 20 ms for the quiet pose at minimum spacing.
    { id: 'echo.first', frames: [leftBoot, rebound], ms: [85, 75], reduced: stand, pose: 'standing' },
    { id: 'echo.second', frames: [rightBoot, rebound], ms: [85, 75], reduced: stand, pose: 'standing' },
    { id: 'echo.third', frames: [tip, rebound], ms: [85, 75], reduced: stand, pose: 'standing' }
  ]

  // Coordinates are in unmirrored artwork space. An unbound rectangle
  // would swallow taps, so only expose parts with a real response.
  const zones = {
    seated: [
      { part: 'sprout', rect: [.30, .10, .73, .39] },
      { part: 'face', rect: [.36, .39, .69, .60] },
      { part: 'umbrella', rect: [.21, .59, .375, .985] },
      { part: 'boots', rect: [.39, .815, .68, .985] }
    ],
    standing: [
      { part: 'sprout', rect: [.30, .01, .72, .24] },
      { part: 'face', rect: [.36, .24, .68, .46] },
      { part: 'umbrella', rect: [.21, .55, .375, .985] },
      { part: 'boots', rect: [.39, .80, .68, .985] }
    ],
    resting: [
      { part: 'sprout', rect: [.28, .11, .72, .42] },
      { part: 'face', rect: [.36, .42, .70, .63] },
      { part: 'umbrella', rect: [.25, .61, .40, .98] },
      { part: 'boots', rect: [.40, .79, .68, .985] }
    ]
  }
  const events = {
    'pose.base': 'sit',
    'pose.rest': 'rest',
    'pose.stand': 'stand',
    'travel.walk': 'walk',
    'travel.run': 'run',
    'drag.lift': 'lift',
    'drag.hold': 'hold',
    'air.rise': 'rise',
    'air.fall': 'fall',
    'air.apex': 'unfurl',
    'air.glide': 'glide',
    land: 'soft',
    'land.soft': 'soft',
    'land.throw': 'skip',
    'land.hard': 'splash',
    'land.glide': 'fold',
    'touch.pat': 'pat',
    'touch.part.face': 'tease',
    'touch.part.sprout': 'raindrop',
    'touch.part.umbrella': 'rain',
    'touch.part.boots': 'bootTap',
    'hover.greet': 'wave',
    'invite.offer': 'offer',
    'invite.hit': 'highFive',
    'invite.timeout': 'withdraw',
    'ledge.blocked': 'brake',
    'ledge.adjust': 'balance',
    'idle.look': 'glance',
    'idle.play': 'raindrop',
    'idle.rest': 'nap',
    'idle.stretch': 'stretch',
    'chat.greet': 'wave',
    'chat.affection': 'peekaboo',
    'chat.joke': 'tease',
    'drag.catch': 'drag.catch',
    'drag.wait': 'drag.wait',
    'land.place_ledge': 'land.place_ledge',
    'land.catch_ledge': 'land.catch_ledge',
    'ride.left': 'ride.left',
    'ride.right': 'ride.right',
    'ride.up': 'ride.up',
    'ride.down': 'ride.down',
    'ride.stop': 'ride.stop',
    'drag.swing': 'drag.swing',
    'echo.first': 'echo.first',
    'echo.second': 'echo.second',
    'echo.third': 'echo.third'
  }
  const manual = [
    { name: '撑伞', clip: 'canopy' },
    { name: '伞下听雨', clip: 'rain' },
    { name: '寄晴信', clip: 'post' },
    { name: '嫩芽接雨', clip: 'raindrop' },
    { name: '伸懒腰', clip: 'stretch' },
    { name: '踩水花', clip: 'stomp' }
  ]

  return { actions, events, defaults: {}, zones, manual, reactions: {}, transitions }
}
