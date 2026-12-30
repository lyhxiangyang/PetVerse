import assert from 'node:assert/strict'
import { execFileSync } from 'node:child_process'
import { copyFileSync } from 'node:fs'
import { join } from 'node:path'
import { test } from 'node:test'
import { fileURLToPath } from 'node:url'
import { speech } from '../../tools/native-pack.mjs'
import { runner, scratch } from './author-helpers.mjs'
import { daily } from './daily.mjs'
import { checkShow, loadArt } from './show-frames.mjs'

// Synthetic calendar and closed first-adoption seeds from the original
// 0.13 profile replay. Each line competes against the full 36-line book.
// [B number, semantic event, seed, displacement in days from 09:00 UTC].
const invites = [
  [7, 1401, 19, 11], [8, 1402, 19, 18], [9, 1403, 4, 5], [11, 1401, 19, 64],
  [19, 1404, 4, 1], [20, 1405, 4, 14], [21, 1406, 4, 26], [22, 1407, 4, 6],
  [23, 1408, 19, 0], [25, 1409, 4, 21], [26, 1404, 4, 57], [27, 1403, 4, 2],
  [28, 1410, 4, 132], [29, 1411, 19, 1], [30, 1402, 4, 27], [35, 1412, 11, 8]
]

for (const name of ['starmoon', 'qingya']) {
  function session(t) {
    const art = loadArt(fileURLToPath(new URL('../' + name, import.meta.url)))
    const { bytes } = art
    const cwd = scratch(t), replay = runner(t, 'social', cwd)
    assert.deepEqual(replay(bytes, 96, 0, 0, 0, 0, -366), [])
    const python = process.platform === 'win32' ? 'python' : 'python3'
    const seedScript = fileURLToPath(new URL('./seed-ledge.py', import.meta.url))
    execFileSync(python, ['-IB', seedScript], { cwd, timeout: 15000 })
    return { art, cwd, replay }
  }

  test(name + ' 真库初次落地、十分钟自主日常、聊天与移动逐项连续两拍', t => {
    const { art, cwd, replay } = session(t)
    daily(art, cwd, replay)
  })

  test(name + ' 真档案双向重逢、十六条真实邀请和十二种回应，核对逐拍、减弱与禁止补播', t => {
    const { art, cwd, replay } = session(t)
    const { m, bytes } = art
    const action = event => m.actions.find(a => a.id === m.events[event])
    const lines = speech().proactive.lines.filter(line => line.invite)
    assert.deepEqual(lines.map(line => Number(line.id.slice(1))), invites.map(([id]) => id))
    assert.equal(new Set(invites.map(([, event]) => event)).size, 12)

    for (const size of [96, 104]) for (const flip of [0, 1]) for (const cadence of [0, 60]) {
      const run = (seed, line, day, reduced) => {
        copyFileSync(join(cwd, 'seed-' + seed + '.sqlite3'), join(cwd, 'trial.sqlite3'))
        return replay(bytes, size, cadence, flip, reduced, line, day)
      }
      for (const [mind, seed] of [1, 4].entries()) {
        const clip = action(mind ? 'reunion.play' : 'reunion.calm')
        const rows = run(seed, 1, -366, 0)
        checkShow(art, rows, 'reunion', 1019 + mind, clip, size, flip, false, cadence)
        assert.deepEqual(rows, [])
        assert.deepEqual(run(seed, 1, -366, 1), [['quiet', mind]])
        const external = structuredClone(m)
        external.manual.push({ name: '静帧', clip: clip.id })
        const preview = replay(external, size, cadence, flip, 1, -1, 0)
        checkShow(art, preview, 'static', 1018, clip, size, flip, true, cadence)
        assert.deepEqual(preview, [])
      }
      for (const [i, [id, code, initial, day]] of invites.entries()) {
        // Free movement during B35's 45-minute pre-roll changes facing.
        const [seed, date] = id === 35 && !flip ? (size === 96 ? [1, 14] : [18, -1]) : [initial, day]
        const clip = action(lines[i].invite.event)
        for (const reduced of [0, 1]) {
          const rows = run(seed, id, date, reduced)
          assert.deepEqual(rows.shift(), ['yes', id, code])
          checkShow(art, rows, 'answer', code, clip, size, flip, reduced, cadence)
          assert.deepEqual(rows, [])
        }
      }
    }
  })
}
