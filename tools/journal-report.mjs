// Validate the three Windows journal pages from WM_PRINTCLIENT. The second
// file is the same capture composited over a 32-pixel dark surround.
import assert from 'node:assert/strict';
import { lstatSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { readRegular } from '../assets/tools/pack-info.mjs';
import { decode } from '../assets/tools/png.mjs';

function capture(folder, name, pad) {
  const path = join(folder, name);
  const entry = lstatSync(path);
  assert.ok(entry.isFile() && entry.nlink === 1 && entry.size < 8 * 1024 * 1024, name + ': journal file');
  const { width, height, data } = decode(readRegular(path, 8), false, (w, h) => {
    const scale = (w - 2 * pad) / 514;
    assert.ok(scale >= 1 && scale <= 3 && Math.abs(h - 2 * pad - 544 * scale) <= 1, name + ': journal size');
  });
  const scale = (width - 2 * pad) / 514;
  const px = n => pad + Math.round(n * scale);
  // Measure visible area in logical square points. No assumption about
  // typeface, antialiasing or a particular character's outline.
  function area(x, y, w, h, match) {
    let count = 0;
    const endX = px(x + w), endY = px(y + h);
    for (let v = px(y); v < endY; ++v) {
      for (let u = px(x); u < endX; ++u) {
        const i = 4 * (v * width + u);
        if (data[i + 3] > 240 && match(data[i], data[i + 1], data[i + 2])) ++count;
      }
    }
    return count / (scale * scale);
  }
  const dark = (r, g, b) => Math.max(r, g, b) < 155;
  function label(x, y, w, h, what) {
    const ink = area(x, y, w, h, dark);
    assert.ok(ink >= 20 && ink < w * h * .65, name + ': missing ' + what);
  }
  const close = [455, 18, 36, 36];
  assert.ok(area(...close, (r, g, b) => Math.max(r, g, b) < 112) > 5 &&
    area(...close, (r, g, b) => Math.min(r, g, b) > 212) > 50, name + ': close control');
  label(83, 18, 220, 38, 'title');
  label(45, 492, 425, 26, 'status');
  // All three pages have the same pack portrait at the same location.
  const portrait = [];
  for (let y = 16; y < 60; y += 2) for (let x = 27; x < 71; x += 2) {
    const i = 4 * (px(y) * width + px(x));
    portrait.push(data[i], data[i + 1], data[i + 2]);
  }
  const colorful = (r, g, b) => Math.max(r, g, b) - Math.min(r, g, b) > 48;
  assert.ok(area(26, 15, 45, 45, colorful) > 45, name + ': portrait');
  if (name.includes('-collection')) {
    assert.ok(area(82, 110, 48, 48, (r, g, b) => r > b + 68 && g > b + 18) > 50 &&
      area(231, 110, 52, 48, (r, g, b) => g > r + 36 && g > b + 10) > 50 &&
      area(381, 113, 54, 44, (r, g, b) => b > g + 36 && b > r + 16) > 30, name + ': gift illustrations');
    for (const x of [34, 185, 336]) label(x, 185, 144, 26, 'gift count');
    label(35, 270, 274, 26, 'outing');
    label(329, 269, 137, 28, 'explore action');
    label(35, 322, 444, 21, 'collection detail');
    label(176, 407, 162, 26, 'memory navigation');
  } else {
    function permission(y, what) {
      // Both standard and themed Win32 checkboxes have a visible outline.
      assert.ok(area(42, y, 14, 30, (r, g, b) => Math.max(r, g, b) < 212) > 2, name + ': ' + what + ' checkbox');
      label(66, y, 290, 30, what + ' caption');
    }
    permission(102, 'memory');
    label(42, 146, 428, 24, 'scope');
    label(42, 178, 428, 24, 'revocation');
    label(176, 423, 162, 25, 'collection navigation');
    if (name.includes('-consent')) {
      assert.ok(area(205, 261, 104, 104, colorful) > 230, name + ': consent portrait');
      // The permission page has no sharing, correction or deletion rows.
      assert.ok(area(36, 239, 119, 144, dark) < 4 && area(361, 239, 111, 144, dark) < 4,
        name + ': controls before consent');
    } else {
      permission(249, 'share');
      label(36, 299, 442, 24, 'observations');
      for (const x of [35, 142, 249, 356]) label(x + 6, 348, x === 356 ? 108 : 88, 24, 'correction or forget action');
    }
  }
  return { width, height, data, portrait };
}

function checkPair(front, back, name) {
  const { width, height, data } = front;
  assert.ok(back.width === width + 64 && back.height === height + 64, name + ': mismatched surround size');
  assert.equal(data[3], 0, name + ': missing transparent corner');
  for (const x of [16, back.width - 16]) {
    const i = 4 * (Math.floor(back.height / 2) * back.width + x);
    assert.ok(back.data[i + 3] === 255 && Math.max(...back.data.subarray(i, i + 3)) < 120, name + ': dark surround');
  }
  // saveWindow copies the opaque interior directly into the backdrop. The
  // rounded mask, monitor scale and text rasterizer can vary between runs.
  for (let y = 32; y < height - 32; ++y) {
    const i = 4 * (y * width + 32), j = 4 * ((y + 32) * back.width + 64);
    const length = 4 * (width - 64);
    assert.ok(data.subarray(i, i + length).equals(back.data.subarray(j, j + length)), name + ': different backdrop content');
  }
}

export function checkJournalImages(directory) {
  assert.ok(lstatSync(dirname(directory)).isDirectory() && lstatSync(directory).isDirectory(),
    'expected a Windows journal directory without a link');
  let other;
  for (const pack of ['star', 'qingya']) {
    let first;
    for (const page of ['collection', 'consent', 'memory']) {
      const name = pack + '-' + page;
      const front = capture(directory, name + '.png', 0);
      const back = capture(directory, name + '-dark.png', 32);
      checkPair(front, back, name);
      first ??= front.portrait;
      const distance = p => p.reduce((sum, channel, i) => sum + Math.abs(channel - front.portrait[i]), 0) / p.length;
      assert.ok(distance(first) < 10, name + ': inconsistent pack portrait');
      if (other) assert.ok(distance(other) > 10, name + ': repeated pack portrait');
    }
    other = first;
  }
}
