// Check the raw production parser and the author CLI together. Every rejection
// must leave the clone path uncreated, including malformed secondary choices.
import assert from 'node:assert/strict'
import { existsSync, writeFileSync } from 'node:fs'
import { join } from 'node:path'
import { test } from 'node:test'
import { bindings } from '../../tools/native-pack.mjs'
import { read, run, scratch } from './author-helpers.mjs'

function fixture(t) {
  const dir = scratch(t)
  const src = join(dir, 'source'), dest = join(dir, 'unused')
  run(['new', src, '--zones'])
  const save = m => writeFileSync(join(src, 'manifest.json'), JSON.stringify(m))
  function reject(m, change, error = /manifest\.json \(-6\)/) {
    const bad = structuredClone(m)
    change(bad)
    save(bad)
    run(['clone', src, dest], error)
    assert(!existsSync(dest))
  }
  function check(m, hints = []) {
    save(m)
    assert.deepEqual(run(['check', src])[0].hints, hints)
    return bindings(m)
  }
  return { src, dest, m: read(src), check, reject }
}

for (const kind of ['fly', 'hop']) {
  test('作者工具验证 roam.' + kind + ' 三段直绑、时长边界与用途，另组可缺', t => {
    const { m, check, reject } = fixture(t)
    const [ready, up, down] = ['ready', 'up', 'down'].map(phase => 'roam.' + kind + '.' + phase)
    m.actions.push(
      { id: 'wind', frames: [2, 1], ms: [270, 350] },
      { id: 'float', frames: [1, 0], fps: 8, loop: true },
      { id: 'arrive', frames: [0, 2], ms: [40, 1960] }
    )
    Object.assign(m.events, { [ready]: 'wind', [up]: 'float', [down]: 'arrive' })
    m.transitions = { path: [1], poses: { front: 0, side: 1 } }
    check(m)
    for (const key of [ready, up, down]) {
      reject(m, x => delete x.events[key])
      reject(m, x => {
        for (const other of [ready, up, down]) if (other !== key) delete x.events[other]
      })
      reject(m, x => { x.events[key] = 'missing' }, /manifest\.json \(-5\)/)
      reject(m, x => { x.defaults[key] = x.events[key] })
      reject(m, x => {
        x.reactions.redirect = { clip: x.events[key], fx: 'none' }
        x.events[key] = { reaction: 'redirect' }
      })
      reject(m, x => { x.events[key] = [x.events[key]] })
      reject(m, x => { x.actions.find(a => a.id === x.events[key]).loop = key !== up })
      reject(m, x => { x.actions.find(a => a.id === x.events[key]).autoJoin = { limit: 1, fps: 60 } })
    }
    for (const ms of [619, 621, 940]) reject(m, x => { x.actions[3].ms[1] = ms - 270 })
    reject(m, x => { x.actions[4].stepFrames = 2 })
    reject(m, x => { x.actions[4].gait = { startOrder: [0, 1] } })
    reject(m, x => { x.actions[5].acceptWindowMs = [500, 1500] })
    reject(m, x => { x.actions[5].ms[1]++ })
    reject(m, x => { x.events[down] = { reaction: 'shine' } })
    m.actions[5].ms = [40, 40]
    check(m)
  })
}

test('九项自主变体保留作者顺序，四个玩耍事件合计八段，隐藏默认仍校验', t => {
  const { src, dest, m, check, reject } = fixture(t)
  const ids = Array.from({ length: 9 }, (_, i) => 'show' + i)
  m.actions.push(...ids.map(id => ({ id, frames: [2, 0], ms: [50, 50] })))
  m.reactions.neutral = { clip: 'tap', fx: 'none' }
  m.events['idle.look'] = { reaction: 'neutral' }
  m.events['idle.wave'] = ids.slice(5, 8)
  m.events['idle.roll'] = [ids[4]]
  m.events['idle.hop'] = ids.slice(2, 4)
  m.events['idle.play'] = [ids[1], ids[0]]
  m.defaults['idle.play'] = 'tap' // shadowed, so doesn't duplicate the live look
  m.manual.push({ name: '复演', clip: ids[0] })
  const { event, variants, autonomy } = check(m, ['actions[11] 没有生效的绑定'])
  assert.equal(event('idle.play').id, ids[1])
  assert.deepEqual(variants('idle.play').map(a => a.id), [ids[1], ids[0]])
  assert.deepEqual(variants('idle.wave').map(a => a.id), ids.slice(5, 8))
  assert.deepEqual(autonomy.map(a => a.id), ['tap', ids[1], ids[0], ...ids.slice(2, 8)])
  const badRef = /manifest\.json \(-5\)/
  reject(m, x => { x.defaults['idle.play'] = 'missing' }, badRef)
  reject(m, x => { x.defaults['idle.play'] = 'still' })
  reject(m, x => { x.defaults['idle.look'] = ['blink'] })
  reject(m, x => { x.events['idle.look'] = { reaction: 'love' } })
  reject(m, x => { x.events['idle.hop'].push('absent') }, badRef)
  const limit = /manifest\.json \(-4\)/
  reject(m, x => { x.events['idle.wave'].push(ids[8]) }, limit)
  reject(m, x => { x.events['idle.roll'] = [ids[2]] })
  reject(m, x => { x.events['idle.tidy'] = ['tap'] })
  reject(m, x => { x.defaults['idle.rest'] = ids[6] })
  reject(m, x => { x.events['idle.stretch'] = ['blink', 'blink'] })
  reject(m, x => { x.events['idle.surprise'] = ['blink', 'still'] })
  for (const value of [[], ids]) reject(m, x => { x.events['idle.look'] = value }, limit)
  reject(m, x => { x.events['idle.look'] = [null] }, /manifest\.json \(-2\)/)
  for (const value of [[{ reaction: 'neutral' }], ['blink', { clip: 'tap' }], [0]]) {
    reject(m, x => { x.events['idle.look'] = value })
  }
  for (const key of ['answer.look', 'chat.greet', 'touch.pat', 'pose.base', 'ride.stop']) {
    reject(m, x => { x.events[key] = [key === 'pose.base' ? 'still' : 'tap'] })
  }
  delete m.actions[0].zones
  m.actions.find(a => a.id === ids[7]).zones = 'front'
  // Only a non-first variant can expose the two touch parts.
  check(m, ['actions[11] 没有生效的绑定'])
  reject(m, x => {
    x.defaults['idle.wave'] = ids[7]
    x.events['idle.wave'].pop()
  }, /manifest\.json \(-5\).*unreachable touch part/)
  m.events['idle.look'] = ['tap']
  for (const name of ['rest', 'tidy', 'stretch', 'surprise']) {
    const key = 'idle.' + name
    m.events[key] = [ids[8]]
    check(m)
    delete m.events[key]
  }
  m.events['idle.look'] = ids.slice(8)
  m.events['idle.rest'] = 'tap'
  check(m)
  const { packId } = run(['clone', src, dest])
  assert.deepEqual(read(dest), { ...m, packId })
})
