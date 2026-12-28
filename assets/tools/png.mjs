// The pack uses only non-interlaced RGBA8. Keep both build and verification offline.
import assert from 'node:assert/strict'
import { constants, crc32, deflateSync, inflateSync } from 'node:zlib'

const signature = Buffer.from([137,80,78,71,13,10,26,10])
const paeth = (a, b, c) => {
  const da = Math.abs(b - c), db = Math.abs(a - c), dc = Math.abs(a + b - 2 * c)
  return da <= db && da <= dc ? a : db <= dc ? b : c
}

export function surface(width, height) {
  return { width, height, data: Buffer.alloc(width * height * 4) }
}

export function decode(png, requireSRGB = true, checkDimensions) {
  assert(png.subarray(0, 8).equals(signature), 'Invalid PNG signature')
  // Accumulate bounded IDAT bytes without retaining one object per chunk.
  const compressed = Buffer.alloc(png.length)
  let target, srgb = false, end = false, palette = false, previous, used = 0
  for (let i = 8; i < png.length;) {
    assert(i + 12 <= png.length, 'Truncated PNG chunk')
    const size = png.readUInt32BE(i)
    assert(size <= png.length - i - 12, 'Truncated PNG chunk')
    const type = png.toString('latin1', i + 4, i + 8)
    assert(/^[A-Za-z]{2}[A-Z][A-Za-z]$/.test(type), 'Invalid PNG chunk type')
    assert(target || type === 'IHDR', 'Expected PNG header first')
    const bytes = png.subarray(i + 8, i + 8 + size)
    assert.equal(crc32(png.subarray(i + 4, i + 8 + size)), png.readUInt32BE(i + 8 + size), type + ' CRC')
    i += size + 12
    if (type === 'IHDR') {
      assert(!target && i === 33, 'Expected one 13-byte header')
      const width = bytes.readUInt32BE(0), height = bytes.readUInt32BE(4)
      assert(width > 0 && height > 0 && width <= 8192 && height <= 8192 &&
        width * height <= 16_777_216, 'PNG dimensions outside budget')
      assert.deepEqual([...bytes.subarray(8)], [8, 6, 0, 0, 0], 'Expected non-interlaced RGBA8')
      checkDimensions?.(width, height)
      target = surface(width, height)
    } else if (type === 'sRGB') {
      assert(!srgb && !palette && !used && size === 1 && bytes[0] <= 3, 'Invalid PNG sRGB chunk')
      srgb = true
    } else if (type === 'PLTE') {
      // RGBA8 permits a suggested palette, never a tRNS transparency table.
      assert(!palette && !used && size > 0 && size <= 768 && size % 3 === 0, 'Invalid PNG palette')
      palette = true
    } else if (type === 'IDAT') {
      assert(!used || previous === type, 'Nonconsecutive PNG data')
      used += bytes.copy(compressed, used)
    } else if (type === 'IEND') {
      assert(size === 0 && i === png.length, 'Invalid PNG ending')
      end = true
    } else if (requireSRGB || type[0] <= 'Z' || ['acTL', 'fcTL', 'fdAT', 'tRNS'].includes(type)) {
      assert.fail('Unexpected chunk ' + type)
    }
    previous = type
  }
  assert(target && used && end && (!requireSRGB || srgb), 'PNG missing data, ending, or sRGB tag')
  const { width, height, data } = target
  const stride = width * 4
  const length = (stride + 1) * height
  const { buffer: bytes, engine } = inflateSync(compressed.subarray(0, used), { maxOutputLength: length, info: true })
  assert.equal(engine.bytesWritten, used, 'Trailing PNG data')
  assert.equal(bytes.length, length)
  for (let y = 0, p = 0, i = 0; y < height; ++y) {
    const filter = bytes[p++]
    assert(filter <= 4, 'Invalid PNG row filter')
    for (let x = 0; x < stride; ++x, ++i) {
      const a = x >= 4 ? data[i - 4] : 0
      const b = y ? data[i - stride] : 0
      const c = x >= 4 && y ? data[i - stride - 4] : 0
      const pred = filter === 0 ? 0 : filter === 1 ? a : filter === 2 ? b :
        filter === 3 ? (a + b) >> 1 : paeth(a, b, c)
      data[i] = bytes[p++] + pred
    }
  }
  return target
}

function chunk(type, bytes) {
  const out = Buffer.alloc(12 + bytes.length)
  out.writeUInt32BE(bytes.length)
  out.write(type, 4)
  bytes.copy(out, 8)
  out.writeUInt32BE(crc32(out.subarray(4, 8 + bytes.length)), 8 + bytes.length)
  return out
}

export function encode({ width, height, data }, { filtered = false } = {}) {
  const header = Buffer.alloc(13)
  header.writeUInt32BE(width)
  header.writeUInt32BE(height, 4)
  header[8] = 8
  header[9] = 6
  const stride = width * 4
  const raw = Buffer.alloc((stride + 1) * height)
  for (let y = 0, i = 0, p = 0; y < height; ++y) {
    raw[p++] = 4
    for (let x = 0; x < stride; ++x, ++i) {
      const a = x >= 4 ? data[i - 4] : 0
      const b = y ? data[i - stride] : 0
      const c = x >= 4 && y ? data[i - stride - 4] : 0
      raw[p++] = data[i] - paeth(a, b, c)
    }
  }
  // 大图集的 Paeth 残差以小数值为主。仅改变无损压缩策略，保留原头像文件。
  const compression = filtered ? { level: 9, memLevel: 9, strategy: constants.Z_FILTERED } : { level: 9 }
  return Buffer.concat([signature, chunk('IHDR', header), chunk('sRGB', Buffer.from([0])),
    chunk('IDAT', deflateSync(raw, compression)), chunk('IEND', Buffer.alloc(0))])
}

export function copy(dst, src, dx = 0, dy = 0, sx = 0, sy = 0, w = src.width, h = src.height) {
  assert(sx >= 0 && sy >= 0 && sx + w <= src.width && sy + h <= src.height)
  assert(dx >= 0 && dy >= 0 && dx + w <= dst.width && dy + h <= dst.height)
  for (let y = 0; y < h; y++) {
    const start = ((y + sy) * src.width + sx) * 4
    src.data.copy(dst.data, ((y + dy) * dst.width + dx) * 4, start, start + w * 4)
  }
  return dst
}

export function tile(src, index, size = 256) {
  const columns = src.width / size
  return copy(surface(size, size), src, 0, 0, index % columns * size, Math.floor(index / columns) * size, size, size)
}
