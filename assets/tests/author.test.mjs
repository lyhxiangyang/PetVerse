import assert from 'node:assert/strict'
import { mkdirSync, readdirSync, readFileSync, symlinkSync, writeFileSync } from 'node:fs'
import { join } from 'node:path'
import { test } from 'node:test'
import { inspectImages } from '../tools/pack-info.mjs'
import { filenames, read, run, scratch } from './author-helpers.mjs'

test('两种模板都能离线创建独立三件套，只有一个循环基础动作', t => {
  const root = scratch(t)
  const ids = new Set()
  for (const [i, zones] of [false, false, true].entries()) {
    const dir = join(root, '样例 ' + i)
    const created = run(['new', dir, ...(zones ? ['--zones'] : [])])
    const m = read(dir)
    assert.deepEqual(created, { packId: m.packId, version: '1.0.0' })
    assert.match(m.packId, /^[0-9a-f]{8}-[0-9a-f]{4}-4[0-9a-f]{3}-[89ab][0-9a-f]{3}-[0-9a-f]{12}$/)
    ids.add(m.packId)
    assert.deepEqual(readdirSync(dir).sort(), filenames)
    const { info, atlas } = inspectImages(dir, m.cell)
    assert.deepEqual(info, { cell: 128, columns: zones ? 3 : 1, rows: 1, sha256: m.sha256 })
    assert.equal(m.baseline, 112)
    assert.equal(m.schema, 4)
    assert.equal(m.events['pose.base'], 'still')
    const still = { id: 'still', frames: [0], fps: 1, loop: true }
    if (!zones) {
      assert.deepEqual(m.events, { 'pose.base': 'still' })
      assert.deepEqual(m.actions, [still])
      assert.deepEqual(Object.keys(m).sort(), ['schema', 'packId', 'version', 'displayName', 'defaultName',
        'cell', 'columns', 'rows', 'baseline', 'sha256', 'actions', 'events'].sort())
    } else {
      assert.deepEqual(m.actions.filter(a => a.loop), [{ ...still, zones: 'front' }])
      assert.deepEqual(m.zones.front.map(z => z.part), ['top', 'bottom'])
      assert.equal(m.reactions[m.events['touch.pat'].reaction].fx, 'heart')
      assert.deepEqual(m.reactions[m.events['touch.part.top'].reaction], { clip: 'blink', fx: 'spark' })
      assert.equal(m.events['touch.part.bottom'], undefined)
      assert.deepEqual(m.defaults, { 'touch.part.bottom': 'blink' })
      assert.deepEqual(m.manual, [{ name: '闪烁', clip: 'blink' }])
      for (const [v, part] of [[.25, 'top'], [.5, undefined], [.75, 'bottom']]) {
        const area = m.zones.front.find(({ rect: [l, t, r, b] }) => l <= .5 && .5 < r && t <= v && v < b)
        assert.equal(area?.part, part)
        const pixel = 4 * (64 + v * 128 * atlas.width)
        assert.equal(atlas.data[pixel + 3], 255)
      }
    }
  }
  assert.equal(ids.size, 3)
})

test('新包拒绝覆盖已有目录、文件及链接，错误参数不落盘', t => {
  const root = scratch(t)
  const keep = join(root, 'keep'), dest = join(root, 'new'), link = join(root, 'link')
  mkdirSync(keep)
  const file = join(keep, 'note')
  writeFileSync(file, 'keep')
  symlinkSync(keep, link, 'junction')
  for (const path of [keep, file, link]) run(['new', path], /已存在/)
  for (const args of [[], ['new'], ['new', ''], ['new', '--zones'], ['new', dest, '--bad'],
    ['check'], ['clone', dest], ['action']]) {
    run(args, /author.mjs/)
  }
  assert.deepEqual(readdirSync(root).sort(), ['keep', 'link'])
  assert.equal(readFileSync(file, 'utf8'), 'keep')
})
