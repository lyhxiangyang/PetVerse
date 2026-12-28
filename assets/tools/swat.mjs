import { bend, ground, ramp, sheet } from './layers.mjs'
import { place, stitch } from './motion.mjs'
import { tile } from './png.mjs'

// 4–7 四张独立原画。支撑爪压住地面，另一只爪先曲起再向前下方拨。
// 轻拨定格用 6，肉垫伸到最远，爪尖与地面之间留一道空隙。
export function swat() {
  const poses = sheet('swat.png', 512, 512, true)
  const [watch, lift, tap, fold] = [0, 1, 2, 3].map(i => tile(poses, i))
  const raised = stitch(lift, place(lift, 19, 2, 0, 0), (x, y) => {
    const chin = 209 - .0053 * Math.max(x - 170, 0) ** 2
    return ramp(x, 144, 161) * ramp(y, chin - 1, chin + 1)
  })
  const extended = bend(tap, (x, y) => {
    const wrist = ramp(x, 169, 224) * ramp(y, 194, 210)
    const toes = ramp(y, 200, 233) * ramp(x, 168, 142)
    return [x - 7 * toes * ramp(x, 79, 104), y + 11 * wrist - 5 * toes]
  })
  return [ground(watch), ground(raised), ground(extended, 6), ground(fold)]
}
