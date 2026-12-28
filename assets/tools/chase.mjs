// 逗猫棒的目标在画外。这里只画朝右的星月，整体位移和镜像交给核心与客户端。
import { band, bend, ground, ramp, sheet, turn } from './layers.mjs'
import { over, place, stitch } from './motion.mjs'
import { surface, tile } from './png.mjs'

function keys(file) {
  const poses = sheet(file, 512, 512, true)
  return [0, 1, 2, 3].map(i => tile(poses, i))
}

// 4–7 四张独立原画。支撑爪压住地面，另一只爪先曲起再向前下方拨。
// 轻拨定格用 6，肉垫伸到最远，爪尖与地面之间留一道空隙。
export function swat() {
  const [watch, lift, tap, fold] = keys('swat.png')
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

// 压低脖子时，肩胛后的绒毛随之拱起。用原画上的背毛衬在翼根后面，
// 翼缘、脸颊、耳朵和前爪保持各自的轮廓。
function shoulder(pose, x, y, width, height, lift, dx = 0, fur = pose) {
  const back = surface(256, 256)
  over(back, place(fur, 0, lift, dx, 0), (u, v) =>
    ramp(Math.hypot((u - x) / width, (v - y) / height), 1, .89), .91)
  over(back, pose)
  return back
}

function crouch(pose, hip, press) {
  const loaded = bend(pose, (x, y) => {
    const rump = ramp(x, 137, 69) * ramp(y, 219, 165)
    const neck = ramp(x, 73, 138) * ramp(y, 234, 190)
    const tail = ramp(x, 113, 78) * ramp(y, 140, 98)
    const [u, v] = turn(x + (press ? 4 : -3) * rump,
      y + (press ? 9 : -2) * rump + (press ? 8 : 14) * neck, 173, 189, (press ? 1 : -3) * neck)
    return turn(u, v, 63, 119, (press ? -9 : 7) * tail)
  })
  return shoulder(loaded, 121, 133, 58, 34, 80, 28, hip)
}

// 前爪张开、向上捞、合拢。远爪从肘向上转，近爪绕肩展开，
// 后腿蹬直后向腹部收，尾巴比身体迟一拍。
function spread(pose, reach, open, kick, sweep) {
  // 远爪在脸颊后方，单独裁开旋转，避免把脸和肉垫一起拉长。
  const arm = surface(256, 256)
  const far = (x, y) => {
    const cheek = Math.max(195, 215 - .014 * Math.max(y - 88, 0) ** 2)
    return ramp(x, cheek - 1, cheek + 1) * ramp(y, 147, 133)
  }
  over(arm, pose, far)
  const out = place(arm, 196, 122, 196, 122, reach)
  over(out, pose, (x, y) => 1 - far(x, y) * (1 - ramp(y, 120, 130) * ramp(x, 204, 197)))
  return bend(out, (x, y) => {
    const near = band(x, 133, 14, 31) * band(y, 127, 13, 30)
    const hind = ramp(x, 163, 113) * ramp(y, 164, 216)
    const tail = ramp(x, 100, 61) * ramp(y, 174, 131)
    const [a, b] = turn(x, y, 161, 147, open * near)
    const [h, k] = turn(a, b, 115, 181, kick * hind)
    return turn(h, k, 65, 145, sweep * tail)
  })
}

export function chase(sit) {
  const [spring, bow, push, land] = keys('brace.png')
  const [lift, close, reach, miss] = keys('jump.png')
  const [look, lean, squash, settle] = keys('turn.png')
  const brace = ground(bow)
  // 扭头和坐回去时固定正坐的后脚与尾星。
  const seated = pose => stitch(sit, pose, (x, y) => ramp(y, 194, 171))
  return [
    seated(look), ground(lean),
    crouch(brace, spring, false), crouch(place(brace, 0, 8, 0, 0), spring, true),
    shoulder(spring, 98, 129, 21, 22, 25),
    shoulder(push, 107, 157, 20, 23, 33),
    shoulder(lift, 101, 144, 20, 18, 14),
    spread(reach, 0, -8, -2, -2),
    spread(reach, -9, -1, 0, 0),
    spread(reach, -21, 8, 4, 5),
    close,
    shoulder(miss, 97, 141, 21, 39, 19),
    shoulder(land, 98, 146, 18, 18, 17),
    ground(squash), seated(settle), sit
  ]
}
