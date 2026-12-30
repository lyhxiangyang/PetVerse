// Local authoring only. Never opens a pet session or a database.
import assert from 'node:assert/strict'
import { spawnSync } from 'node:child_process'
import { randomUUID } from 'node:crypto'
import { lstatSync, mkdirSync, realpathSync, rmdirSync, unlinkSync, writeFileSync } from 'node:fs'
import { dirname, isAbsolute, join, relative, resolve, sep } from 'node:path'
import { fileURLToPath } from 'node:url'
import { geometry } from './geometry.mjs'
import { inspectImages, readRegular } from './pack-info.mjs'
import { formatManifest } from './write-images.mjs'

const usage = [
  'node assets/tools/author.mjs new <新目录> [--zones]   创建单格或分区示例',
  'node assets/tools/author.mjs clone <源目录> <新目录>  校验后换一个 packId',
  'node assets/tools/author.mjs check <目录> [目录...]   核对清单、图格与重复身份',
  'node assets/tools/author.mjs action <目录> <动作ID>   列出每拍的时刻和裁片位置',
  'new 用 Node 创建 schema 7。兼容 schema 6。其余命令需要 Python 3 及项目 release 核心库（Pack API 6、Ledge、Chain、Bubble API 各为 1）。',
  'roam.fly 和 roam.hop 各自成组直绑。ready 非循环恰好 620 ms，up 循环，down 非循环且不超过 2000 ms。',
  '窗沿、桌角与跨窗动作需独立直绑，首两拍在 96、104 点下均须可见且有别，不能只做镜像。',
  '接龙仅限 schema 7。at 与触区共用原画坐标，提示须能在基础姿态的每格和减弱格上点到。',
  '吹泡泡仅限 schema 7。bubble.lift 与 bubble.pop 各直绑一个独占动作或整组省略。首两拍各至少 80 ms，总时长 300–1800 ms，减弱格也要能区分结局。',
  '首次准备核心库请在项目根目录运行 cargo build --offline --locked --release -p pet_core'
].join('\n')

function example(zones) {
  const layout = { cell: 128, columns: zones ? 3 : 1, rows: 1, baseline: 112 }
  const { files, sha256 } = geometry(layout)
  const base = { id: 'still', frames: [0], fps: 1, loop: true }
  const manifest = {
    schema: 7, packId: randomUUID(), version: '1.0.0', displayName: '色块', defaultName: '色块',
    ...layout, sha256, actions: [base], events: { 'pose.base': 'still' }
  }
  if (zones) {
    base.zones = 'front'
    manifest.actions.push(
      { id: 'tap', frames: [1, 0], fps: 5, reduced: 1 },
      { id: 'blink', frames: [2, 1, 2, 0], ms: [80, 120, 120, 80], reduced: 2 }
    )
    manifest.zones = { front: [
      { part: 'top', rect: [.2, .15, .8, .4] },
      { part: 'bottom', rect: [.2, .6, .8, .85] }
    ] }
    manifest.reactions = { love: { clip: 'tap', fx: 'heart' }, shine: { clip: 'blink', fx: 'spark' } }
    manifest.events['touch.pat'] = { reaction: 'love' }
    manifest.events['touch.part.top'] = { reaction: 'shine' }
    manifest.defaults = { 'touch.part.bottom': 'blink' }
    manifest.manual = [{ name: '闪烁', clip: 'blink' }]
  }
  return { files, manifest, raw: formatManifest(manifest) }
}

function compile(raw) {
  // Pass the original bytes before JSON.parse can discard duplicate keys or normalize numbers.
  const python = process.platform === 'win32' ? 'python' : 'python3'
  const script = fileURLToPath(new URL('./validate-pack.py', import.meta.url))
  const result = spawnSync(python, ['-IB', script], {
    cwd: new URL('../../', import.meta.url), input: raw, encoding: 'utf8', timeout: 15000
  })
  if (result.error) throw new Error('Python 3 — ' + result.error.code)
  if (result.status !== 0) throw new Error(result.stderr.trim() || 'pet_core 校验失败')
  const refs = JSON.parse(result.stdout)
  assert(refs.used.length > 0, '没有使用任何图格')
  return refs
}

