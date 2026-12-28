import { band, bend, cut, cycle, glint, ground, ramp, sheet, turn } from './layers.mjs'
import { copy, surface } from './png.mjs'
import { over, place, stitch } from './motion.mjs'
import { chase } from './chase.mjs'

function frontKeys() {
  const poses = sheet('front.png', 1312, 1199)
  const expressions = sheet('expressions.png', 1774, 887)
  return {
    sit: ground(cut(poses, [0, 0, 650, 670], .375, 3, 11)),
    blink: cut(expressions, [0, 0, 887, 887], .29, -3, -3),
    alert: cut(expressions, [887, 0, 1774, 887], .292, -2, 0),
    tilt: cut(poses, [660, 0, 1312, 670], .374, 9, 9),
    loaf: ground(cut(poses, [0, 685, 650, 1199], .38, 3, 74)),
    listen: ground(cut(poses, [650, 685, 1312, 1199], .38, 9, 76))
  }
}

function runKeys() {
  const poses = sheet('run.png', 1199, 1312)
  return {
    reach: cut(poses, [0, 0, 614, 635], .395, 3, 9),
    land: ground(cut(poses, [614, 0, 1199, 635], .415, 7, 4)),
    gather: ground(cut(poses, [0, 635, 575, 1312], .424, 6, 28)),
    push: ground(cut(poses, [575, 635, 1199, 1312], .408, 4, 21))
  }
}

function pounceKeys() {
  const poses = sheet('pounce.png', 1293, 1216)
  // Separate the golden tip before downsampling so no purple fringe follows
  // the toy across the transparent part of the frame.
  const tip = copy(surface(90, 90), poses, 0, 0, 51, 132, 90, 90)
  for (let p = 0; p < tip.data.length; p += 4) {
    if (tip.data[p] - tip.data[p + 2] < 30) tip.data.writeUInt32LE(0, p)
  }
  return {
    star: cut(tip, [0, 0, 90, 90], .335, 1, 1),
    crouch: ground(cut(poses, [0, 0, 640, 575], .422, -11, 30)),
    up: cut(poses, [650, 0, 1293, 575], .413, 5, 24),
    catch: cut(poses, [0, 575, 640, 1216], .421, -12, 20),
    flat: ground(cut(poses, [650, 575, 1293, 1216], .4, 0, 41))
  }
}

// Keep the seat and pads throughout the reaction. Swap the eyelids on one
// beat of the breath, then the head and raised forepaws on the hover keys.
function expressions({ sit, blink, alert, tilt, loaf, listen }) {
  const eyes = (x, y) => band(x, 126, 42, 55) * band(y, 103, 14, 18) * ramp(Math.abs(x - 126), 9, 14)
  const bib = (x, y) => Math.max(ramp(y, 132, 129), band(x, 125, 53, 62) * ramp(y, 151, 140),
    band(x, 125, 39, 48) * ramp(y, 204, 193))
  const chin = (x, y) => Math.max(ramp(y, 230, 220), ramp(Math.abs(x - 121), 58, 79))
  return {
    sit, blink: stitch(sit, blink, eyes),
    alert: stitch(sit, alert, bib), tilt: stitch(sit, tilt, bib),
    loaf, listen: stitch(loaf, listen, chin)
  }
}

function seated(pose, lift, angle, ears, wings, paws) {
  return bend(pose, (x, y) => {
    const side = Math.sign(x - 126)
    const outer = Math.abs(x - 126)
    const shoulder = ramp(y, 199, 145)
    const neck = ramp(y, 150, 115)
    const ear = ramp(outer, 37, 61) * ramp(y, 103, 64)
    const wing = ramp(outer, 44, 66) * ramp(y, 113, 132) * ramp(y, 193, 173)
    const wrists = ramp(outer, 53, 30) * band(y, 170, 14, 36)
    const [u, v] = turn(x, y + lift * shoulder + paws * wrists, 126, 119, angle * neck)
    const [ex, ey] = turn(u, v, 126 + 52 * side, 81, side * ears * ear)
    return turn(ex, ey, 126 + side * 49, 149, side * wings * wing)
  })
}

function sit(keys, i) {
  const swell = [0, 1, 3, 4, 3, 1, 0, -1][i]
  return seated(i === 5 ? keys.blink : keys.sit, swell, [0, 0, .5, 1, 1, 0, -1, -.5][i],
    [0, -2, -4, 0, 3, 7, 3, 1][i], [0, -1, -3, -5, -3, 1, 2, 1][i], swell * .8)
}

function hover(keys, i) {
  const pose = [keys.sit, keys.alert, keys.alert, keys.tilt, keys.tilt, keys.tilt, keys.alert, keys.sit][i]
  return seated(pose, [0, 1, 5, 4, 3, 1, 2, 0][i], [0, 0, -6, -2, -5, 0, -5, 0][i],
    [-5, -3, -6, -8, -6, -4, -1, 2][i], [0, -5, -13, -8, -3, 2, 4, 1][i],
    [6, -7, -2, 0, 1, -2, -9, 4][i])
}

