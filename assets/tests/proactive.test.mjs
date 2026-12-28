import assert from 'node:assert/strict'
import { createHash } from 'node:crypto'
import { readFileSync } from 'node:fs'
import { test } from 'node:test'

// 星月的内容约定。别的 schema 3 包可以缺省整库、只用部分编号或另配样式。
const bytes = readFileSync(new URL('../starmoon/manifest.json', import.meta.url))
const { schema, help, proactive, actions, events } = JSON.parse(bytes)
const lines = proactive.lines
const ids = Array.from({ length: 36 }, (_, i) => 'B' + String(i + 1).padStart(2, '0'))
const byId = new Map(lines.map(line => [line.id, line]))

test('星月主动交流 v1 按稳定编号分配六款气泡和七个话题，保留时段与阶段限制', () => {
  assert.equal(schema, 3)
  assert(bytes.length <= 1024 * 1024)
  assert.deepEqual(Object.keys(proactive).sort(), ['lines', 'version'])
  assert.equal(proactive.version, 1)
  assert.deepEqual(lines.map(line => line.id).sort(), ids)
  const groups = [
    ['cloud', 'daily'], ['ears', 'affection'], ['night', 'night'],
    ['note', 'secret'], ['burst', 'surprise'], ['mist', 'quiet']
  ]
  const time = { B01: 'evening', B02: 'morning', B34: 'evening' }
  const days = { B25: 91, B27: 366, B29: 91, B30: 366 }
  const sit = ['B04', 'B07', 'B08', 'B11', 'B22', 'B32', 'B34']
  const loaf = ['B05', 'B10', 'B12', 'B15', 'B18', 'B24', 'B31']
  const mind = { B06: 'calm', B09: 'play', B12: 'calm', B23: 'calm' }
  for (const [index, id] of ids.entries()) {
    const [bubble, group] = groups[Math.floor(index / 6)]
    const topic = id === 'B35' || id === 'B36' ? 'break' : group
    const when = topic === 'night' || topic === 'break' ? topic : time[id] ?? 'settled'
    const expected = { id, topic, bubble, when, minDay: days[id] ?? 1 }
    if (sit.includes(id)) expected.pose = 'sit'
    if (loaf.includes(id)) expected.pose = 'loaf'
    if (mind[id]) expected.mind = mind[id]
    const { text, invite, example, ...conditions } = byId.get(id)
    assert.deepEqual(conditions, expected, id)
    if (conditions.pose) assert.ok(events['pose.' + conditions.pose], id)
  }
})

test('每款只有一条标明的首日示例，不占用休息话题', () => {
  const examples = lines.filter(line => 'example' in line)
  assert.equal(examples.length, 6)
  for (const line of examples) {
    assert.equal(line.example, true, line.id)
    assert.equal(line.minDay, 1, line.id)
    assert.notEqual(line.when, 'break', line.id)
  }
  assert.deepEqual(Object.fromEntries(examples.map(line => [line.bubble, line.id])), {
    note: 'B19', ears: 'B07', cloud: 'B03', burst: 'B26', night: 'B13', mist: 'B33'
  })
  assert(Buffer.byteLength(help) <= 2047)
  for (const phrase of ['主动交流', '默认关闭', '看看示例', '互动后', '距上次输入', '不记录、不上传', '系统专注', '保持静音']) {
    assert(help.includes(phrase), phrase)
  }
})

test('二十句独白不带选项，十六条邀请只绑定十二段真实原地动作', () => {
  const clips = {
    B07: 'touch.pat', B08: 'idle.wash', B09: 'h.flutter', B11: 'touch.pat',
    B19: 'h.starplay', B20: 'idle.look', B21: 'touch.swat', B22: 'touch.hover', B23: 'idle.rest',
    B25: 'h.sneeze', B26: 'h.starplay', B27: 'h.flutter', B28: 'h.pounce', B29: 'play.roll',
    B30: 'idle.wash', B35: 'idle.yawn'
  }
  const invitations = lines.filter(line => 'invite' in line)
  assert.deepEqual(invitations.map(line => line.id).sort(), Object.keys(clips))
  assert.equal(new Set(invitations.map(line => line.invite.clip)).size, 12)
  // 按事件实际绑定排除，即使换了动作名或清单顺序也不能借到位移或接掌。
  const unavailable = new Set(Object.entries(events)
    .filter(([event]) => /^(?:travel\.|drag\.|air\.|edge\.|invite\.|land$)/.test(event))
    .map(([, id]) => id))
  for (const { id, invite } of invitations) {
    assert.deepEqual(Object.keys(invite).sort(), ['accept', 'clip', 'later', 'reply'], id)
    assert.notEqual(invite.accept, invite.later, id)
    assert.equal(invite.clip, clips[id], id)
    const action = actions.find(a => a.id === invite.clip)
    assert(action && !action.loop && !unavailable.has(action.id), id)
    const duration = action.ms ? action.ms.reduce((sum, ms) => sum + ms, 0) :
      Math.ceil(1000 * action.frames.length / action.fps)
    assert(duration > 0 && duration <= 2000, id)
  }
})

test('星月短句、两枚按钮和回话逐句对应，重排不改变校对结果', () => {
  assert.equal(new Set(lines.map(line => line.text)).size, 36)
  const copy = ids.map(id => {
    const { text, invite } = byId.get(id)
    assert.match(text, /^[\p{Script=Han}，。！？…—]{1,17}$/u, id)
    if (invite) {
      assert.match(invite.accept, /^\p{Script=Han}{1,3}$/u, id)
      assert.match(invite.later, /^\p{Script=Han}{1,3}$/u, id)
      assert.match(invite.reply, /^[\p{Script=Han}，。！？…—]{1,13}$/u, id)
    }
    return [id, text, invite?.accept, invite?.later, invite?.reply]
  })
  // 0.8.0 试读定稿，按 ID 而非数组位置串联，独白后三项为 null。
  assert.equal(createHash('sha256').update(JSON.stringify(copy)).digest('hex'),
    'e56c43f0eb23a8daeb43241f105820ad791089c8f2bff2d72bc0c73a1309e827')
})
