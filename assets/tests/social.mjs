import assert from 'node:assert/strict'
import { execFileSync, spawnSync } from 'node:child_process'
import { copyFileSync, existsSync, readFileSync, writeFileSync } from 'node:fs'
import { join } from 'node:path'
import { test } from 'node:test'
import { fileURLToPath } from 'node:url'
import { speech } from '../../tools/native-pack.mjs'
import { runner, scratch } from './author-helpers.mjs'
import { daily } from './daily.mjs'
import { idleVariants } from './idle-variants.mjs'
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

const python = process.platform === 'win32' ? 'python' : 'python3'
const seedScript = fileURLToPath(new URL('./seed-ledge.py', import.meta.url))

function rejectSeed(cwd, reason) {
  const result = spawnSync(python, ['-IB', seedScript], { cwd, timeout: 15000, encoding: 'utf8' })
  assert.ifError(result.error)
  assert.equal(result.status, 1)
  assert.match(result.stderr, reason)
  assert(!existsSync(join(cwd, 'seed-1.sqlite3')))
}

test('合成档只接受 PV18 v5，旧版与未知版本拒绝播种、读取身份和打开，原字节保留', t => {
  const bytes = readFileSync(new URL('../qingya/manifest.json', import.meta.url))
  const cwd = scratch(t), replay = runner(t, 'social', cwd)
  assert.deepEqual(replay(bytes, 96, 0, 0, 0, 0, -366), [])
  const file = join(cwd, 'initial.sqlite3'), initial = readFileSync(file)
  // SQLite stores the user version and application ID in the closed file header.
  assert.equal(initial.toString('ascii', 68, 72), 'PV18')
  assert.equal(initial.readUInt32BE(60), 5)
  for (const [marker, schema] of [
    ['PV14', 4], ['PV15', 4], ['PV16', 4], ['PV17', 3], ['PV17', 4], ['PV17', 5],
    ['PV18', 4], ['PV18', 6], ['PV19', 5], ['\0\0\0\0', 5],
  ]) {
    const old = Buffer.from(initial)
    old.write(marker, 68, 'ascii')
    old.writeUInt32BE(schema, 60)
    writeFileSync(file, old)
    rejectSeed(cwd, /Expected PV18 SINGLE v5/)
    assert.deepEqual(replay(bytes, 96, 0, 0, 0, 'old', 0), [])
    assert(readFileSync(file).equals(old))
  }
})

test('播种仅接受初次领养，拒绝缺行、旧修订、记忆和待结算行，不重置原档', t => {
  const bytes = readFileSync(new URL('../starmoon/manifest.json', import.meta.url))
  const cwd = scratch(t), replay = runner(t, 'social', cwd)
  assert.deepEqual(replay(bytes, 96, 0, 0, 0, 0, -366), [])
  const file = join(cwd, 'initial.sqlite3'), initial = readFileSync(file)
  for (const statement of [
    'DELETE FROM pet_desktop',
    'UPDATE pet_desktop SET revision=1',
    'UPDATE pet_desktop SET stars=1',
    'UPDATE pet_desktop SET revision=1, options=31, calm=1, correction=2',
    'UPDATE pet_desktop SET revision=1, gift=3, due_ms=1704099601000',
    'UPDATE app_state SET epoch=2',
  ]) {
    writeFileSync(file, initial)
    execFileSync(python, ['-IB', '-c', 'import sqlite3,sys\n' +
      'with sqlite3.connect("initial.sqlite3") as db: db.execute(sys.argv[1])', statement], { cwd, timeout: 15000 })
    const changed = readFileSync(file)
    assert(!initial.equals(changed))
    rejectSeed(cwd, /Expected one fresh pet_desktop row/)
    assert(readFileSync(file).equals(changed))
  }
})

for (const name of ['starmoon', 'qingya']) {
  function session(t) {
    const art = loadArt(fileURLToPath(new URL('../' + name, import.meta.url)))
    const { bytes } = art
    const cwd = scratch(t), replay = runner(t, 'social', cwd)
    assert.deepEqual(replay(bytes, 96, 0, 0, 0, 0, -366), [])
    execFileSync(python, ['-IB', seedScript], { cwd, timeout: 15000 })
    return { art, cwd, replay }
  }

  test(name + ' 真库初次落地、十分钟自主日常、聊天与移动逐项连续两拍', t => {
    const { art, cwd, replay } = session(t)
    daily(art, cwd, replay)
  })

  if (name === 'qingya') test('晴芽真库无输入六项轮换、放稳五分钟与站姿衔接，按实际动作号核对双时钟原格', t => {
    idleVariants(session(t))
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