function loaf(keys, i) {
  const cocked = i === 3 || i === 4
  const roll = [0, -1, -6, 2, 0, -6, -2, 0][i]
  const ear = [0, 4, 8, -1, 3, 8, 3, -2][i]
  const breath = [0, 2, 6, 1, 0, 5, 1, -1][i]
  return bend(cocked ? keys.listen : keys.loaf, (x, y) => {
    // The chin settles between the same two paws in both drawings.
    const side = Math.sign(x - 124)
    const head = ramp(y, 227, 187) * ramp(x, 226, 196)
    const edge = ramp(Math.abs(x - 124), 43, 72)
    const tail = ramp(x, 176, 206) * ramp(y, 188, 214)
    const [u, v] = turn(x, y + head * breath + tail * [0, 2, 4, 5, 4, 3, 1, 0][i], 124, 178, roll * head)
    return turn(u, v, 124 + side * 54, 168, ear * side * edge * ramp(y, 183, 142))
  })
}

// Two short support phases separated by gathered and extended suspension.
// A planted paw travels one tick backwards in the cell per tick forward
// in the world. Free legs reach ahead of the body or fold up underneath it.
const tick = 2.5 * 256 / 24

function run({ land, gather, push, reach }, i) {
  const pose = [land, gather, push, reach][i >> 1]
  const pitch = [-5, 3, 4, -3, 7, -2, -3, 4][i]
  const sweep = [5, 0, -6, -8, -6, -1, 3, 6][i]
  return bend(pose, (x, y) => {
    const mask = ramp(y, 220, 167)
    const head = ramp(x, 105, 148) * mask
    const tail = ramp(x, 103, 66) * ramp(y, 171, 134)
    const [hx, hy] = turn(x, y, 164, 143, pitch * head)
    let [u, v] = turn(hx, hy, 65, 136, sweep * tail)
    if (i <= 1) {
      const wrist = ramp(y, 187, 231) * ramp(x, 78, 110)
      const haunch = ramp(x, 124, 61) * ramp(y, 134, 174)
      u -= (.5 - i) * tick * wrist + (i ? 19 : -4) * haunch
      v -= (i ? 9 : -2) * mask + (i ? 11 : -3) * haunch
    } else if (i <= 3) {
      const feet = ramp(y, 195, 234)
      const rear = ramp(x, 192, 111)
      u += feet * (i === 2 ? 4 - 8 * rear : 7 + 9 * rear)
      v += i === 2 ? 13 : 10 * mask
    } else if (i <= 5) {
      const ankle = ramp(y, 164, 232) * ramp(x, 175, 141)
      u -= (11 + (5 - i) * tick) * ankle
      v -= (i === 4 ? 11 : -3) * mask
    } else {
      const fore = ramp(x, 133, 199) * ramp(y, 158, 188)
      const rear = ramp(x, 101, 38) * ramp(y, 145, 186)
      u += (i === 6 ? 7 : 0) * fore
      v -= (i === 6 ? 8 : -10) * rear + (i === 6 ? -4 : 5)
      return turn(u, v, 142, 166, fore * (i === 6 ? -3 : 10))
    }
    return [u, v]
  })
}

// The target is a separate plush star. It rises from the floor, hits the
// upper paw, drops between the two paws and bounces after the landing.
function pounce({ crouch, up, catch: tuck, flat, star }, i) {
  const pose = [crouch, crouch, up, tuck, tuck, flat, flat, crouch][i]
  const drop = [0, 0, 0, -1, 10, 0, 0, 0][i]
  const tilt = [-3, 1, 0, -3, 3, 0, -3, -4][i]
  const out = bend(pose, (x, y) => {
    const h = y - drop
    const tail = ramp(x, 89, 56) * ramp(h, 180, 132)
    const neck = ramp(x, 34, 93) * ramp(h, 234, 197)
    const wrists = ramp(x, 150, 199) * ramp(h, 82, 115)
    const ears = band(x, 117, 9, 42) * ramp(h, 183, 151)
    const [u, v] = turn(x, h + neck * [8, 1, -7, 0, 0, 11, 15, 13][i], 151, 164, neck * tilt)
    const [tx, ty] = turn(u, v, 63, 155, tail * [-2, 5, 0, 2, -2, 3, 1, 3][i])
    const [ex, ey] = turn(tx, ty, 122, 153, ears * [0, -6, 0, 0, 0, -5, 0, 6][i])
    return turn(ex, ey, 150, 156, wrists * [0, 0, -2, 0, 9, 0, 0, 0][i])
  })
  const x = [237, 237, 229, 217, 210, 200, 209, 237][i]
  const y = [219, 155, 116, 151, 171, 235, 216, 212][i]
  over(out, place(star, 16, 16, x, y, 23 * i))
  if (i === 2 || i === 3 || i === 5 || i === 6) {
    glint(out, x + 15, y - 13, i === 2 || i === 5 ? 7 : 4)
    glint(out, x - 10, y - 20, i === 2 || i === 5 ? 4 : 2)
  }
  return out
}

export function newActions(source) {
  const front = expressions(frontKeys())
  const sprint = runKeys()
  const leap = pounceKeys()
  return [
    ...cycle(i => sit(front, i)),
    ...cycle(i => loaf(front, i)),
    ...cycle(i => hover(front, i)),
    ...cycle(i => run(sprint, i)),
    ...cycle(i => pounce(leap, i)),
    ...chase(source, leap.crouch, leap.up)
  ]
}
