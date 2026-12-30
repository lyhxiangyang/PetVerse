import assert from 'node:assert/strict';
import test from 'node:test';
import { checkManagement } from '../check-native-report.mjs';
import { management } from './management-fixtures.mjs';

test('management 仅收二十项，拒绝缺失、嵌套、类型替身和额外数据', () => {
  checkManagement(management);
  assert.equal(Object.keys(management).length, 20);
  for (const value of [null, undefined, true, 1, 'true', [], {}, { management }]) {
    assert.throws(() => checkManagement(value), /management/);
  }
  for (const [key, expected] of Object.entries(management)) {
    const { [key]: _, ...rest } = management;
    const wrong = Array.isArray(expected) ?
      [expected.slice(1), expected.toReversed(), expected.with(0, expected[1]), [...expected, expected[0]]] :
      [true, false, 0, -1, 1, 11999, 12000, 12001, -0, NaN, Infinity].filter(v => !Object.is(v, expected));
    const field = new RegExp('management\\.' + key);
    assert.throws(() => checkManagement(rest), field);
    for (const value of [null, undefined, String(expected), {}, [], ...wrong]) {
      assert.throws(() => checkManagement({ ...management, [key]: value }), field);
    }
    assert.throws(() => checkManagement(Object.assign(Object.create({ [key]: expected }), rest)), /management/);
  }
  for (const key of ['manual', 'menu_switch', 'actions', 'instance_id', 'input', 'extra']) {
    assert.throws(() => checkManagement({ ...management, [key]: true }), /unexpected management/);
  }
});

test('正式管理标题、位置和两包顺序固定，预览、LOCAL 和键盘列表不得混入', () => {
  const { items } = management;
  for (const index of items.keys()) {
    for (const item of ['查看身份卡...', '改名...', '恢复自主活动', '键盘操作…', '包内表演', '摸一摸',
      '击掌', '结束预览', '切换伙伴', '设置(&S)', '—', false, 0, { title: items[index] }]) {
      assert.throws(() => checkManagement({ ...management, items: items.with(index, item) }), /management\.items/);
    }
  }
  assert.throws(() => checkManagement({ ...management, packs: ['star', 'qingya'] }), /management\.packs/);
});
