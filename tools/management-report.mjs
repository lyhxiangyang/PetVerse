import assert from 'node:assert/strict';
import { fields } from './native-pack.mjs';

// Only the SINGLE management suite can supply this top-level report. The
// LOCAL switch and preview's manual menu keep their own independent checks.
export function checkManagement(actual) {
  assert.ok(actual && typeof actual === 'object' && !Array.isArray(actual), 'expected a management object');
  const required = {
    items: ['查看身份卡…', '改名…', '设置', '暂停自主活动', '手势帮助', '找回桌宠', '退出 PetVerse'],
    packs: ['starmoon', 'qingya'], timeout_ms: 12000, menu_play_samples: 0, help_play_samples: 0,
    resume: true, tray: true, preview: true, hidden: true, no_play: true, keyboard: true, focus: true,
    cancel: true, stale: true, capability: true, invite: true, manual_zero: true, jump: true,
    bubble: true, rhythm: true,
  };
  fields(actual, required, 'management.');
  assert.ok(Object.keys(actual).length === Object.keys(required).length &&
    Object.keys(required).every(key => Object.hasOwn(actual, key)), 'unexpected management data');
}
