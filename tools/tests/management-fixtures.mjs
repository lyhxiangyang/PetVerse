// Independent synthetic fixtures. Do not reuse a host report or a native image.
import { readFileSync } from 'node:fs';
import { join } from 'node:path';
import { decode, encode, surface } from '../../assets/tools/png.mjs';

export const management = {
  items: ['查看身份卡…', '改名…', '设置', '暂停自主活动', '手势帮助', '找回桌宠', '退出 PetVerse'],
  packs: ['starmoon', 'qingya'], timeout_ms: 12000, menu_play_samples: 0, help_play_samples: 0,
  resume: true, tray: true, preview: true, hidden: true, no_play: true, keyboard: true, focus: true,
  cancel: true, stale: true, capability: true, invite: true, manual_zero: true, jump: true, bubble: true, rhythm: true,
};

// Deliberately abstract glyphs and paper. Sample the authorised portraits at
// quarter-pixel intervals independently of the checker's area-averaging code.
const portraits = new Map();
function stamp(image, role, left, top, side) {
  if (!portraits.has(role)) {
    const pack = role === 'star' ? 'starmoon' : 'qingya';
    portraits.set(role, decode(readFileSync(join(import.meta.dirname, '../../assets', pack, 'portrait.png'))));
  }
  const src = portraits.get(role);
  for (let y = 0; y < side; y++) for (let x = 0; x < side; x++) {
    const k = 4 * ((top + y) * image.width + left + x), sum = [0, 0, 0];
    for (let v = 0.125; v < 1; v += 0.25) for (let u = 0.125; u < 1; u += 0.25) {
      const i = 4 * (Math.floor((y + v) * src.height / side) * src.width + Math.floor((x + u) * src.width / side));
      const a = src.data[i + 3] / 255;
      for (let c = 0; c < 3; c++) sum[c] += src.data[i + c] * a + image.data[k + c] * (1 - a);
    }
    for (let c = 0; c < 3; c++) image.data[k + c] = Math.round(sum[c] / 16);
  }
}

export function managementPage(role, variant, backing = 2, { face = role, text = role } = {}) {
  const mac = variant > 150, narrow = variant === 308;
  const scale = mac ? backing : variant / 100;
  const px = n => Math.round(n * scale);
  const image = surface(px(mac ? variant : 524), px(mac ? narrow ? 446 : 478 : 426));
  const paper = 0xfffbf2ff;
  function fill(x, y, w, h, colour, glyphs = false) {
    for (let row = px(y); row < px(y + h); row++) for (let col = px(x); col < px(x + w); col++) {
      if (!glyphs || (row % 17 < 10 && (col + (text === 'star' ? 0 : 4)) % 11 < 3)) {
        image.data.writeUInt32BE(colour, 4 * (row * image.width + col));
      }
    }
  }
  const ink = (...rect) => fill(...rect, 0x352a41ff, true);
  const confirm = (...rect) => {
    fill(...rect, 0x645086ff);
    fill(...rect, paper, true);
  };
  fill(0, 0, image.width / scale, image.height / scale, paper);
  if (mac) {
    fill(44, 7, 24, 60, 0xc84a55ff);
    ink(84, 52, 110, 33);
    ink(variant - 58, 46, 28, 28);
    confirm(variant - 142, narrow ? 363 : 395, 110, 38);
    if (!narrow) ink(43, 126, 238, 186);
    ink(narrow ? 31 : 344, 92, 245, narrow ? 257 : 289);
    ink(narrow ? 26 : 341, narrow ? 365 : 397, 120, 34);
    stamp(image, face, px(narrow ? 202 : 226), px(narrow ? 46 : 30), px(narrow ? 34 : 68));
  } else {
    fill(404, 3, 30, 64, 0xd35344ff);
    ink(102, 34, 142, 30);
    ink(463, 34, 36, 36);
    confirm(311, 350, 164, 47);
    ink(29, 154, 212, 163);
    ink(283, 154, 212, 163);
    ink(52, 353, 168, 40);
    fill(36, 41, 56, 56, 0xeee5ffff);
    stamp(image, face, px(36), px(41), px(56));
  }
  return image;
}

export function managementPictures(mac = true, scale = 2) {
  const files = new Map();
  for (const role of ['star', 'qingya']) for (const variant of mac ? [308, 636] : [100, 150]) {
    files.set(role + '-' + variant + '.png', encode(managementPage(role, variant, scale)));
  }
  return files;
}