function visible(atlas, cell, columns, index) {
  const left = index % columns * cell
  const top = Math.floor(index / columns) * cell
  for (let y = top; y < top + cell; y++) {
    let p = (y * atlas.width + left) * 4 + 3
    for (let x = 0; x < cell; x++, p += 4) if (atlas.data[p] >= 8) return true
  }
  return false
}

// Filter a single tile in premultiplied space, using integer overlap areas
// so horizontal reversal commutes with downsampling, even for odd cell sizes.
function raster({ data, width }, cell, index, size, point) {
  const columns = width / cell
  const left = index % columns * cell, top = Math.floor(index / columns) * cell
  const pixels = new Uint8Array(point ? 4 : size * size * 4)
  const avg = sum => Math.round(sum / (cell * cell))
  const [xStart, yStart] = point ?? [0, 0]
  const side = point ? 1 : size
  for (let y = yStart; y < yStart + side; ++y) for (let x = xStart; x < xStart + side; ++x) {
    const x0 = x * cell, y0 = y * cell, x1 = x0 + cell, y1 = y0 + cell
    let r = 0, g = 0, b = 0, a = 0
    for (let j = Math.floor(y0 / size); j * size < y1; ++j) {
      const h = Math.min(y1, (j + 1) * size) - Math.max(y0, j * size)
      for (let i = Math.floor(x0 / size); i * size < x1; ++i) {
        const p = ((top + j) * width + left + i) * 4
        const weight = h * (Math.min(x1, (i + 1) * size) - Math.max(x0, i * size))
        const alpha = data[p + 3]
        a += weight * alpha
        r += weight * Math.round(data[p] * alpha / 255)
        g += weight * Math.round(data[p + 1] * alpha / 255)
        b += weight * Math.round(data[p + 2] * alpha / 255)
      }
    }
    const p = point ? 0 : (y * size + x) * 4
    if (avg(a) < 8) continue
    pixels[p] = avg(r)
    pixels[p + 1] = avg(g)
    pixels[p + 2] = avg(b)
    pixels[p + 3] = avg(a)
  }
  return pixels
}

// Test in display space, including the order and openness of reflected
// edges. Subtracting the press from 1 again can lose an exact closed edge.
const inside = (p, low, high, l, h) => (p > low || l && p === low) && (p < high || h && p === high)
function hit(zones, u, v, flip) {
  return zones.find(({ rect: [l, t, r, b], closed = [true, true, false, false] }) =>
    inside(v, t, b, closed[1], closed[3]) && (flip
      ? inside(u, 1 - r, 1 - l, closed[2], closed[0])
      : inside(u, l, r, closed[0], closed[2])))?.part
}

function checkChains(atlas, m, refs) {
  const codes = new Map([[1801, 'chain.pair'], [1802, 'chain.repeat']])
  assert.deepEqual(refs.chains, [...codes.keys()].filter(code => Object.hasOwn(m.events, codes.get(code))))
  if (!refs.chains.length) return
  const { cell, columns } = m
  const physical = logical => m.cellMap?.[logical] ?? logical
  const action = key => {
    const binding = m.events[key]
    const id = typeof binding === 'string' ? binding : m.reactions[binding.reaction].clip
    return m.actions.find(a => a.id === id)
  }
  const reduced = clip => physical(clip.reduced ?? clip.frames[0])
  for (const code of refs.chains) {
    const clip = action(codes.get(code))
    checkPairs(atlas, cell, [[code, ...clip.frames.slice(0, 2).map(physical)]])
    for (const size of [96, 104]) {
      assert(raster(atlas, cell, reduced(clip), size).some(Boolean),
        'atlas.png 事件 ' + code + ' 减弱格 ' + reduced(clip) + ' 在 ' + size + ' 点下不可见')
    }
  }

  const base = action('pose.base')
  const tiles = new Set([...base.frames.map(physical), reduced(base)])
  const zones = m.zones[base.zones]
  for (const [i, { at: [u, v], to }] of m.chains.entries()) {
    const label = 'chains[' + i + '].at'
    // At least a 16 pt hint must fit without moving its centre.
    assert(Math.min(u, v, 1 - u, 1 - v) * 96 >= 8, label + ' 容不下 16 点提示')
    for (const size of [96, 104]) for (const flip of [false, true]) {
      const x = flip ? 1 - u : u
      const px = Math.floor(x * size), py = Math.floor(v * size)
      const cx = (px + .5) / size, cy = (py + .5) / size
      const tag = label + ' 在 ' + size + ' 点' + (flip ? '镜像' : '原向')
      assert(hit(zones, x, v, flip) === to && hit(zones, cx, cy, flip) === to, tag + '未命中目标区')
      for (const n of tiles) {
        const left = n % columns * cell, top = Math.floor(n / columns) * cell
        const alpha = (a, b) => atlas.data[4 * ((top + Math.floor(b * cell)) * atlas.width +
          left + Math.floor(a * cell)) + 3]
        // Check both raw lookups and the filtered display pixel. A visible
        // neighbour must not fill a transparent hole in the input mask.
        const point = [flip ? size - 1 - px : px, py]
        assert(alpha(u, v) >= 8 && alpha(flip ? 1 - cx : cx, cy) >= 8 &&
          raster(atlas, cell, n, size, point)[3] >= 8, tag + '物理格 ' + n + ' 落在透明处')
      }
    }
  }
}

