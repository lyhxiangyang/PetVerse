// Independent of both the C header and the manifests. These are one-based
// PvFrame action codes in the shipped packs, not logical or physical cells.
import assert from 'node:assert/strict';
import { bindings, checkBuiltinPlay, duration, starId } from './native-pack.mjs';

export const events = [
  // code, event, 星月, 晴芽
  [1000, 'pose.base', 15, 1],
  [1001, 'pose.rest', 16, 3],
  [1002, 'pose.stand', 1, 2],
  [1003, 'travel.walk', 3, 4],
  [1004, 'travel.run', 18, 5],
  [1005, 'drag.hold', 5, 18],
  [1006, 'air.fall', 6, 20],
  [1007, 'air.rise', 44, 19],
  [1008, 'air.glide', 7, 22],
  [1009, 'land', 8, 23],
  [1010, 'edge.peek', 12, 47],
  [1011, 'edge.climb', 13, 48],
  [1012, 'edge.hang', 14, 49],
  [1013, 'touch.pat', 4, 12],
  [1014, 'touch.part', { face: 26, belly: 24, wing: 25, paw: 2 }, { face: 10, sprout: 30, umbrella: 31, boots: 13 }],
  [1015, 'hover.greet', 17, 8],
  [1016, 'invite.offer', 20, 14],
  [1017, 'invite.hit', 21, 15],
  [1018, 'manual', [20, 22, 23, 24, 25, 26], [14, 27, 31, 32, 30, 29, 33]],
  [1019, 'reunion.calm', 83, 50],
  [1020, 'reunion.play', 84, 95],
  [1101, 'drag.catch', 27, 34],
  [1102, 'drag.unhook', 45, 51],
  [1103, 'drag.lift', 46, 17],
  [1104, 'drag.wait', 28, 35],
  [1105, 'place.side', 47, 52],
  [1106, 'place.top', 48, 53],
  [1107, 'throw.up', 29, 54],
  [1108, 'throw.level', 49, 55],
  [1109, 'throw.down', 50, 56],
  [1110, 'air.apex', 51, 21],
  [1111, 'air.ceiling', 52, 57],
  [1112, 'air.wall_up', 53, 58],
  [1113, 'air.wall_down', 54, 59],
  [1114, 'edge.hang_drop', 55, 60],
  [1115, 'land.entry', 56, 61],
  [1116, 'land.place_ledge', 33, 36],
  [1117, 'land.catch_ledge', 34, 37],
  [1118, 'land.climb', 57, 62],
  [1119, 'land.hard', 30, 25],
  [1120, 'land.glide', 58, 26],
  [1121, 'land.soft', 31, 23],
  [1122, 'land.throw', 59, 24],
  [1123, 'ledge.lost', 32, 63],
  [1124, 'ledge.blocked', 60, 6],
  [1125, 'ledge.adjust', 61, 7],
  [1126, 'travel.turn', 62, 64],
  [1127, 'chat.open', 63, 65],
  [1128, 'invite.timeout', 64, 16],
  [1201, 'idle.look', 9, 11],
  [1202, 'idle.play', 10, [30, 27]],
  [1203, 'idle.rest', 11, 28],
  [1204, 'idle.hop', 19, 33],
  [1205, 'idle.tidy', 22, 66],
  [1206, 'idle.stretch', 23, 29],
  [1207, 'idle.roll', 24, 67],
  [1208, 'idle.wave', 25, [8, 32]],
  [1209, 'idle.surprise', 26, 68],
  [1301, 'chat.greet', 4, 8],
  [1302, 'chat.affection', 4, 9],
  [1303, 'chat.joke', 2, 10],
  [1401, 'answer.cozy', 4, 69],
  [1402, 'answer.tidy', 22, 66],
  [1403, 'answer.breeze', 25, 70],
  [1404, 'answer.spark', 10, 71],
  [1405, 'answer.look', 9, 72],
  [1406, 'answer.tap', 2, 73],
  [1407, 'answer.gaze', 17, 74],
  [1408, 'answer.rest', 11, 75],
  [1409, 'answer.surprise', 26, 68],
  [1410, 'answer.hop', 19, 76],
  [1411, 'answer.roll', 24, 67],
  [1412, 'answer.stretch', 23, 29],
  [1501, 'ride.left', 35, 38],
  [1502, 'ride.right', 36, 39],
  [1503, 'ride.up', 37, 40],
  [1504, 'ride.down', 38, 41],
  [1505, 'ride.stop', 39, 42],
  [1506, 'drag.swing', 40, 43],
  [1511, 'echo.first', 41, 44],
  [1512, 'echo.second', 42, 45],
  [1513, 'echo.third', 43, 46],
  [1601, 'roam.fly.ready', 65, 77],
  [1602, 'roam.fly.up', 66, 78],
  [1603, 'roam.fly.down', 67, 79],
  [1604, 'roam.hop.ready', 68, 80],
  [1605, 'roam.hop.up', 69, 81],
  [1606, 'roam.hop.down', 70, 82],
  [1701, 'ledge.hide', 71, 83],
  [1702, 'ledge.reveal', 72, 84],
  [1703, 'ledge.balance', 73, 85],
  [1704, 'ledge.fish', 74, 86],
  [1705, 'ledge.nap', 75, 87],
  [1706, 'corner.nest', 76, 88],
  [1711, 'cross.point', 77, 89],
  [1712, 'cross.ready', 78, 90],
  [1713, 'cross.air', 79, 91],
  [1714, 'cross.land', 80, 92],
  [1801, 'chain.pair', 81, 93],
  [1802, 'chain.repeat', 82, 94],
  [1901, 'bubble.lift', 85, 96],
  [1902, 'bubble.pop', 86, 97],
];

