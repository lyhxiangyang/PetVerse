// One-shot performances. Coordinates and timing below are local to a single
// 256 px cell. No motion of the native window is needed for these actions.
import { band, bend, cut, glint, ground, ramp, sheet, turn } from './layers.mjs'
import { over, place, stitch } from './motion.mjs'
import { surface } from './png.mjs'

const beats = draw => Array.from({ length: 12 }, (_, i) => draw(i))

// Replace the upper body only. The original seated pads and star-tipped tail
// stay put, including when the invitation is played backwards without a tap.
function seated(sit, pose, lift, tilt, ears, paws, spread = 0) {
  const top = bend(pose, (x, y) => {
    const side = Math.sign(x - 126)
    const outer = Math.abs(x - 126)
    const ear = ramp(outer, 43, 64) * ramp(y, 105, 71)
    const head = ramp(y, 155, 117)
    const body = ramp(y, 194, 153)
    const [u, v] = turn(x, y + lift * body, 126, 126, tilt * head)
    const [a, b] = turn(u, v, 126 + side * 58, 87, side * ears * ear)
    const hands = ramp(outer, 68, 44) * band(y, 139, 27, 53)
    return [a - (x - 126) * spread * hands, b + paws * hands]
  })
  return stitch(sit, top, (x, y) => ramp(y, 192, 172))
}

function highFive(sit) {
  const poses = sheet('highfive.png', 1312, 1199)
  const offer = cut(poses, [0, 0, 656, 610], .4, -8, 10)
  const lift = cut(poses, [656, 0, 1312, 610], .4, 8, 10)
  const wait = cut(poses, [0, 610, 656, 1199], .405, -5, 14)
  const clap = cut(poses, [656, 610, 1312, 1199], .405, 7, 14)
  return beats(i => {
    const key = [sit, sit, offer, lift, wait, wait, clap, clap, clap, lift, offer, sit][i]
    if (i === 11) return sit
    const ear = [2, 4, 1, -3, -2, 1, 6, 11, 6, -2, -3][i]
    const head = [-1, -2, 0, 1, 1, 0, 3, 2, 0, -2, -1][i]
    const paw = [0, 0, 6, 0, 2, -4, -9, -5, 1, 7, 12][i]
    const raised = bend(key, (x, y) => {
      const wrist = key === offer ? 151 : key === lift ? 122 : 100
      const elbow = ramp(x, 155, 176) * ramp(y, wrist - 20, wrist) * ramp(y, 198, 174)
      const [u, v] = turn(x, y, 154, 162, paw * elbow)
      if (key !== wait && key !== clap) return [u, v]
      const palm = ramp(Math.hypot(u - 185, v - 122), 43, 18) * ramp(u, 158, 174)
      return [u - (u - 185) * .13 * palm, v - (v - 122) * .13 * palm + (i === 5 ? 6 : 2) * palm]
    })
    return seated(sit, raised, [0, -3, -2, 0, 1, 2, 3, 1, -2, -3, -1][i],
      head, ear, i === 1 ? 8 : 0)
  })
}

function wash(sit, blink) {
  const poses = sheet('wash.png', 1312, 1199)
  // Discard the faint halo between the ears and the previous row.
  for (let i = 3; i < poses.data.length; i += 4) if (poses.data[i] < 64) poses.data[i] = 0
  const lick = cut(poses, [0, 0, 656, 628], .39, -4, 9)
  const cheek = cut(poses, [656, 0, 1312, 628], .392, 5, 8)
  const cover = cut(poses, [0, 628, 656, 1199], .4, -6, 22)
  const wipe = cut(poses, [656, 628, 1312, 1199], .396, 5, 22)
  return beats(i => {
    const pose = [sit, lick, lick, cheek, cover, cheek, cover, cover, wipe, wipe, blink, sit][i]
    if (i === 11) return sit
    return seated(sit, pose, [0, -3, 0, -2, -2, 1, -2, 0, 3, 0, -2][i],
      [0, -3, 0, 4, 4, -4, -5, -2, 1, 2, -1][i],
      [2, 5, 9, 0, 6, 3, 4, -3, -8, 3, 1][i],
      [6, -4, 2, 0, 6, -7, 1, 4, 7, -7, 8][i],
      [0, 0, 0, -.07, .04, .1, 0, .13, -.05, .04, .2][i])
  })
}

