import { spawnSync } from 'node:child_process';
import { createRequire } from 'node:module';

const host = { darwin: 'macos', win32: 'windows' }[process.platform];
const [task, project = host] = process.argv.slice(2);
const nx = createRequire(import.meta.url).resolve('nx/bin/nx.js');

function run(...args) {
  const result = spawnSync(process.execPath, [nx, ...args], {
    stdio: 'inherit',
    env: { ...process.env, NX_NO_CLOUD: 'true', NX_DAEMON: 'false' },
  });
  if (result.error) throw result.error;
  if (result.status !== 0) process.exit(result.status ?? 1);
}

if (project === 'core' || project === 'assets') {
  run('run', `${project}:${task}`);
} else if (!host && task === 'test' && !project) {
  run('run', 'core:test');
  run('run', 'assets:verify');
} else if (!host || project !== host) {
  console.error('请在对应的 macOS 或 Windows 主机上运行原生任务。共享核心可用 npm run test:core 验证。');
  process.exitCode = 1;
} else if (task === 'test') {
  run('run-many', '--targets=test', `--projects=core,${host}`, '--parallel=1');
} else {
  run('run', `${host}:${task}`);
}
