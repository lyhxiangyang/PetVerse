import assert from 'node:assert/strict'
import { spawnSync } from 'node:child_process'
import { mkdtempSync, readFileSync, rmSync } from 'node:fs'
import { tmpdir } from 'node:os'
import { join } from 'node:path'
import { fileURLToPath } from 'node:url'

const script = fileURLToPath(new URL('../tools/author.mjs', import.meta.url))
export const filenames = ['atlas.png', 'manifest.json', 'portrait.png']
export const read = dir => JSON.parse(readFileSync(join(dir, 'manifest.json')))

export function scratch(t) {
  const root = mkdtempSync(join(tmpdir(), '临时色块 & 测试-'))
  t.after(() => rmSync(root, { recursive: true, force: true }))
  return root
}

export function run(args, error) {
  const result = spawnSync(process.execPath, [script, ...args], { encoding: 'utf8', timeout: 30000 })
  assert.ifError(result.error)
  if (error) {
    assert.equal(result.status, 1, result.stderr)
    assert.equal(result.stdout, '')
    assert.match(result.stderr, error)
    assert(!result.stderr.includes('临时色块'))
  } else {
    assert.equal(result.status, 0, result.stderr)
    return JSON.parse(result.stdout)
  }
}