// Paws travel along the floor as the chest sinks. The mouth and eyelids
// come from separate sleepy, opening, full yawn and relaxed drawings.
function yawn(sit) {
  const poses = sheet('yawn.png', 1312, 1199)
  const sleepy = ground(cut(poses, [0, 0, 640, 590], .42, 2, 14))
  const stretch = ground(cut(poses, [640, 0, 1312, 590], .38, 1, 36))
  const wide = ground(cut(poses, [0, 590, 662, 1199], .378, -2, 39))
  const relax = ground(cut(poses, [662, 590, 1312, 1199], .38, 9, 45))
  return beats(i => {
    if (i === 11) return sit
    const pose = [sleepy, sleepy, sleepy, stretch, stretch, wide, wide, wide, relax, relax, sleepy][i]
    const nod = [3, 6, 10, 5, 0, -2, -5, -3, 4, 1, -1][i]
    const lift = [0, -3, -6, -2, 1, 2, 5, 0, -4, 3, -1][i]
    const tip = [-4, 0, 5, -4, -1, 1, 4, 6, 1, -4, 1][i]
    const reach = [0, 2, 7, -12, -4, -1, 2, 0, 0, -8, 3][i]
    return bend(pose, (x, y) => {
      const neck = ramp(x, 55, 107) * ramp(y, 224, 161)
      const tail = ramp(x, 104, 53) * ramp(y, 184, 117)
      const fore = ramp(y, 186, 234) * ramp(x, 91, 142)
      const [u, v] = turn(x - fore * reach, y + neck * lift, 146, 154, nod * neck)
      return turn(u, v, 54, 144, tip * tail)
    })
  })
}

// Move the contact point from hip to shoulder to back and onto the opposite
// shoulder. Work above the baseline to allow room for the change of support.
function settle(frame) {
  let line = 255
  while (line && !frame.data.subarray(line * 1024, (line + 1) * 1024).some((a, i) => i % 4 === 3 && a >= 128)) line--
  return place(frame, 0, line, 0, 250)
}

function roll(sit) {
  const poses = sheet('roll.png', 1312, 1199)
  const lean = cut(poses, [0, 0, 628, 555], .371, 10, 21)
  const side = cut(poses, [628, 0, 1312, 555], .36, 10, 17)
  const back = cut(poses, [0, 580, 638, 1199], .376, 5, 5)
  const right = cut(poses, [638, 580, 1312, 1199], .35, 10, 33)
  return beats(i => {
    if (i === 0) return seated(sit, sit, -6, -9, 5, 4)
    if (i === 10) return seated(sit, sit, -5, 10, -4, 7)
    if (i === 11) return sit
    const pose = [lean, lean, side, side, back, back, back, right, right][i-1]
    const angle = [13, -2, 1, -8, 10, 0, -11, 4, -11][i-1]
    const kick = [-4, 4, -8, 6, -7, 10, -9, 1, 6][i-1]
    const frame = bend(pose, (x, y) => {
      const [u, v] = turn(x, y, 128, 129, angle)
      if (pose === back) {
        const s = Math.sign(u - 115)
        const paw = ramp(v, 101, 67) * ramp(Math.abs(u - 115), 9, 37)
        const tail = ramp(u, 177, 213) * ramp(v, 136, 87)
        const [a, b] = turn(u, v + s * kick * paw * .55, 115 + s * 33, 103, s * kick * paw)
        return turn(a, b, 181, 93, kick * tail)
      }
      const hip = pose === right ? 92 : 167
      const foot = (pose === right ? ramp(u, 120, 75) : ramp(u, 122, 163)) * ramp(v, 190, 145)
      const ear = (pose === right ? ramp(u, 165, 211) : ramp(u, 97, 41)) * ramp(v, 146, 82)
      const [a, b] = turn(u, v, hip, 149, kick * foot)
      return turn(a, b, pose === right ? 173 : 78, 113, -kick * ear)
    })
    return settle(frame)
  })
}

// Both wings articulate around their shoulders, then the feet tuck up
// behind the downstroke. Only the airborne keys move off the contact line.
function flutter(sit) {
  const poses = sheet('flutter.png', 1312, 1199)
  const crouch = ground(cut(poses, [0, 0, 655, 570], .414, -16, 23))
  const up = cut(poses, [655, 0, 1312, 570], .393, 5, 4)
  // Two wing tips overlap in x on the source sheet, at different heights.
  const spread = cut(poses, [0, 570, 688, 1199], .365, -2, 3)
  const down = cut(poses, [677, 570, 1312, 1199], .38, 19, 0)
  for (let y = 0; y < 256; y++) {
    if (y > 145) spread.data.fill(0, (y * 256 + 227) * 4, (y + 1) * 1024)
    if (y < 140) down.data.fill(0, y * 1024, (y * 256 + 24) * 4)
  }
  return beats(i => {
    if (i === 0) return seated(sit, sit, -4, 0, 2, -4)
    if (i === 11) return sit
    const pose = [crouch, crouch, up, spread, down, spread, up, down, spread, crouch][i-1]
    const dy = [0, 0, 17, 17, 12, 6, -2, 3, 23, 0][i-1]
    const beat = [8, -6, -6, 3, 3, -5, -4, -5, 7, 6][i-1]
    const flex = [-5, -9, -2, 4, 2, 7, 4, -3, -7, -8][i-1]
    return bend(pose, (x, y) => {
      const h = y - dy
      const side = Math.sign(x - 128)
      const outer = Math.abs(x - 128)
      const flying = pose !== crouch
      const pivot = pose === up ? 103 : pose === crouch ? 154 : 129
      const wing = ramp(outer, 52, 89) * band(h, pivot, 54, 79)
      const paws = ramp(outer, 71, 35) * (flying ? ramp(h, 145, 184) : ramp(h, 219, 152))
      const head = ramp(outer, 94, 56) * ramp(h, 162, 115)
      const [u, v] = turn(x, h + flex * paws, 128 + side * 50, pivot, side * beat * wing)
      return turn(u, v, 128, 96, beat * .25 * head)
    })
  })
}

