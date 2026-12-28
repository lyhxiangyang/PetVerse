// 构建时使用 Node 标准库解析清单。资源中保存 223 字节的物理格号和
// 清单原文，运行时分别核对共享头文件和随程序交付的 JSON。
import assert from 'node:assert/strict';
import { readFileSync, writeFileSync } from 'node:fs';

const bytes = readFileSync(process.argv[2]);
const pack = JSON.parse(bytes.toString('utf8'));
for (const [key, value] of Object.entries({
    schema: 2, id: 'H.starmoon', version: '0.4.0', cell: 256, columns: 8, rows: 27,
    facing: 'right', baseline: 250, hit: 'alpha',
})) assert.equal(pack[key], value, key);

assert.ok(Array.isArray(pack.actions) && pack.actions.length === 26);
let start = 0;
for (const [i, action] of pack.actions.entries()) {
    assert.equal(action.code, i + 1);
    assert.equal(action.start, start);
    assert.ok(Number.isInteger(action.count) && action.count > 0);
    start += action.count;
}
assert.equal(start, 223);

function action(code, id, start, count, fps) {
    assert.deepEqual(pack.actions[code - 1], { id, code, start, count, fps, loop: false });
}
action(2, 'touch.swat', 4, 4, 10);
action(20, 'touch.chase', 135, 16, 24);
const shows = ['touch.highfive', 'idle.wash', 'idle.yawn', 'play.roll', 'h.flutter', 'h.sneeze'];
shows.forEach((id, i) => action(i + 21, id, 151 + 12 * i, 12, i > 0 && i < 4 ? 8 : 12));

let next = 0;
const map = Array.from({ length: start }, (_, tile) => {
    if (tile === 46) return 0;
    if ([150, 162, 174, 186, 198, 210].includes(tile)) return 94;
    return next++;
});
assert.equal(next, pack.columns * pack.rows);
assert.deepEqual(pack.cellMap, map, 'cellMap');
writeFileSync(process.argv[3], Buffer.concat([Buffer.from(pack.cellMap), bytes]));
