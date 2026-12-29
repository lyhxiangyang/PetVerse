import assert from 'node:assert/strict'
import { cut } from '../tools/layers.mjs'

// Count detached gold stars in the actual downsampled silhouette. Ignore
// very faint fringes, but keep diagonal neighbours in the same component.
function stars({ width, data }) {
  const active = new Set()
  for (let p = 0; p < data.length / 4; ++p) if (data[4 * p + 3] >= 32) active.add(p)
  let count = 0
  while (active.size) {
    const first = active.values().next().value, stack = [first]
    active.delete(first)
    let pixels = 0, gold = 0
    while (stack.length) {
      const p = stack.pop()
      const r = data[4 * p], g = data[4 * p + 1], b = data[4 * p + 2]
      if (r > 220 && g > 145 && r - b > 110 && g - b > 70) gold++
      pixels++
      for (let dy = -1; dy <= 1; dy++) for (let dx = -1; dx <= 1; dx++) {
        const next = p + dy * width + dx
        if (active.delete(next)) stack.push(next)
      }
    }
    if (pixels >= 20 && pixels <= 80 && gold >= 8) count++
  }
  return count
}

export function checkNewPoses(size, event, image) {
  const scaled = i => cut(image(i), [0, 0, 256, 256], size / 256, 0, 0)
  const boots = i => {
    const { width, data } = scaled(i)
    let count = 0, x = 0, y = 0
    for (let p = 0; p < data.length / 4; p++) {
      const r = data[4 * p], g = data[4 * p + 1], b = data[4 * p + 2]
      if (data[4 * p + 3] < 128 || r <= 140 || r <= g + 80 || r <= b + 60) continue
      count++
      x += p % width
      y += Math.floor(p / width)
    }
    assert(count >= 200, '红靴 ' + i)
    return { x: x / count, y: y / count }
  }
  const climb = event('edge.climb')
  assert.deepEqual([climb.stepFrames, climb.fps, climb.loop], [4, 12, true])
  assert.deepEqual(climb.frames, [147, 148, 149, 150, 151, 152, 153, 154])
  assert.deepEqual(event('edge.hang').frames, [145, 144, 145, 146])
  assert.deepEqual(new Set(event('edge.peek').frames), new Set([141, 142, 143]))
  for (let i = 141; i <= 155; i++) {
    const { data, width } = scaled(i)
    const contact = (x, y) => data[4 * (y * width + x) + 3] >= 128
    const top = i >= 144 && i <= 146
    const points = Array.from({ length: size }, (_, n) => n)
    assert.equal(points.some(n => contact(0, n)), !top && i !== 155, '左边 ' + i)
    assert.equal(points.some(n => contact(n, 0)), top, '顶边 ' + i)
    assert(!points.some(n => contact(size - 1, n) || contact(n, size - 1)), '右下边 ' + i)
  }
  const [left, middle, right] = [144, 145, 146].map(boots)
  assert(left.x + 7 < middle.x && middle.x + 7 < right.x)
  assert.deepEqual(event('idle.roll').frames.slice(1, 7), [157, 158, 159, 160, 161, 162])
  assert.equal(event('answer.roll'), event('idle.roll'))
  assert(boots(158).x > .75 * size && boots(160).y < .4 * size && boots(161).x < .25 * size)
  assert.deepEqual(event('answer.surprise').frames.slice(1, 4), [166, 167, 168])
  assert.deepEqual(event('answer.spark').frames.slice(0, 3), [169, 170, 171])
  assert.deepEqual(event('answer.hop').frames.slice(1, 5), [172, 173, 172, 174])
  assert(boots(172).y - boots(173).y > 10)
  assert.deepEqual(Array.from({ length: 9 }, (_, i) => stars(scaled(166 + i))), [0, 3, 0, 0, 1, 0, 1, 1, 1])
}
