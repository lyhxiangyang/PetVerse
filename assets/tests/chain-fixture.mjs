import { mkdirSync, writeFileSync } from 'node:fs'
import { join } from 'node:path'
import { geometry } from '../tools/geometry.mjs'

// All three parts share one real action. The anchor is on the *second*
// heel's inclusive right edge. 1 - (1 - .288) > .288 in binary64.
export function paper(dir) {
  const layout = { cell: 128, columns: 3, rows: 3, baseline: 112 }
  const { files, sha256 } = geometry(layout)
  const m = {
    schema: 7, packId: 'aa40b9f9-7c63-4449-86ab-76995dd19232', version: '1.0.0',
    displayName: '左折纸', defaultName: '折纸', facing: 'left', ...layout, sha256,
    cellMap: [0, 2, 1, 4, 3, 6, 5, 8, 7, 4],
    actions: [
      { id: 'unfold', frames: [3, 4, 0], ms: [60, 80, 410], reduced: 5 },
      { id: 'paper', frames: [0, 1], fps: 4, reduced: 2, loop: true, zones: 'front' },
      { id: 'press', frames: [1, 0], fps: 5, reduced: 1 },
      { id: 'turn', frames: [6, 7, 0], ms: [180, 220, 1400], reduced: 8 }
    ],
    zones: { front: [
      { part: 'ear', rect: [.2, .2, .41, .43] },
      { part: 'bell', rect: [.6, .2, .81, .43] },
      { part: 'heel', rect: [.55, .6, .75, .8] },
      { part: 'heel', rect: [.2, .6, .288, .8], closed: [true, true, true, false] }
    ] },
    reactions: { shine: { clip: 'press', fx: 'spark' }, love: { clip: 'press', fx: 'heart' } },
    events: {
      'pose.base': 'paper', 'touch.part.ear': { reaction: 'shine' }, 'touch.part.bell': 'press',
      'touch.part.heel': { reaction: 'love' }, 'chain.pair': 'unfold', 'chain.repeat': 'turn'
    },
    chains: [
      { from: 'ear', to: 'heel', mark: 'ring', at: [.288, .7] },
      { from: 'bell', to: 'ear', mark: 'drop', at: [.31, .3] },
      { from: 'heel', to: 'heel', mark: 'star', at: [.288, .7] }
    ]
  }
  mkdirSync(dir)
  for (const [name, bytes] of Object.entries(files)) writeFileSync(join(dir, name), bytes)
  writeFileSync(join(dir, 'manifest.json'), JSON.stringify(m))
  return m
}

export function withoutChains(m) {
  const copy = structuredClone(m)
  delete copy.chains
  delete copy.events['chain.pair']
  delete copy.events['chain.repeat']
  return copy
}