function checkPairs(atlas, cell, pairs) {
  // Compare channels at source resolution too. Sub-threshold rounding
  // differences, hidden RGB and a change of facing do not count as motion.
  const sizes = new Set([96, 104, cell])
  for (const [event, first, second] of pairs) for (const size of sizes) {
    const a = raster(atlas, cell, first, size), b = raster(atlas, cell, second, size)
    const label = 'atlas.png 事件 ' + event + ' 物理格 ' + first + '/' + second + ' 在 ' + size + ' 点下'
    assert(a.some(Boolean) && b.some(Boolean), label + '有不可见的节拍')
    assert(a.some((value, i) => Math.abs(value - b[i]) >= 8), label + '首两拍相同或变化过小')
    assert(a.some((value, i) => {
      const x = Math.floor(i / 4) % size
      return Math.abs(value - b[i + 4 * (size - 1 - 2 * x)]) >= 8
    }), label + '首两拍仅镜像或镜像后变化过小')
  }
}

// Compare premultiplied RGB composited on black and white. Hidden colour,
// a single changed pixel or a reflected pose cannot stand in for motion.
function distinct(a, b, size) {
  for (const mirror of [false, true]) for (const light of [false, true]) {
    let count = 0
    for (let p = 0; p < a.length; p += 4) {
      const q = mirror ? p + 4 * (size - 1 - 2 * (p / 4 % size)) : p
      const bias = light ? b[q + 3] - a[p + 3] : 0
      const delta = Math.max(Math.abs(a[p] - b[q] + bias), Math.abs(a[p + 1] - b[q + 1] + bias),
        Math.abs(a[p + 2] - b[q + 2] + bias))
      if (delta >= 16 && ++count >= 12) break
    }
    if (count < 12) return false
  }
  return true
}

// Count visible poses, not array entries. Splitting a beat, even with a
// duplicate picture under another tile number, must not create a new ending.
function differentEndings(lift, pop, draw, size) {
  function *changes({ a, b, cells }) {
    yield a
    yield b
    let previous = b
    for (let i = 2; i < cells.length; ++i) {
      if (cells[i] === cells[i - 1]) continue
      const next = draw(cells[i])
      if (!distinct(previous, next, size)) continue
      yield next
      previous = next
    }
  }
  const left = changes(lift), right = changes(pop)
  for (;;) {
    const a = left.next(), b = right.next()
    if (a.done || b.done) return a.done !== b.done
    if (distinct(a.value, b.value, size)) return true
  }
}

