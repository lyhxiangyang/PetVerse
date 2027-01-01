// Keep GetProcAddress names, C declarations and the actual release DLL in sync.
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { execFileSync } from 'node:child_process';

const [header, dll] = process.argv.slice(2);
const abi = readFileSync(header, 'utf8');
const host = readFileSync(new URL('../src/windows.hpp', import.meta.url), 'utf8');
const required = [...abi.matchAll(/^\w+\s+(pv_\w+)\(/gm)].map(m => m[1]).sort();
const bound = [...host.matchAll(/bind<decltype\(&(pv_\w+)\)>\("(\w+)"\)/g)].map(([, type, name]) => {
  assert.equal(type, name, 'GetProcAddress type and name differ');
  return name;
}).sort();
assert.equal(required.length, 58);
assert.equal(new Set(required).size, required.length);
assert.deepEqual(bound, required, 'Windows bindings must match the complete public ABI');

if (dll) {
  const windows = process.platform === 'win32';
  const output = windows
    ? execFileSync('dumpbin.exe', ['/nologo', '/exports', dll], { encoding: 'utf8' })
    : execFileSync('llvm-readobj', ['--coff-exports', dll], { encoding: 'utf8' });
  const row = windows ? /^\s*\d+\s+[\da-f]+\s+[\da-f]+\s+(\S+)/gim : /^\s*Name: (\S+)/gm;
  const names = [...output.matchAll(row)].map(m => m[1]).sort();
  assert.deepEqual(names, required, 'unexpected Windows exports');
}
console.log('PASS', required.length, 'Windows bindings' + (dll ? ' and DLL exports' : ''));
