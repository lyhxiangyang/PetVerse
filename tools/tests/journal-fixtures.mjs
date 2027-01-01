// Synthetic geometry only. No fonts, assets or captured user interfaces.
import { copy, encode, surface } from '../../assets/tools/png.mjs';

export function journalPair(pack, page, scale = 1, omit = '', shift = 0) {
  const panel = surface(Math.round(514 * scale), Math.round(544 * scale));
  const color = pack === 'star' ? 0x8664e2ff : 0xf2a731ff;
  function rect(x, y, width, height, rgba) {
    const px = value => Math.round(value * scale);
    for (let v = px(y); v < px(y + height); v++) {
      const from = 4 * (v * panel.width + px(x));
      const to = 4 * (v * panel.width + px(x + width));
      for (let i = from; i < to; i += 4) panel.data.writeUInt32BE(rgba, i);
    }
  }
  function ink(x, y, width) {
    for (let n = 0; n < width; n += 9) rect(x + n + shift, y - shift, 5, 10 + shift, 0x38285aff);
  }
  rect(0, 0, 514, 544, 0xf8f5ffff);
  rect(0, 0, 4, 4, 0);
  rect(28, 17, 40, 41, color);
  ink(88, 30, 58);
  if (omit !== 'close') ink(469, 33, 8);
  ink(207, 501, 96);
  if (page === 'collection') {
    if (omit !== 'star') rect(94, 120, 24, 26, 0xfec94aff);
    rect(239, 121, 30, 24, 0x56ce93ff);
    rect(388, 119, 38, 26, 0x865ebaff);
    for (const x of [63, 214, 365]) ink(x, 192, 85);
    ink(41, 275, 155);
    if (omit !== 'explore') ink(368, 279, 61);
    ink(47, 327, 259);
    ink(222, 414, 75);
  } else if (page === 'old') {
    // The former single sheet had four behaviour toggles and a memory row.
    ink(42, 95, 340);
    for (const x of [38, 260]) for (const y of [220, 260]) {
      rect(x, y, 9, 9, 0x777777ff);
      ink(x + 15, y, 127);
    }
    ink(45, 320, 160);
    ink(45, 433, 340);
  } else {
    if (omit !== 'grant') rect(43, 112, 9, 9, 0x777777ff);
    ink(72, 112, 163);
    ink(49, 153, 400);
    ink(49, 185, 290);
    ink(210, 430, 94);
    if (page === 'consent') {
      if (omit !== 'portrait') rect(220, 264, 72, 94, color);
      if (omit === 'early') ink(75, 350, 45);
    } else {
      if (omit !== 'share') rect(43, 259, 9, 9, 0x777777ff);
      ink(72, 259, 160);
      if (omit !== 'counts') ink(44, 307, 372);
      for (const x of [50, 157, 264, 371]) if (x !== 371 || omit !== 'forget') ink(x, 353, 58);
    }
  }
  const board = surface(panel.width + 64, panel.height + 64);
  board.data.fill(Buffer.from([35, 38, 62, 255]));
  copy(board, panel, 32, 32);
  return [encode(panel), encode(board)];
}

export function journalPictures(scale = 1, shift = 0) {
  const files = new Map();
  for (const pack of ['star', 'qingya']) for (const page of ['collection', 'consent', 'memory']) {
    const [plain, dark] = journalPair(pack, page, scale, '', shift);
    files.set(pack + '-' + page + '.png', plain);
    files.set(pack + '-' + page + '-dark.png', dark);
  }
  return files;
}
