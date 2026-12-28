// 仅在更换原画时使用。日常离线重建直接读取仓内的 256 像素分层稿。
import assert from 'node:assert/strict'
import { mkdirSync, readFileSync, writeFileSync } from 'node:fs'
import { join } from 'node:path'
import { copy, decode, encode, surface } from './png.mjs'
import { cut } from './layers.mjs'

const [, , input, output] = process.argv
assert(input && output, '请运行 node assets/tools/prepare-chase.mjs 原画目录 输出目录')
mkdirSync(output, { recursive: true })

// 每行依次为原画裁切框、等比缩放、格内横纵偏移。保留每个姿势在分层合成前的直通 RGBA。
function prepare(file, width, height, keys, threshold = 16) {
  const src = decode(readFileSync(join(input, file)), false)
  assert.deepEqual([src.width, src.height], [width, height], file)
  for (let i = 3; i < src.data.length; i += 4) if (src.data[i] < threshold) src.data[i] = 0
  const sheet = surface(512, 512)
  keys.forEach(([box, scale, x, y], i) => {
    copy(sheet, cut(src, box, scale, x, y), i % 2 * 256, Math.floor(i / 2) * 256)
  })
  writeFileSync(join(output, file), encode(sheet, { filtered: true }))
}

prepare('swat.png', 1294, 1216, [
  [[0, 0, 630, 575], .412, -13, 27], [[630, 0, 1294, 575], .405, -5, 30],
  [[0, 575, 668, 1216], .399, -10, 29], [[668, 575, 1294, 1216], .418, 6, 26]
])
prepare('turn.png', 1312, 1199, [
  [[0, 0, 641, 590], .411, -10, 10], [[641, 0, 1312, 590], .419, -6, 17],
  [[0, 590, 641, 1199], .424, -11, 12], [[641, 590, 1312, 1199], .418, -8, 10]
])
prepare('brace.png', 1254, 1254, [
  [[0, 0, 625, 550], .422, -10, 18], [[625, 0, 1254, 550], .416, -6, 27],
  [[0, 550, 625, 1254], .382, 5, 5], [[625, 550, 1254, 1254], .418, -2, -12]
], 100)
prepare('jump.png', 1254, 1254, [
  [[0, 0, 624, 620], .409, -4, -4], [[624, 0, 1254, 620], .398, 10, 0],
  [[0, 620, 636, 1254], .399, -4, 27], [[636, 620, 1254, 1254], .446, -6, 4]
])
