import { execFileSync } from 'node:child_process';
import { existsSync, mkdirSync } from 'node:fs';
import { join, resolve } from 'node:path';

const source = 'libs/contracts/abi_test.c';
const windows = process.platform === 'win32';
const target = resolve(process.env.CARGO_TARGET_DIR || 'target');
const release = join(target, 'release');
const dir = join(target, 'abi');
const exe = join(dir, windows ? 'abi-test.exe' : 'abi-test');
mkdirSync(dir, { recursive: true });

function run(cmd, args, env = process.env) {
  execFileSync(cmd, args, { env, stdio: 'inherit' });
}

if (windows) {
  // Run from the Visual Studio x64 developer environment. Use the import
  // library of the DLL (pet_core.lib is the separate static library).
  const lib = join(release, 'pet_core.dll.lib');
  if (!existsSync(lib)) throw new Error(`缺少 MSVC 导入库 ${lib}`);
  run('cl.exe', ['/nologo', '/W4', '/WX', '/std:c11', '/utf-8', '/TC', source,
    `/Fe${exe}`, `/Fo${dir}\\abi-test.obj`, '/link', lib]);
  run(exe, [], { ...process.env, PATH: `${release};${process.env.PATH}` });
  run('cl.exe', ['/nologo', '/W4', '/WX', '/std:c++17', '/utf-8', '/TP', source,
    `/Fe${exe}`, `/Fo${dir}\\abi-test.obj`, '/link', lib]);
  run(exe, [], { ...process.env, PATH: `${release};${process.env.PATH}` });
} else {
  const flags = process.platform === 'darwin'
    ? ['-mmacosx-version-min=14.0', '-Wl,-fatal_warnings', '-liconv']
    : ['-lpthread', '-ldl', '-lm'];
  run('cc', ['-std=c11', '-Wall', '-Wextra', '-Werror', source,
    join(release, 'libpet_core.a'), ...flags, '-o', exe]);
  run(exe, []);
  run('c++', ['-std=c++17', '-x', 'c++', '-Wall', '-Wextra', '-Werror', source,
    '-x', 'none', join(release, 'libpet_core.a'), ...flags, '-o', exe]);
  run(exe, []);
}