function checkBubbles(atlas, m, refs) {
  const names = ['bubble.lift', 'bubble.pop']
  assert.deepEqual(refs.bubbles, names.flatMap((key, i) => Object.hasOwn(m.events, key) ? [1901 + i] : []))
  if (!refs.bubbles.length) return
  const clips = names.map(key => m.actions.find(a => a.id === m.events[key]))
  const physical = i => m.cellMap?.[i] ?? i
  for (const size of new Set([96, 104, m.cell])) {
    const draw = n => raster(atlas, m.cell, n, size)
    const poses = clips.map((clip, i) => {
      const cells = clip.frames.map(physical)
      const still = physical(clip.reduced ?? clip.frames[0])
      const label = 'atlas.png 事件 ' + refs.bubbles[i] + ' 在 ' + size + ' 点下'
      const a = draw(cells[0]), b = draw(cells[1]), reduced = draw(still)
      assert(a.some(Boolean) && b.some(Boolean), label + '有不可见的节拍')
      assert(distinct(a, b, size), label + '首两拍相同、仅镜像或变化过小')
      assert(reduced.some(Boolean), label + '减弱格 ' + still + ' 不可见')
      return { a, b, reduced, cells }
    })
    const [lift, pop] = poses
    const label = 'atlas.png 事件 1901/1902 在 ' + size + ' 点下'
    assert(distinct(lift.reduced, pop.reduced, size), label + '减弱结局无法区分')
    assert(differentEndings(lift, pop, draw, size), label + '普通结局无法区分')
  }
}

function load(directory) {
  const dir = resolve(directory)
  assert(lstatSync(dir).isDirectory(), '请选择普通目录，不能是链接')
  const raw = readRegular(join(dir, 'manifest.json'), 1)
  const refs = compile(raw)
  const manifest = JSON.parse(raw)
  assert.equal(manifest.schema, refs.schema, '核心未返回原 schema')
  const { cell, columns, rows, sha256 } = manifest
  const { info, files, atlas } = inspectImages(dir, cell)
  assert(columns === info.columns && rows === info.rows, 'atlas.png 行列数与清单不符')
  for (const name of Object.keys(files)) {
    assert(sha256[name] === info.sha256[name], name + ' 摘要不符，请核对配套文件或重算 SHA-256')
  }
  for (const n of refs.used) assert(visible(atlas, cell, columns, n), 'atlas.png 物理格 ' + n + ' 没有可见像素')
  checkPairs(atlas, cell, refs.pairs)
  checkChains(atlas, manifest, refs)
  checkBubbles(atlas, manifest, refs)
  return { manifest, raw, files, refs }
}

// Only the root packId changes. Access to the validated token preserves escapes, decimal
// coordinates, whitespace and any other occurrence of the same string in a local identifier.
function replaceId(raw, id) {
  const text = raw.toString('utf8')
  let depth = 0, next = false
  for (const { 0: token, index } of text.matchAll(/"(?:[^"\\]|\\.)*"|[{}\[\]]/g)) {
    if (token[0] !== '"') {
      depth += token === '{' || token === '[' ? 1 : -1
    } else if (depth === 1) {
      if (next) return text.slice(0, index) + JSON.stringify(id) + text.slice(index + token.length)
      next = JSON.parse(token) === 'packId' && /^\s*:/.test(text.slice(index + token.length))
    }
  }
  throw new Error('缺少 packId')
}

function clone(source, target) {
  const { files, raw, manifest, refs } = load(source)
  const parent = realpathSync(dirname(resolve(target)))
  const path = relative(realpathSync(source), parent)
  assert(isAbsolute(path) || path === '..' || path.startsWith('..' + sep), '新目录不能位于源包内')
  const packId = randomUUID()
  assert(packId !== manifest.packId, '生成的 packId 与源包重复')
  const updated = replaceId(raw, packId)
  assert.deepEqual(compile(updated), refs, '另存后图格引用变化')
  const copy = JSON.parse(updated)
  assert.deepEqual(copy, { ...manifest, packId }, '另存时只能修改 packId')
  return { files, manifest: copy, raw: updated }
}

function save(directory, { files, manifest, raw }) {
  const dir = resolve(directory)
  // mkdir is exclusive even if another writer races us. Write the manifest last.
  mkdirSync(dir)
  const created = []
  try {
    for (const [name, data] of Object.entries({ ...files, 'manifest.json': raw })) {
      const path = join(dir, name)
      writeFileSync(path, data, { flag: 'wx' })
      created.push(path)
    }
  } catch (error) {
    for (const path of created) unlinkSync(path)
    rmdirSync(dir)
    throw error
  }
  return { packId: manifest.packId, version: manifest.version }
}

