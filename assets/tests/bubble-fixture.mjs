import { mkdirSync, writeFileSync } from 'node:fs'
import { join } from 'node:path'
import { geometry } from '../tools/geometry.mjs'

// Left-facing paper boat. No walk, flight, cross, menu, touch or echo.
// Both outcomes reuse the resting cell. Their reduced poses are separate.
export function boat(dir) {
  const layout = { cell: 128, columns: 3, rows: 3, baseline: 112 }
  const { files, sha256 } = geometry(layout)
  const m = {
    schema: 7, packId: 'cc61ca40-d846-4e13-bd20-c97069cef1f7', version: '1.0.0',
    defaultName: '纸舟', displayName: '纸舟', facing: 'left', ...layout, sha256,
    cellMap: [0, 2, 1, 5, 3, 4, 8, 2, 5],
    actions: [
      { id: 'sink', frames: [3, 4, 0], ms: [120, 80, 100], reduced: 6 },
      { id: 'rest', frames: [0], fps: 1, loop: true },
      { id: 'sail', frames: [1, 2, 0], ms: [80, 220, 1500], reduced: 5, mirror: 'follow' }
    ],
    events: { 'pose.base': 'rest', 'bubble.pop': 'sink', 'bubble.lift': 'sail' }
  }
  mkdirSync(dir)
  for (const [name, bytes] of Object.entries(files)) writeFileSync(join(dir, name), bytes)
  writeFileSync(join(dir, 'manifest.json'), JSON.stringify(m))
  return m
}

export function withoutBubbles(m) {
  const copy = structuredClone(m)
  delete copy.events['bubble.lift']
  delete copy.events['bubble.pop']
  return copy
}