// Checks the declared capabilities only. Trigger and duration witnesses
// belong to the native hosts and the independent core replay.
export function checkBuiltinEvents(m) {
  checkBuiltinPlay(m);
  // Count normal frames only. A reduced pose or transition cannot supply
  // the second image missing from an otherwise static performance.
  for (const action of m.actions) {
    assert.ok(duration(action) <= 60000, action.id + ' duration');
    const cells = action.frames.map(i => m.cellMap ? m.cellMap[i] : i);
    assert.ok(cells.every(i => Number.isInteger(i) && i >= 0 && i < m.columns * m.rows), action.id + ' cell');
    assert.ok(new Set(cells).size >= 2, action.id + ' distinct cells');
  }
  const { event, variants, manual } = bindings(m);
  // The first touch must finish before a marker is offered. The four
  // highlighted answers in the star pack keep their existing FPS clips.
  const retained = m.packId === starId ? [
    ['touch.part.wing', 1000, 189], ['touch.part.paw', 400, 6],
    ['answer.cozy', 709, 21], ['answer.look', 1000, 47], ['answer.tap', 400, 6], ['answer.stretch', 1500, 165],
  ] : [
    ['touch.part.umbrella', 2440, 107], ['touch.part.sprout', 1720, 37], ['touch.part.boots', 915, 102],
  ];
  for (const [key, ms, reduced] of retained) {
    const a = event(key);
    assert.equal(duration(a), ms, key + ' duration');
    assert.equal(a.reduced, reduced, key + ' reduced');
  }
  const code = action => m.actions.indexOf(action) + 1;
  const check = (key, expected) => {
    assert.ok(Object.hasOwn(m.events, key) && Array.isArray(m.events[key]) === Array.isArray(expected),
      key + ' direct binding');
    assert.deepEqual(variants(key).map(code), Array.isArray(expected) ? expected : [expected], key + ' action codes');
  };
  for (const [, key, star, qingya] of events) {
    const expected = m.packId === starId ? star : qingya;
    if (key === 'manual') assert.deepEqual(manual.map(code), expected, 'manual action codes');
    else if (key === 'touch.part') {
      const parts = new Set(Object.values(m.zones).flat().map(area => area.part));
      assert.deepEqual(parts, new Set(Object.keys(expected)), 'touch parts');
      for (const [part, action] of Object.entries(expected)) check(key + '.' + part, action);
    } else check(key, expected);
  }
}