// Geometry hints only. A small or deliberately inactive zone is legal. Sample
// pixel centres in unmirrored artwork order, before the host's alpha test.
function hints({ actions, events, defaults, zones = {}, manual = [], reactions = {} }) {
  const messages = []
  const bindings = { ...defaults, ...events }
  // The compiler has validated idle arrays. A secondary variant is a live
  // binding too, including any zone set reachable only through that variant.
  const linked = [...Object.values(bindings).flat(), ...manual]
  const ids = new Set(linked.map(v => typeof v === 'string' ? v : v.clip ?? reactions[v.reaction].clip))
  const groups = new Set()
  for (const [i, action] of actions.entries()) {
    if (!ids.has(action.id)) messages.push('actions[' + i + '] 没有生效的绑定')
    else if (action.zones) groups.add(action.zones)
  }
  const pixels = Array.from({ length: 96 }, (_, i) => (i + .5) / 96)
  for (const [i, name] of Object.keys(zones).sort().entries()) {
    const group = 'zones[' + i + ']'
    if (!groups.has(name)) messages.push(group + ' 没有已绑定动作引用')
    const claimed = new Uint8Array(96 * 96)
    for (const [j, area] of zones[name].entries()) {
      const tag = group + '[' + j + ']'
      const [l, t, r, b] = area.rect
      const [lc, tc, rc, bc] = area.closed ?? [true, true, false, false]
      let hit = false
      for (let y = 0; y < 96; ++y) {
        if (!inside(pixels[y], t, b, tc, bc)) continue
        for (let x = 0; x < 96; ++x) {
          const p = y * 96 + x
          if (claimed[p] || !inside(pixels[x], l, r, lc, rc)) continue
          claimed[p] = 1
          hit = true
        }
      }
      if (!hit) messages.push(tag + ' 在 96×96 采样中太小或被前区挡住')
      if (!Object.hasOwn(bindings, 'touch.part.' + area.part)) messages.push(tag + ' 命中后无动作')
    }
  }
  return messages
}

function check(directories) {
  const seen = new Map()
  return directories.map((dir, index) => {
    let pack
    try {
      pack = load(dir)
    } catch (error) {
      throw new Error('第 ' + (index + 1) + ' 个目录 — ' + (error.syscall ? error.code : error.message))
    }
    const { manifest, refs } = pack
    const { packId, version, actions } = manifest
    if (seen.has(packId)) {
      throw new Error('第 ' + seen.get(packId) + ' 和第 ' + (index + 1) + ' 个目录的 packId 重复，请用 clone 另存')
    }
    seen.set(packId, index + 1)
    return { packId, version, actions: actions.length, usedTiles: refs.used.length, hints: hints(manifest) }
  })
}

function timeline({ manifest }, id) {
  const { actions, cell, columns, cellMap } = manifest
  const clip = actions.find(a => a.id === id)
  assert(clip, '找不到该动作 ID')
  const physical = logical => cellMap?.[logical] ?? logical
  let end = 0
  const beats = clip.frames.map((logical, i) => {
    const start = end
    end = clip.ms ? start + clip.ms[i] : Math.ceil((i + 1) * 1000 / clip.fps)
    const tile = physical(logical)
    return { start, end, logical, tile, x: tile % columns * cell, y: Math.floor(tile / columns) * cell }
  })
  return { id, cell, loop: clip.loop ?? false, reducedTile: physical(clip.reduced ?? clip.frames[0]), beats }
}

function run([command, ...args]) {
  const [a, b] = args
  if (!args.every(s => s.trim())) throw new Error(usage)
  if (command === 'new' && a && !a.startsWith('--') && (args.length === 1 || (args.length === 2 && b === '--zones'))) {
    return save(a, example(b === '--zones'))
  }
  if (command === 'clone' && args.length === 2) return save(b, clone(a, b))
  if (command === 'check' && args.length) return check(args)
  if (command === 'action' && args.length === 2) return timeline(load(a), b)
  throw new Error(usage)
}

try {
  const args = process.argv.slice(2)
  if (args.length === 1 && args[0] === '--help') console.log(usage)
  else console.log(JSON.stringify(run(args), null, 2))
} catch (error) {
  const detail = error.code === 'EEXIST' ? '目标已存在，请换一个新目录' :
    error.syscall ? error.code : error.message
  console.error('author — ' + detail)
  process.exitCode = 1
}
