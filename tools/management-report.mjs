import assert from 'node:assert/strict';
import { createHash } from 'node:crypto';
import { lstatSync, readdirSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { readRegular } from '../assets/tools/pack-info.mjs';
import { decode } from '../assets/tools/png.mjs';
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

// Logical coordinates of the actual first pages. Never infer the expected
// portrait or DPI from a submitted file, control description or companion.
const pages = {
  308: { size: [308, 446], face: [202, 46, 34], body: [32, 92, 240, 246],
    keyboard: [40, 372, 92, 20], close: [254, 50, 20, 20], confirm: [190, 370, 62, 24] },
  636: { size: [636, 478], face: [226, 30, 68], body: [346, 92, 246, 273],
    keyboard: [355, 404, 92, 20], close: [582, 50, 20, 20], confirm: [518, 402, 62, 24] },
  windows: { size: [524, 426], face: [36, 41, 56], body: [29, 154, 212, 163],
    keyboard: [72, 361, 120, 24], close: [470, 41, 22, 22], confirm: [340, 360, 100, 24] },
};

const portraits = {
  star: ['starmoon', '0dd1c4467a08ffde6037965d16514fc25a912521c616a78f0294d4aa2f7d1a72'],
  qingya: ['qingya', 'b5dded6d9a2e07e32ad90450f1e743e17e01ac5e03a9bb0206335119984cf51c'],
};
const references = new Map();

// Average original portrait pixels over each destination pixel. Composite
// transparent edges over the ivory page (Mac) or lavender disc (Windows).
function portrait(role, side, mac) {
  const key = role + side;
  if (references.has(key)) return references.get(key);
  const [pack, digest] = portraits[role];
  const bytes = readRegular(join(import.meta.dirname, '../assets', pack, 'portrait.png'), 8);
  assert.equal(createHash('sha256').update(bytes).digest('hex'), digest, role + ' portrait digest');
  const { data, width, height } = decode(bytes);
  assert.deepEqual([width, height], [512, 512]);
  const background = mac ? [255, 251, 242] : [238, 229, 255];
  const ref = Buffer.alloc(3 * side * side);
  const edge = n => Math.round(n * width / side);
  for (let y = 0; y < side; y++) for (let x = 0; x < side; x++) {
    const sum = [0, 0, 0];
    let count = 0;
    for (let j = edge(y); j < edge(y + 1); j++) for (let i = edge(x); i < edge(x + 1); i++) {
      const k = 4 * (j * width + i), a = data[k + 3];
      for (let c = 0; c < 3; c++) sum[c] += data[k + c] * a + background[c] * (255 - a);
      count++;
    }
    for (let c = 0; c < 3; c++) ref[3 * (y * side + x) + c] = Math.round(sum[c] / (255 * count));
  }
  references.set(key, ref);
  return ref;
}

function checkPortrait({ width, data }, role, face, scale, mac) {
  const [left, top, side] = face.map(n => Math.round(n * scale));
  const ref = portrait(role, side, mac);
  let error = 0;
  for (let y = 0; y < side; y++) for (let x = 0; x < side; x++) {
    const i = 4 * ((top + y) * width + left + x);
    assert.ok(data[i + 3] >= 248, 'invisible portrait');
    for (let c = 0; c < 3; c++) error += Math.abs(data[i + c] - ref[3 * (y * side + x) + c]);
  }
  const mean = error / ref.length;
  assert.ok(mean < 16, 'expected ' + role + ' portrait, mean error ' + mean.toFixed(2));
  return mean;
}

function region({ width, data }, rect, scale, kind, peer) {
  const [left, top, w, h] = rect.map(n => Math.round(n * scale));
  // A nearest-neighbour enlargement repeats entire columns at one or
  // more phases of each two- or three-pixel group. Text must be redrawn.
  const phases = new Array(scale === 1.5 ? 3 : scale).fill(0);
  let ink = 0, paper = 0, changed = 0, rows = 0;
  for (let y = top; y < top + h; y++) {
    let strokes = 0;
    for (let x = left; x < left + w; x++) {
      const i = 4 * (y * width + x);
      assert.ok(data[i + 3] >= 240, 'invisible ' + kind);
      const r = data[i], g = data[i + 1], b = data[i + 2];
      if (kind === 'bookmark' ? r > 150 && r - g >= 60 && r - b >= 45 : r + 2 * g + b < 600) {
        ink++;
        strokes++;
      }
      if (r + 2 * g + b > 780) paper++;
      if (peer && Math.abs(g - peer.data[i + 1]) >= 48) changed++;
      if (x > left && Math.abs(g - data[i - 3]) >= 48) phases[x % phases.length]++;
    }
    if (strokes >= 2 * scale) rows++;
  }
  const area = w * h;
  if (kind === 'bookmark') assert.ok(ink > area * 0.72, 'missing bookmark');
  else if (kind === 'confirm') assert.ok(ink > area * 0.45 && paper > area * 0.025, 'missing confirmation button');
  else {
    assert.ok(ink > area * 0.025 && paper > area * 0.5 && rows > h * 0.24, 'missing visible ' + kind);
    if (kind === 'help text') assert.ok(phases.every(n => n > area * 0.005), 'incorrect text raster scale');
    // Swapping in the right portrait on a copy of the other character's
    // page is insufficient. Their part-specific help text must also differ.
    if (peer) assert.ok(changed > area * 0.005, 'repeated help text from ' + peer.name);
  }
}

export function checkManagementImages(directory, mac = true) {
  assert.ok(lstatSync(dirname(directory)).isDirectory() && lstatSync(directory).isDirectory(),
    'expected a management directory without a link');
  const files = new Set(readdirSync(directory));
  const evidence = {};
  let backing;
  for (const variant of mac ? [308, 636] : [100, 150]) {
    const page = mac ? pages[variant] : pages.windows;
    let peer;
    for (const role of ['star', 'qingya']) {
      const name = role + '-' + variant + '.png';
      assert.ok(files.delete(name), name + ': missing management image');
      try {
        const file = join(directory, name);
        assert.equal(lstatSync(file).nlink, 1, 'unexpected link');
        const image = decode(readRegular(file, 8), false, (w, h) => {
          const scale = mac ? backing ?? w / page.size[0] : variant / 100;
          assert.ok((!mac || scale === 1 || scale === 2) &&
            w === scale * page.size[0] && h === scale * page.size[1], 'unexpected dimensions or scale');
          if (mac) backing = scale;
        });
        const scale = image.width / page.size[0];
        const mean = checkPortrait(image, role, page.face, scale, mac);
        region(image, mac ? [46, 12, 20, 50] : [406, 8, 26, 54], scale, 'bookmark');
        region(image, mac ? [84, 52, 106, 33] : [102, 34, 120, 30], scale, 'title');
        region(image, page.body, scale, 'help text', peer);
        for (const kind of ['keyboard', 'close', 'confirm']) region(image, page[kind], scale, kind);
        if (!mac) region(image, [283, 154, 212, 163], scale, 'right page');
        if (variant === 636) region(image, [43, 126, 238, 180], scale, 'summary');
        evidence[name] = { size: [image.width, image.height], scale, portraitError: Number(mean.toFixed(2)) };
        peer = { name, data: image.data };
      } catch (error) {
        throw new Error(name + ': ' + (error.syscall ? error.code : error.message));
      }
    }
  }
  assert.equal(files.size, 0, 'unexpected management files');
  return evidence;
}