function sneeze() {
  const poses = sheet('sneeze.png', 1312, 1199)
  const tickle = ground(cut(poses, [0, 0, 655, 595], .403, 4, 16))
  const breath = ground(cut(poses, [655, 0, 1312, 595], .404, -1, 17))
  const sneeze = ground(cut(poses, [0, 595, 680, 1199], .373, -2, 33))
  const dazed = ground(cut(poses, [680, 595, 1312, 1199], .406, 8, 12))
  return beats(i => {
    const key = [tickle, tickle, tickle, breath, breath, breath, sneeze, sneeze, sneeze, dazed, dazed, dazed][i]
    const tip = [1, 4, 0, -3, -6, -8, 6, 1, -3, -5, 1, 0][i]
    const lift = [-1, -4, 3, -4, 0, 4, -8, -3, 4, 2, -3, 0][i]
    const twitch = [-3, 4, -6, -2, 2, 5, 11, 5, -3, -3, 2, 0][i]
    return bend(key, (x, y) => {
      const neck = ramp(y, 223, 147)
      const side = Math.sign(x - 142)
      const ear = ramp(Math.abs(x - 142), 60, 87) * ramp(y, 145, 96)
      const chest = band(x, 147, 29, 66) * band(y, 154, 23, 65)
      const [u, v] = turn(x, y + lift * neck, 146, 139, tip * neck)
      const [a, b] = turn(u, v, 142 + 55 * side, 103, side * twitch * ear)
      return [a, b + twitch * .6 * chest]
    })
  })
}

// The players hit-test every nonzero alpha. Paint a short burst onto the
// paw or chest, using the existing tail embroidery and no new coverage.
function burst(frame, sit, x, y, size, lights) {
  const layer = surface(256, 256)
  if (size) {
    const star = cut(sit, [185, 211, 222, 251], size / 36, x - size / 2, y - size / 2)
    over(layer, star, (u, v) => {
      const p = (v * 256 + u) * 4
      return ramp(star.data[p+1] - star.data[p+2], 12, 35)
    })
  }
  for (const light of lights) glint(layer, ...light)
  for (let p = 0; p < frame.data.length; p += 4) {
    if (frame.data[p+3] < 250 || !layer.data[p+3]) continue
    const a = layer.data[p+3] / 255
    for (let c = p; c < p + 3; ++c) {
      frame.data[c] = Math.round(frame.data[c] * (1 - a) + layer.data[c] * a)
    }
  }
}

export function performances(sit, blink, effects = true) {
  const five = highFive(sit)
  const sneezeKeys = sneeze()
  if (effects) {
    // Offset 5 must also work as an indefinitely held invitation.
    burst(five[6], sit, 167, 130, 32, [[186, 107, 14], [160, 86, 8], [191, 148, 8]])
    burst(five[7], sit, 160, 136, 25, [[184, 82, 13], [149, 80, 7], [199, 151, 12], [174, 111, 6]])
    burst(five[8], sit, 151, 145, 16, [[180, 73, 9], [206, 159, 7]])
    burst(five[9], sit, 0, 0, 0, [[146, 150, 5], [178, 69, 4]])
    // The sneeze sprays diagonally out from the mouth across the forelegs.
    burst(sneezeKeys[6], sit, 158, 207, 32, [[132, 197, 11], [139, 226, 8], [175, 219, 10]])
    burst(sneezeKeys[7], sit, 139, 218, 30, [[111, 201, 12], [163, 214, 14], [172, 234, 9]])
    burst(sneezeKeys[8], sit, 114, 224, 22, [[92, 205, 9], [140, 222, 10], [171, 238, 6]])
    burst(sneezeKeys[9], sit, 0, 0, 0, [[99, 233, 8], [131, 226, 5]])
  }
  return [...five, ...wash(sit, blink), ...yawn(sit), ...roll(sit), ...flutter(sit), ...sneezeKeys]
}
