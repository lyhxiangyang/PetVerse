// Read-only authoring aid. The behavior manifest need not exist yet.
import assert from 'node:assert/strict'
import { createHash } from 'node:crypto'
import { closeSync, constants, fstatSync, lstatSync, openSync, readSync } from 'node:fs'
import { join, resolve } from 'node:path'
import { decode } from './png.mjs'

const maxPNG = 32 * 1024 * 1024

function readPNG(path) {
  const entry = lstatSync(path)
  assert(entry.isFile(), 'Expected a regular file, not a link or directory')
  assert(entry.size > 0 && entry.size <= maxPNG, 'Expected 1 byte to 32 MiB')
  const flags = constants.O_RDONLY | constants.O_NOFOLLOW | constants.O_NONBLOCK
  const fd = openSync(path, flags)
  try {
    const file = fstatSync(fd)
    assert(file.isFile() && file.dev === entry.dev && file.ino === entry.ino && file.size === entry.size,
      'File changed before opening')
    // Read at most the checked byte count plus one, even if the file grows.
    const png = Buffer.alloc(file.size + 1)
    let offset = 0
    while (offset < png.length) {
      const count = readSync(fd, png, offset, png.length - offset, null)
      if (!count) break
      offset += count
    }
    assert(offset === file.size, 'File size changed while reading')
    return png.subarray(0, offset)
  } finally {
    closeSync(fd)
  }
}

function inspect(dir, name, dimensions) {
  try {
    const png = readPNG(join(dir, name))
    const { data } = decode(png, false, dimensions)
    assert(data.some((value, i) => i % 4 === 3 && value >= 8), 'Image has no visible pixels')
    return createHash('sha256').update(png).digest('hex')
  } catch (error) {
    // Keep diagnostics local to the file category, including filesystem errors.
    const detail = error.syscall ? error.code : error.message
    throw new Error(name + ' — ' + detail)
  }
}

function packInfo(directory, cell) {
  const dir = resolve(directory)
  assert(lstatSync(dir).isDirectory(), 'Expected a directory without a symbolic link')
  let columns, rows
  const atlas = inspect(dir, 'atlas.png', (width, height) => {
    assert(width % cell === 0 && height % cell === 0, 'Atlas dimensions must be multiples of cell')
    columns = width / cell
    rows = height / cell
    assert(columns * rows <= 4096, 'Atlas exceeds 4096 cells')
  })
  const portrait = inspect(dir, 'portrait.png', (width, height) => {
    assert(width <= 4096 && height <= 4096, 'Portrait exceeds 4096 pixels per side')
  })
  return { cell, columns, rows, sha256: { 'atlas.png': atlas, 'portrait.png': portrait } }
}

try {
  const args = process.argv.slice(2)
  assert(args.length === 2 && args[0], 'Usage: node assets/tools/pack-info.mjs <角色包目录> <格边长>')
  const cell = Number(args[1])
  assert(/^[1-9]\d*$/.test(args[1]) && cell >= 16 && cell <= 512, 'Expected integer cell size 16…512')
  console.log(JSON.stringify(packInfo(args[0], cell), null, 2))
} catch (error) {
  console.error('pack-info — ' + (error.syscall ? 'directory ' + error.code : error.message))
  process.exitCode = 1
}
