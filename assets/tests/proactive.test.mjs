import assert from 'node:assert/strict'
import { createHash } from 'node:crypto'
import { readFileSync } from 'node:fs'
import { test } from 'node:test'

// 文字和时机由框架统一决定，交叉核验两包提供的动作。
const bytes = readFileSync(new URL('../../libs/pet-core/src/speech/zh-CN.json', import.meta.url))
const { help, compact, proactive } = JSON.parse(bytes)
const packs = ['starmoon', 'qingya'].map(name =>
  JSON.parse(readFileSync(new URL('../' + name + '/manifest.json', import.meta.url))))
const lines = proactive.lines
const ids = Array.from({ length: 36 }, (_, i) => 'B' + String(i + 1).padStart(2, '0'))
const byId = new Map(lines.map(line => [line.id, line]))

test('框架按稳定编号分配六款气泡和七个话题，保留时段与阶段限制', () => {
  for (const pack of packs) {
    assert.equal(pack.schema, 7)
    assert(!('proactive' in pack))
  }
  assert(bytes.length <= 1024 * 1024)
  assert.deepEqual(Object.keys(proactive), ['lines'])
  assert.deepEqual(lines.map(line => line.id).sort(), ids)
  const groups = [
    ['cloud', 'daily'], ['ears', 'affection'], ['night', 'night'],
    ['note', 'secret'], ['burst', 'surprise'], ['mist', 'quiet']
  ]
  const time = { B01: 'evening', B02: 'morning', B34: 'evening' }
  const days = { B25: 91, B27: 366, B29: 91, B30: 366 }
  const sit = ['B04', 'B07', 'B08', 'B11', 'B22', 'B32', 'B34']
  const rest = ['B05', 'B12', 'B15', 'B18', 'B31']
  const mind = { B09: 'play', B12: 'calm', B23: 'calm' }
  for (const [index, id] of ids.entries()) {
    const [bubble, group] = groups[Math.floor(index / 6)]
    const topic = id === 'B35' || id === 'B36' ? 'break' : group
    const when = topic === 'night' || topic === 'break' ? topic : time[id] ?? 'settled'
    const expected = { id, topic, bubble, when, minDay: days[id] ?? 1 }
    if (id === 'B01') expected.bubble = 'night'
    if (id === 'B06') expected.bubble = 'burst'
    if (sit.includes(id)) expected.pose = 'base'
    if (rest.includes(id)) expected.pose = 'rest'
    if (mind[id]) expected.mind = mind[id]
    const { text, invite, example, ...conditions } = byId.get(id)
    assert.deepEqual(conditions, expected, id)
    if (conditions.pose) for (const { events } of packs) assert.ok(events['pose.' + conditions.pose], id)
  }
})

test('每款只有一条标明的首日示例，不占用休息话题', () => {
  const examples = lines.filter(line => 'example' in line)
  assert.equal(examples.length, 6)
  for (const line of examples) {
    assert.equal(line.example, true, line.id)
    assert.equal(line.minDay, 1, line.id)
    assert.notEqual(line.when, 'break', line.id)
    assert(!('invite' in line || 'pose' in line || 'mind' in line), line.id)
  }
  assert.deepEqual(Object.fromEntries(examples.map(line => [line.bubble, line.id])), {
    note: 'B24', ears: 'B10', cloud: 'B03', burst: 'B06', night: 'B01', mist: 'B33'
  })
  assert.deepEqual(['B03', 'B07', 'B13', 'B19', 'B26', 'B33'].map(id => byId.get(id).bubble),
    ['cloud', 'ears', 'night', 'note', 'burst', 'mist'])
  assert(Buffer.byteLength(Object.values(help).join('')) <= 2047)
  for (const text of [help, compact]) {
    assert.match(text.common, /双击.*聊/)
    assert.equal(text.offer, '等它举起手，再单击回应。')
    assert.equal(text.manual, '可在键盘操作中查看包内表演。')
    assert.doesNotMatch(Object.values(text).join(''), /点播|右键[^。]*(表演|一起玩)/)
  }
  for (const phrase of ['主动交流', '默认关闭', '看看示例', '互动后', '距上次输入', '不记录、不上传', '系统专注', '保持静音']) {
    assert(help.settings.includes(phrase), phrase)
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
  const answers = invitations.map(line => line.invite.event)
  assert.deepEqual([...new Set(answers)], ['cozy', 'tidy', 'breeze', 'spark', 'look', 'tap', 'gaze',
    'rest', 'surprise', 'hop', 'roll', 'stretch'].map(name => 'answer.' + name))
  const qingya = {
    B07: 'answer.cozy', B08: 'idle.tidy', B09: 'answer.breeze', B11: 'answer.cozy',
    B19: 'answer.spark', B20: 'answer.look', B21: 'answer.tap', B22: 'answer.gaze', B23: 'answer.rest',
    B25: 'idle.surprise', B26: 'answer.spark', B27: 'answer.breeze', B28: 'answer.hop', B29: 'idle.roll',
    B30: 'idle.tidy', B35: 'stretch'
  }
  for (const [index, pack] of packs.entries()) {
    const { actions, events } = pack
    const expected = [clips, qingya][index]
    assert.equal(new Set(answers.map(event => events[event])).size, 12)
    // 按事件实际绑定排除，即使换了动作名或清单顺序也不能借到位移或接掌。
    const unavailable = new Set(Object.entries({ ...pack.defaults, ...events })
      .filter(([event]) => /^(?:pose|travel|drag|air|edge|invite|land|ride|echo|roam|ledge|corner|cross|chain)\b/.test(event))
      .map(([, id]) => id))
    for (const { id, invite } of invitations) {
      assert.deepEqual(Object.keys(invite).sort(), ['accept', 'event', 'later', 'reply'], id)
      assert.notEqual(invite.accept, invite.later, id)
      assert.equal(events[invite.event], expected[id], id)
      const action = actions.find(a => a.id === events[invite.event])
      assert(action && !action.loop && !unavailable.has(action.id), id)
      const duration = action.ms ? action.ms.reduce((sum, ms) => sum + ms, 0) :
        Math.ceil(1000 * action.frames.length / action.fps)
      assert(duration > 0 && duration <= 2000, id)
    }
  }
})

test('框架短句、两枚按钮和回话逐句对应，重排不改变校对结果', () => {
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
  // 0.9.0 试读定稿，按 ID 而非数组位置串联，独白后三项为 null。
  assert.equal(createHash('sha256').update(JSON.stringify(copy)).digest('hex'),
    'eb4581f41228fe23a63ccb1ae00a06b6d9315aa48ea338fc20c0351283ff8b77')
})
