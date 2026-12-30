// Independent of the sheet builders. Only these four existing clips and
// three bindings changed. Verify their replacements before hashing the
// original 0.12/0.13 prefixes, including otherwise-unused fields and order.
import assert from 'node:assert/strict'
import { createHash } from 'node:crypto'
import { starId } from '../../tools/native-pack.mjs'
import { physical } from './qingya.mjs'

const star = [
  [81, 'chain.pair', [113, 259, 100, 95], [160, 650, 200, 110], 259],
  [82, 'chain.repeat', [150, 260, 152, 136, 95], [120, 520, 160, 220, 100], 260],
  [83, 'reunion.calm', [136, 100, 136, 160, 162, 164, 167, 169, 95], [140, 340, 130, 130, 100, 230, 180, 130, 120], 100],
  [84, 'reunion.play', [137, 139, 138, 184, 185, 186, 187, 188, 189, 190, 191, 192, 193, 194],
    [100, 165, 85, 55, 55, 60, 55, 55, 55, 55, 55, 55, 65, 85], 139]
]
const rain = [
  [93, 'chain.pair', [202, 203, 204, 7, 6], [175, 215, 530, 140, 110], 204],
  [94, 'chain.repeat', [205, 206, 207, 4, 5, 6], [170, 390, 275, 90, 90, 115], 206],
  [95, 'reunion.play', [78, 209, 79, 80, 79, 6], [145, 310, 140, 185, 125, 95], 209],
  [50, 'reunion.calm', [78, 47, 208, 47, 6], [170, 220, 520, 250, 140], 208],
  [69, 'answer.cozy', [81, 139, 210, 139, 6], [190, 310, 570, 215, 170], 210],
  [72, 'answer.look', [140, 211, 212, 211, 102, 6], [200, 325, 380, 135, 130, 110], 212],
  [73, 'answer.tap', [4, 3, 213, 3, 213, 4, 5, 6], [95, 125, 260, 115, 270, 95, 90, 105], 213]
]
const previous = [
  [50, [78, 81, 82, 6], [240, 330, 520, 210], 82],
  [69, [81, 139, 82, 6], [235, 720, 340, 160], 139],
  [72, [102, 140, 102, 6], [250, 620, 265, 145], 140],
  [73, [140, 102, 103, 6], [420, 215, 360, 160], 103]
]
const sum = ms => ms.reduce((a, b) => a + b, 0)

export function auditChanges(m) {
  const feather = m.packId === starId
  const rules = feather ? [
    ['wing', 'paw', 'feather', 95, 223], ['paw', 'paw', 'star', 95, 223]
  ] : [
    ['umbrella', 'sprout', 'drop', 128.5, 80.5], ['boots', 'boots', 'ripple', 127.5, 227.5]
  ]
  assert.deepEqual(m.chains, rules.map(([from, to, mark, x, y]) => ({ from, to, mark, at: [x / 256, y / 256] })))
  assert.deepEqual(Object.keys(m.events).slice(100), ['chain.pair', 'chain.repeat', 'bubble.lift', 'bubble.pop'])
  for (const [code, id, frames, ms, reduced] of feather ? star : rain) {
    assert.equal(m.events[id], id)
    assert.deepEqual(m.actions[code - 1], { id, frames, ms, reduced })
    if (id.startsWith('chain.')) {
      assert(sum(ms) >= 550 && sum(ms) <= 1800 && ms[0] >= 60 && ms[0] <= 180 && ms[1] >= 80)
      assert.notEqual(physical(m, frames[0]), physical(m, frames[1]))
    }
  }

  const actions = m.actions.slice(0, feather ? 80 : 92)
  const events = Object.fromEntries(Object.entries(m.events).slice(0, 100))
  if (feather) {
    events['reunion.calm'] = 'idle.yawn'
    events['reunion.play'] = 'h.flutter'
  } else {
    events['reunion.play'] = 'wave'
    for (const [code, frames, ms, reduced] of previous) {
      const clip = actions[code - 1]
      assert.equal(sum(clip.ms), sum(ms), clip.id)
      actions[code - 1] = { id: clip.id, frames, ms, reduced }
    }
  }
  const reference = [actions, events, m.zones, m.reactions, m.defaults, m.manual, m.transitions]
  assert.equal(createHash('sha256').update(JSON.stringify(reference)).digest('hex'), feather
    ? 'd91749e64de47cb3b5fee78174342a03adf96d51388c728147c13d541a63f2bf'
    : '911dfbca58a1b2bdddc7a8fd18ff0cbd8ee7d6fb5b5e2deb380652606db11cc2', '0.13 动作、事件顺序及绑定')
  return { actions, events }
}
