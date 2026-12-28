// 构建时使用 Node 标准库解析清单。资源中保存 223 + 16 字节的物理格号和
// 清单原文，运行时分别核对共享头文件和随程序交付的 JSON。
import assert from 'node:assert/strict';
import { readFileSync, writeFileSync } from 'node:fs';

const bytes = readFileSync(process.argv[2]);
const pack = JSON.parse(bytes.toString('utf8'));
for (const [key, value] of Object.entries({
    schema: 2, id: 'H.starmoon', version: '0.5.0', cell: 256, columns: 8, rows: 29,
    facing: 'right', baseline: 250, hit: 'alpha',
})) assert.equal(pack[key], value, key);

// 过渡只扩展显示格，动作编号、原画范围与节奏仍按 v1 校验。
const actions = [
    ['idle.stand', 4, 4, true], ['touch.swat', 4, 10], ['walk.edge', 10, 24, true],
    ['touch.pat', 7, 24], ['drag.hold', 5, 24, true], ['fall', 4, 24, true],
    ['h.glide', 8, 24, true], ['land', 5, 24], ['idle.look', 8, 8],
    ['h.starplay', 8, 8], ['idle.rest', 8, 4], ['edge.peek', 8, 4, true],
    ['edge.climb', 8, 12, true], ['edge.hang', 8, 6, true], ['idle.front', 8, 4, true],
    ['idle.loaf', 8, 4, true], ['touch.hover', 8, 8], ['run.edge', 8, 24, true],
    ['h.pounce', 8, 8], ['touch.chase', 16, 24], ['touch.highfive', 12, 12],
    ['idle.wash', 12, 8], ['idle.yawn', 12, 8], ['play.roll', 12, 8],
    ['h.flutter', 12, 12], ['h.sneeze', 12, 12],
];
let start = 0;
assert.deepEqual(pack.actions, actions.map(([id, count, fps, loop = false], i) => {
    const action = { id, code: i + 1, start, count, fps, loop };
    start += count;
    return action;
}), 'actions');
assert.equal(start, 223);
assert.deepEqual(pack.transitions, [
    { id: 'settle', start: 223, count: 4, fps: 24 },
    { id: 'turn', start: 227, count: 4, fps: 24 },
    { id: 'stalk', start: 231, count: 4, fps: 24 },
    { id: 'miss', start: 235, count: 4, fps: 24 },
], 'transitions');

let next = 0;
const map = Array.from({ length: start + 16 }, (_, tile) => {
    if (tile === 46) return 0;
    if ([150, 162, 174, 186, 198, 210].includes(tile)) return 94;
    return next++;
});
assert.equal(next, pack.columns * pack.rows);
assert.deepEqual(pack.cellMap, map, 'cellMap');
writeFileSync(process.argv[3], Buffer.concat([Buffer.from(pack.cellMap), bytes]));
