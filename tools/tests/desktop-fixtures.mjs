// Deliberately synthetic. No host reports, window metadata or profile files.
import { encode, surface } from '../../assets/tools/png.mjs';

export const desktop = {
  api: 1, events: 102, runtime: 'macos', input: 'synthetic', precision: 'unavailable',
  packs: ['starmoon', 'qingya'], sizes: [96, 104], exact_frames: 0,
  safety: [[100, 399, true], [100, 400, false], [101, 0, false], [0, 0, true]],
  reset: true, risk: true, hidden: true, protected: true,
  daily: [3, 4], touch: true, drag: true, windows: true, switch: true,
  dialog: [[7, 1, 2], [8, 2, 0], [8, 2, 0], [0, 0, 0]], stale: -7,
  timeout: true, interrupt: true, focus: true,
  trip: [[false, 0, 0, 0], [true, 0, 0, 0], [false, 0, 1, 0], [false, 0, 1, 0]],
  gift: 2, collection: true,
  memory: [[15, 0, 0, 0], [31, 1, 0, 0], [63, 1, 0, 2], [63, 1, 0, 2], [15, 0, 0, 0]],
  forget: true, isolated: true,
};

export function desktopPicture(ask, scale = 2) {
  const image = surface(200 * scale, 120 * scale);
  function rectangle(x, y, w, h, color) {
    for (let row = y * scale; row < (y + h) * scale; ++row) {
      for (let col = x * scale; col < (x + w) * scale; ++col) {
        image.data.writeUInt32BE(color, 4 * (row * image.width + col));
      }
    }
  }
  rectangle(8, 8, 184, 104, 0xfff2deff);
  rectangle(160, 18, 8, 16, 0x402030ff);
  rectangle(24, 42, ask ? 88 : 136, 10, 0x452935ff);
  if (ask) {
    rectangle(40, 82, 34, 8, 0x255a54ff);
    rectangle(124, 82, 34, 8, 0x255a54ff);
  }
  return image;
}

export function desktopPictures(scale = 2) {
  const files = new Map(), lines = {};
  for (const pack of ['star', 'qingya']) {
    for (const state of ['ask', 'reply']) {
      const name = pack + '-' + state;
      const line = { width: 200, height: 120, close: [152, 16, 24, 20] };
      if (state === 'ask') Object.assign(line, { accept: [24, 74, 66, 24], later: [108, 74, 66, 24] });
      lines[name] = line;
      files.set(name + '.png', encode(desktopPicture(state === 'ask', scale)));
    }
  }
  return files.set('layout.json', Buffer.from(JSON.stringify({ scale, lines })));
}
