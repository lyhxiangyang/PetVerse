import assert from 'node:assert/strict'
import { execFileSync, spawnSync } from 'node:child_process'
import { mkdtempSync, readFileSync, rmSync } from 'node:fs'
import { tmpdir } from 'node:os'
import { join, resolve } from 'node:path'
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

export function buildReplay(dir, file) {
  const root = fileURLToPath(new URL('../../', import.meta.url))
  const release = resolve(root, process.env.CARGO_TARGET_DIR || 'target', 'release')
  const windows = process.platform === 'win32'
  const exe = join(dir, windows ? 'replay.exe' : 'replay')
  const source = fileURLToPath(new URL(file, import.meta.url))
  const env = { ...process.env }
  function compile(compiler, args) {
    // cl writes diagnostics to stdout. Keep both streams out of successful test logs.
    const { error, status, signal, stdout, stderr } = spawnSync(compiler, args, { cwd: dir, encoding: 'utf8' })
    if (error || status !== 0) {
      const details = [stdout, stderr].filter(Boolean).join('\n')
        .replaceAll(dir, '<tmp>').replaceAll(release, '<release>').replaceAll(root, '')
      throw new Error(`${compiler} ${file} (${error?.code ?? signal ?? status})\n${details}`)
    }
  }
  if (windows) {
    compile('cl.exe', ['/nologo', '/std:c11', '/W4', '/WX', '/utf-8', '/TC', source,
      '/Fe' + exe, '/Fo' + join(dir, 'replay.obj'), '/link', join(release, 'pet_core.dll.lib')])
    env.PATH = release + ';' + process.env.PATH
  } else {
    const flags = process.platform === 'darwin' ? ['-mmacosx-version-min=14.0', '-liconv'] : ['-lpthread', '-ldl', '-lm']
    compile('cc', ['-std=c11', '-Wall', '-Wextra', '-Werror', source,
      join(release, 'libpet_core.a'), ...flags, '-o', exe])
  }
  return { exe, env }
}

export function runner(t, name, cwd = scratch(t)) {
  const { exe, env } = buildReplay(cwd, './' + name + '-replay.c')
  return (source, ...args) => {
    const input = Buffer.isBuffer(source) ? source : JSON.stringify(source)
    const output = execFileSync(exe, args.map(String), { cwd, env, input, timeout: 15000, encoding: 'utf8' })
    if (!output) return []
    return output.trim().split(/\r?\n/).map(line => {
      const [tag, ...values] = line.split(' ')
      return [tag, ...values.map(Number)]
    })
  }
}
