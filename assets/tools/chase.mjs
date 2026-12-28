// A single right-facing strike. Keep the airborne drawings registered to
// the torso. The native core owns the whole jump, including its return.
import { bend, cut, ground, ramp, sheet, turn } from './layers.mjs'
import { surface, tile } from './png.mjs'
import { over, place } from './motion.mjs'

// The brace originally looked down for a landing. Register the standing
// eyes on the lower head so the gaze follows the same high target.
function trackingEyes(stand, brace) {
  over(brace, place(stand, 185, 115, 198, 155, 8),
    (x, y) => ramp(Math.hypot(x - 198, y - 155), 20, 15))
  over(brace, place(stand, 221, 102, 237, 153, 24),
    (x, y) => ramp(Math.hypot((x - 237) * 1.65, y - 153), 16, 12))
  return brace
}

function watch(pose, pitch, flick, lift, jump = false) {
  return bend(pose, (x, y) => {
    const neck = ramp(x, 66, 131) * ramp(y, 235, 191)
    const shoulder = ramp(y, 235, 164)
    const tail = ramp(x, 106, 67) * ramp(y, 167, 118)
    const legs = jump ? ramp(y, 184, 225) : 0
    const [u, v] = turn(x, y + lift * shoulder + 15 * legs, 183, 174, neck * pitch)
    const [tx, ty] = turn(u, v, 64, 131, tail * flick)
    const fore = ramp(x, 118, 152)
    return turn(tx, ty, 152, 198, -14 * legs * fore)
  })
}

// Arch the shoulder behind the lowered head. Use the original tuft from
// the upper back so the forefeet and cheeks keep their shape.
function crouchBeat(pose, low) {
  const out = surface(256, 256)
  const crest = low ? 113 : 110
  const back = place(pose, 73, 134, 117, crest)
  over(out, back, (x, y) => ramp(y - .009 * (x - 117) ** 2, crest - 2, crest + 1)
    * ramp(y, 172, 157) * ramp(Math.abs(x - 117), 43, 38), .94)
  over(out, watch(pose, low ? -7 : -10, low ? 2 : -4, low ? 5 : 11))
  return out
}

function reach(pose, angle, wrist, kick, sweep, elbow = 0) {
  return bend(pose, (x, y) => {
    const paw = ramp(x, 191, 225) * ramp(y, 153, 103)
    const head = ramp(x, 88, 130) * ramp(y, 145, 101)
    const tail = ramp(x, 97, 61) * ramp(y, 174, 136)
    const hip = ramp(y, 144, 202) * ramp(x, 188, 143)
    const near = ramp(x, 148, 175) * ramp(x, 222, 201) * ramp(y, 98, 119)
    const [u, v] = turn(x, y, 154, 118, angle * head)
    const [ex, ey] = turn(u, v, 154, 148, elbow * near)
    const [px, py] = turn(ex, ey, 202, 112, wrist * paw)
    const [hx, hy] = turn(px, py, 122, 172, kick * hip)
    return turn(hx, hy, 61, 148, sweep * tail)
  })
}

export function chase(source, crouch, up) {
  const poses = sheet('chase.png', 1294, 1216)
  const stand = tile(source, 0)
  // Register the loaded forefeet over the standing support point.
  const brace = place(trackingEyes(stand, tile(source, 14)), 7, 0, 0, 0)
  const spring = cut(poses, [0, 0, 635, 599], .42, -14, 1)
  const scoop = cut(poses, [635, 0, 1294, 599], .401, 6, 17)
  const close = cut(poses, [0, 599, 635, 1216], .42, -10, 25)
  const fold = ground(cut(poses, [635, 599, 1294, 1216], .42, -1, 18))
  return [
    // Look at the target, crouch, then press into the floor.
    watch(brace, -9, -5, 2),
    crouchBeat(crouch, false),
    crouchBeat(crouch, true),
    // Lift the forefeet before reaching with the far paw, then the near one.
    watch(brace, -11, 1, 5, true),
    reach(spring, 6, -2, 4, -2),
    reach(up, 2, 5, 13, -2, 7),
    reach(up, -2, -8, 16, 1, 1),
    reach(scoop, 2, 5, 6, 1, 6),
    reach(scoop, 0, -5, 5, 4),
    reach(scoop, -2, -9, 4, 6, -5),
    // Cup both paws together, pull them in, absorb the landing.
    reach(close, -4, -7, -2, 4),
    reach(close, -2, -2, 1, 0),
    reach(close, 1, 6, 3, -3),
    reach(fold, 2, 0, 0, -3),
    watch(brace, -3, 2, 0),
    stand
  ]
}
