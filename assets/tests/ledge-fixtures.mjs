import { mkdirSync, writeFileSync } from 'node:fs'
import { join } from 'node:path'
import { geometry } from '../tools/geometry.mjs'

// Deliberately left-facing with a different baseline, clip order, names and
// physical layout. There is no walk, lift, invite or autonomous idle action.
export const limits = {
  'ledge.hide': [300, 600], 'ledge.reveal': [300, 600], 'ledge.balance': [300, 600],
  'ledge.fish': [800, 1400], 'ledge.nap': [800, 1400], 'corner.nest': [800, 1400],
  'cross.point': [300, 600], 'cross.ready': [420, 420], 'cross.air': [300, 450], 'cross.land': [350, 350]
}
export const keys = Object.keys(limits)
export const bridge = keys.slice(-3)

export function swatches(dir, selected = keys) {
  const layout = { cell: 128, columns: 3, rows: 1, baseline: 112 }
  const { files, sha256 } = geometry(layout)
  const m = {
    schema: 6, packId: 'e308a12e-9ef3-435d-836a-7833584d52cc',
    defaultName: '折纸', displayName: '折纸', version: '1.0.0', facing: 'left',
    ...layout, sha256, cellMap: [0, 2, 1, 2],
    actions: [{ id: 'paper', frames: [0], fps: 1, loop: true }], events: { 'pose.base': 'paper' }
  }
  for (const key of selected.toReversed()) {
    const id = 'fold' + keys.indexOf(key)
    m.actions.push({ id, frames: [1, 2], ms: [40, limits[key][0] - 40], reduced: 0 })
    m.events[key] = id
  }
  mkdirSync(dir)
  for (const [name, bytes] of Object.entries(files)) writeFileSync(join(dir, name), bytes)
  writeFileSync(join(dir, 'manifest.json'), JSON.stringify(m))
  return m
}
