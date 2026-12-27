// 星月 • original layered illustration in a 512-unit square. No source image is read.
import { createCanvas, Path2D } from '@napi-rs/canvas';

const S = 2, TAU = 2 * Math.PI;
const { sin, cos, sqrt, max, min, abs } = Math;
let p, seed = 12056;
const rand = () => ((seed = Math.imul(1664525, seed) + 1013904223 >>> 0) / 4294967296);

function layer(draw) {
  const prev = p, c = createCanvas(512 * S, 512 * S);
  p = c.getContext('2d');
  p.scale(S, S);
  p.lineCap = p.lineJoin = 'round';
  draw();
  p = prev;
  return c;
}
function transform(x, y, angle, dx, dy, sx, sy, draw) {
  p.save();
  p.translate(x + dx, y + dy);
  p.rotate(angle);
  p.scale(sx, sy);
  p.translate(-x, -y);
  draw();
  p.restore();
}
function put(c, x = 0, y = 0, angle = 0, dx = 0, dy = 0, sx = 1, sy = 1) {
  transform(x, y, angle, dx, dy, sx, sy, () => p.drawImage(c, 0, 0, 512, 512));
}
function grad(g, colors) {
  colors.forEach((c, i) => {
    if (Array.isArray(c)) g.addColorStop(...c);
    else g.addColorStop(i / (colors.length - 1), c);
  });
  return g;
}
function light(x, y, r, ...colors) {
  return grad(p.createRadialGradient(x, y, 0, x, y, r), colors);
}
function tint(x, y, a, b, ...colors) {
  return grad(p.createLinearGradient(x, y, a, b), colors);
}
function paint(path, fill, stroke, width = 1) {
  if (fill) { p.fillStyle = fill; p.fill(path); }
  if (stroke) { p.strokeStyle = stroke; p.lineWidth = width; p.stroke(path); }
  return path;
}
function oval(x, y, a, b, fill, angle = 0, stroke, width) {
  const path = new Path2D();
  path.ellipse(x, y, a, b, angle, 0, TAU);
  return paint(path, fill, stroke, width);
}
const shape = (d, ...styles) => paint(new Path2D(d), ...styles);
const line = (d, stroke, width) => shape(d, null, stroke, width);
function clip(path, f) {
  p.save(); p.clip(path); f(); p.restore();
}
function soft(x, y, w, h, color, alpha = 1) {
  p.save(); p.globalAlpha *= alpha;
  p.translate(x, y); p.scale(w, h);
  oval(0, 0, 1, 1, light(0, 0, 1, color, color + '00'));
  p.restore();
}

// Draw tufts in a curving field, with broken rim hairs crossing the silhouette.
function fur(path, rect, angle, length = 7, density = 0.23, white = '#ffedff') {
  const [x, y, w, h] = rect;
  const fields = Array.from({ length: 6 }, () => new Path2D());
  const ends = [new Path2D(), new Path2D()];
  for (let i = 0; i < w * h * density; i++) {
    const a = x + rand() * w, b = y + rand() * h;
    if (!p.isPointInPath(path, a * S, b * S)) continue;
    const theta = angle(a, b) + (rand() - 0.5) * 0.78;
    const size = length * (0.25 + rand());
    const u = cos(theta) * size, v = sin(theta) * size;
    const f = fields[Math.floor(rand() * 6)];
    f.moveTo(a, b);
    f.quadraticCurveTo(a + u * 0.42 - v * 0.12, b + v * 0.42 + u * 0.12, a + u, b + v);
    if (!p.isPointInPath(path, (a + u) * S, (b + v) * S)) {
      const e = ends[+(rand() < 0.68)];
      e.moveTo(a, b); e.lineTo(a + u * 0.85, b + v * 0.85);
    }
  }
  clip(path, () => {
    for (let i = 0; i < 6; i++) {
      p.globalAlpha = [0.09, 0.08, 0.15, 0.08, 0.13, 0.20][i];
      paint(fields[i], null, i < 3 ? '#160d36' : white, [1.3, 0.55, 0.67, 1.1, 0.64, 0.45][i]);
    }
  });
  paint(ends[0], null, '#49356f70', 0.83);
  paint(ends[1], null, '#c3aeeb78', 0.59);
}
const outward = (x, y) => (a, b) => Math.atan2(b - y, a - x) + 0.19 * sin(0.081 * a + 0.043 * b);

function star(x, y, size, turn = 0) {
  transform(x, y, turn, 0, 0, size / 32, size / 32, () => {
    p.translate(x, y);
    soft(0, 0, 48, 49, '#ffc560', 0.56);
    shape('M-4 -29 Q0 -38 4 -29 Q8 -9 16 -8 L29 -4 Q37 0 29 5 Q9 9 8 16 L4 29 Q0 38 -5 28 Q-10 9 -16 8 L-29 4 Q-38 0 -29 -4 Q-8 -8 -4 -29Z',
      tint(-9, -24, 5, 28, '#fffedd', '#ffdf84', '#ffb03b', '#d77629'), '#fff3c4', 2.6);
    shape('M0 -27 Q3 -3 26 0 Q2 2 0 26 Q-2 2 -26 0 Q-2 -2 0 -27Z', '#fff7ac');
    oval(-3, -5, 4.2, 5.7, '#ffffff', 0.58);
  });
}

const tail = layer(() => {
  const d = 'M370 261 C424 215 369 176 347 142 C295 58 408 8 441 89 Q447 103 435 106 C383 51 354 101 389 134 C445 183 491 246 402 304Z';
  const a = shape(d, tint(360, 70, 424, 222, '#b69fe9', '#645499', '#332751', '#564789', '#291f47'), '#271b47', 3);
  clip(a, () => {
    line('M334 104 Q357 5 445 80', '#dcd2ffbb', 22);
    line('M348 82 C324 170 465 174 416 255', '#c8a3ff51', 13);
    line('M432 94 C391 44 347 87 376 128', '#190f3366', 9);
  });
  fur(a, [324, 44, 136, 229], (x, y) => y < 120 ? Math.atan2(x - 390, 93 - y) : -2.11 + sin(y / 37) * 0.32, 8, 0.30);
});
const body = layer(() => {
  const a = shape('M162 375 C142 306 226 199 326 184 C421 165 473 258 450 348 Q442 383 421 405 C379 445 215 437 162 375Z',
    light(326, 191, 238, '#9886d6', '#625091', '#413168', '#271c49', '#191231'), '#271b44', 3.5);
  clip(a, () => {
    soft(424, 241, 85, 81, '#aa9ee6', 0.62);
    line('M280 194 C435 139 484 278 440 369', '#decaff6b', 11);
  });
  fur(a, [145, 175, 320, 255], (x, y) => 0.54 + (y - 198) * 0.004 + 0.38 * sin(y / 31), 11);
  const c = shape('M120 316 C125 347 137 396 186 433 Q191 426 193 425 L208 439 Q215 424 229 434 Q275 419 284 345Z',
    tint(187, 349, 180, 431, '#523e78', '#b59bd1', '#ecdeff', '#ac8cc9'));
  fur(c, [118, 317, 172, 121], (x) => 1.62 + (205 - x) * 0.006, 9);
});
function foot(back) {
  return layer(() => {
    const path = shape('M67 431 C70 400 120 353 152 360 C182 366 177 412 166 433 Q158 454 119 453 Q59 458 67 431Z',
      light(103, 391, 74, back ? '#7261a8' : '#8c77c3', '#4c3b7c', '#322355', '#211439'), '#251a43', 3.5);
    clip(path, () => {
      soft(132, 371, 50, 33, '#211931', 0.79);
      line('M67 432 C68 411 93 381 110 379', '#d1befa87', 8);
    });
    fur(path, [65, 356, 123, 103], (x, y) => 2.36 + (104 - x) * 0.011 + (409 - y) * 0.009, 7);
    for (let i = 0; i < 3; i++) {
      const x = 80 + i * 21, y = i === 1 ? 438 : 437;
      const toe = oval(x, y, 12 + 1.5 * i, 15 + (i === 1 ? 2 : 0),
        light(x - 5, y - 6, 24, '#f0dcff', '#cbb4e6', '#8e72ad', '#594077'), 0.38, '#47325c', 1.4);
      fur(toe, [x - 15, y - 19, 33, 35], () => 1.89, 4, 0.34);
      oval(x - 4, y - 8, 3.2, 1.9, '#fff1feaa', -0.72);
    }
  });
}
const forepaw = foot(false), hindpaw = foot(true);
const wing = layer(() => {
  const d = 'M274 315 C354 306 328 218 396 237 C441 248 464 269 478 321 C453 295 426 301 414 343 Q393 319 372 352 Q348 329 326 360 Q289 355 274 315Z';
  const w = shape(d, tint(378, 239, 399, 350, '#f6e3ff', '#a58acb', '#8166aa', '#cfb1ee', '#e7d4ff'), '#4b316e', 5);
  clip(w, () => {
    shape('M278 342 Q337 323 363 251 Q343 348 314 384Z', '#56368299');
    shape('M364 248 Q394 267 411 341 Q375 284 364 248Z', '#6a4c9955');
    shape('M359 240 Q423 245 486 317 Q425 278 359 240Z', '#6d4e9c78');
    line('M368 246 Q342 321 326 358 M368 246 Q359 296 372 354 M372 242 Q399 267 414 343', '#634589', 5);
    line('M370 246 Q347 320 328 358 M371 246 Q362 295 375 354 M374 243 Q403 268 417 341', '#dec4f6aa', 3);
    soft(359, 255, 41, 43, '#ffe0f9', 0.46);
    soft(304, 331, 69, 89, '#271847', 0.62);
  });
  fur(w, [275, 230, 204, 136], (x) => 1.62 - (x - 365) * 0.008, 5, 0.14);
  line('M274 315 C354 306 328 218 396 237 C441 248 464 269 478 321', '#c1a1dc', 10);
  line('M283 313 C354 304 337 221 397 236 Q452 249 475 311', '#f5dcff', 4);
  line('M477 320 C453 295 426 301 414 343 Q393 319 372 352 Q348 329 326 360', '#e1c4f3', 3.4);
});
const ear = layer(() => {
  const e = shape('M101 261 Q48 208 74 128 C87 89 129 139 153 203Z',
    light(82, 146, 106, '#af95e1', '#614c95', '#392555', '#251739'), '#33234d', 3.5);
  fur(e, [58, 111, 99, 148], (x) => -1.97 + (x - 88) * 0.008, 9, 0.32);
  const inner = shape('M101 239 Q70 183 90 139 Q109 143 135 211Z',
    tint(85, 148, 120, 218, '#744d87', '#d29dd5', '#f8c3e5', '#8661ab'), '#382454', 3.2);
  fur(inner, [74, 130, 70, 110], (x) => -1.65 - sin(x / 15) * 0.45, 7, 0.26);
  line('M69 191 Q65 104 96 120', '#ebd9ff99', 4);
  shape('M112 224 L89 215 L97 209 L87 198 Q100 195 118 209Z', '#dbc3ef');
});
const horn = layer(() => {
  const h = shape('M117 209 C106 156 169 166 161 122 Q165 111 176 127 C202 162 149 186 158 213Z',
    tint(127, 150, 164, 189, '#fffac9', '#ffdf85', '#e79242', '#9b502b'), '#653958', 3.8);
  clip(h, () => {
    line('M122 211 C126 153 177 173 166 119', '#fff4ab', 8);
    line('M117 177 Q133 173 155 201 M139 159 Q154 160 165 182 M156 148 Q172 149 176 160',
      '#af5c227d', 3.8);
    line('M117 173 Q133 170 155 197 M139 156 Q154 157 167 178 M157 145 Q172 145 178 157',
      '#fff0a0b0', 2.4);
    oval(166, 130, 2.5, 7, '#fffede', -0.23);
  });
});
const head = layer(() => {
  const a = shape('M82 286 L69 290 Q78 272 89 262 C93 212 129 187 174 182 L166 164 Q187 164 201 181 Q219 159 232 170 L224 182 C271 183 302 220 306 257 L322 271 L311 274 Q326 291 322 301 L313 298 C319 347 267 377 195 377 C118 377 66 345 77 310 L65 315Z',
    light(165, 193, 182, '#8d7cc2', '#5f5296', '#45366f', '#312353', '#231737'), '#312049', 4.5);
  clip(a, () => {
    soft(97, 229, 107, 139, '#ae9de6', 0.69);
    soft(208, 199, 78, 45, '#aca5f9', 0.37);
    soft(289, 235, 68, 92, '#937cd1', 0.48);
    line('M69 301 C87 181 212 141 290 209', '#efdaff5d', 14);
  });
  fur(a, [63, 160, 269, 222], outward(192, 250), 9.5, 0.32);
  const b = shape('M86 312 Q91 291 117 288 Q143 294 163 284 Q194 271 227 285 Q244 292 271 287 Q297 290 306 315 Q301 367 196 374 Q99 373 86 312Z',
    light(170, 300, 127, '#f8e8ff', '#e3d1f0', '#cfb9df', '#a18abe'));
  fur(b, [80, 274, 231, 103], outward(196, 285), 9, 0.23);
  for (const s of [-1, 1]) {
    const x = 194 + s * 81;
    soft(x, 311, 34, 21, '#ef7f9a', 0.86);
    soft(x, 309, 26, 11, '#ffacb4', 0.81);
    for (let j = 0; j < 3; j++)
      oval(x + 8 * (j - 1), 311 + j % 2, 1.8, 4.5, '#ffdfd7a0', 0.51);
    for (const [u, v, r] of [[45, 211, 3.3], [57, 219, 2.9], [68, 207, 4.0]]) {
      oval(194 + s * u, v, r, r, '#ffce76', 0, '#a75847', 0.9);
      oval(193 + s * u, v - 1, 0.44 * r, 0.44 * r, '#fff5b8');
    }
  }
  soft(194, 212, 37, 37, '#ffc45a', 0.26);
  shape('M206 192 A21 21 0 1 0 214 222 Q187 231 188 207 Q189 194 206 192Z',
    tint(189, 190, 201, 233, '#fffbc1', '#ffde78', '#ffa03f'), '#ffe5a5', 1.6);
  line('M189 195 Q178 204 183 217', '#ffffd7', 2.9);
  oval(193.5, 293, 4.5, 3.1, '#4d3054');
  oval(192.4, 291.8, 1.7, 0.9, '#edc9c6');
});

function eye(x, y, side, openness, gaze) {
  const h = max(openness, 0.08);
  transform(x, y, side * 0.08, 0, 0, 1, 1, () => {
    p.translate(x, y);
    if (openness < 0.35) {
      line('M-19 5 Q-2 -12 19 5', '#261630', 6.2);
      line('M-16 10 Q-2 0 15 9', '#ffced5', 2.8);
      return;
    }
    soft(0, 0, 37, 42, '#130b27', 0.75);
    const top = (1 - h) * 9;
    const sclera = oval(0, top, 24.5, 27 * h, tint(0, -31, 3, 28, '#98676b', '#fde6cb', '#fffbde'), 0, '#261829', 3.6);
    clip(sclera, () => {
      p.translate(-side * 4 + gaze, 0);
      oval(0, -1, 21.9, 29, tint(0, -17, 3, 26, '#261322', '#462130', '#984424', '#ed9b36', '#ffeb82'), 0, '#422037', 2.2);
      for (let j = 0; j < 16; j++) {
        const u = 0.26 + j * 0.17;
        const path = new Path2D();
        path.moveTo(17 * cos(u), 21 * sin(u));
        path.lineTo(20 * cos(u), 25 * sin(u));
        paint(path, null, '#ffe77d8c', 1.4);
      }
      oval(0, -6, 16.7, 23, light(1, 13, 20, '#672f2e', '#301622', '#170e21'));
      oval(-2, -14, 19.6, 9.5, tint(-4, -26, 0, -7, '#e8dbff88', '#dcd0ff00'), -0.29);
      oval(8, -11, 7.6, 6.8, '#fffef2', -0.45);
      oval(-9, 6, 3.4, 3.2, '#fff6e4');
      oval(-6, 20, 5.2, 2.8, '#ffe38b', 0.32);
    });
    if (h > 0.94) line('M-3 -28 Q-16 -28 -23 -12', '#2b172899', 1.8);
  });
}

function face(blink, smile, gaze) {
  eye(133, 269, -1, blink, gaze);
  eye(254, 269, 1, blink, gaze);
  if (smile > 0.08) {
    transform(194, 309, 0, 0, 0, 1, smile, () => {
      shape('M176 309 Q194 303 211 309 Q203 352 176 309Z', '#5c2140', '#3c1a34', 2.2);
      shape('M183 318 Q192 310 203 317 Q197 333 183 318Z', '#ff8c9b');
    });
  }
  line('M169 302 Q174 316 194 305 Q213 317 220 302', '#40263d', 4.4);
  line('M170 305 Q176 316 193 308 M198 308 Q213 317 219 306', '#fff5e651', 1.2);
}
function pulse(t, center, width) {
  const d = min(abs(t - center), 1 - abs(t - center));
  return d > width ? 0 : 0.5 + 0.5 * cos(Math.PI * d / width);
}

export function renderFrame(action, index, total) {
  const t = index / total, a = t * TAU, active = action === 'active';
  const breathe = sin(a), lean = sin(a - 0.6), wave = sin(a + 0.9);
  const u = min(1, max(0, (t - 0.12) / 0.62));
  const jump = active ? 4 * u * (1 - u) : 0;
  const crouch = active ? pulse(t, 0.095, 0.095) + 0.82 * pulse(t, 0.765, 0.083) : 0;
  const lift = -38 * jump + 8 * crouch;
  const flap = active ? sin(3 * a - 0.52) : sin(a - 0.8);
  const blink = 1 - (active ? pulse(t, 0.78, 0.061) : pulse(t, 0.6875, 0.083));
  const joy = active ? pulse(t, 0.456, 0.323) : 0;
  const image = layer(() => {
    const shade = 1 - jump * 0.58;
    soft(264, 451, 206 - 42 * jump, 22, '#211539', 0.43 * shade);
    soft(181, 454, 111, 12, '#1c1030', 0.65 * shade);
    soft(379, 440, 85, 12, '#241534', 0.55 * shade);
    for (const [x, size] of [[103, 48], [221, 57], [385, 42]])
      soft(x, x === 385 ? 437 : 452, size, 6.8, '#1f1535', 0.72 * shade);
    transform(247, 313, -0.04 * jump * wave, active ? -12 * jump : 0, lift, 1, 1, () => {
      transform(395, 230, 0.09 * wave + 0.10 * jump * cos(a), 0, -3 * breathe, 1, 1, () => {
        put(tail);
        star(436, 97, 27 + 2.4 * sin(a * 2) + 4.5 * joy, 0.18 * lean);
      });
      put(body, 268, 423, 0.019 * lean, 0, -crouch * 6, 1 + crouch * 0.06, 1 + 0.022 * breathe - 0.058 * crouch);
      put(hindpaw, 154, 365, 0.24 * jump - 0.19, 282 + 6 * jump, -20 - jump * 5, 0.88, 0.98);
      put(wing, 274, 315, 0.061 - 0.12 * flap - jump * 0.27, -157, -14 + 3 * lean, -0.48, 0.76);
      put(wing, 274, 315, -0.025 + (active ? 0.27 : 0.068) * flap - 0.21 * jump, -2, 4 - 5 * breathe, 0.98, 1);
      put(forepaw, 142, 370, 0.12 + 0.39 * jump, 1 - 11 * jump, 5 - 5 * jump - crouch * 7, 0.93, 1.01);
      put(forepaw, 142, 370, 0.042 - 0.49 * jump, 121 + 12 * jump, 3 - 9 * jump - crouch * 7, 1.14, 1.03);
      soft(197, 363, 123, 50, '#180f30', 0.67);
      const tilt = 0.145 + 0.036 * lean + (active ? 0.113 * sin(a * 2) - 0.18 * jump : 0);
      transform(193, 295, tilt, -4 * lean, -6 * breathe - 15 * jump + 9 * crouch, 1, 1, () => {
        const twitch = active ? 0.13 * flap : 0.16 * pulse(t, 0.33, 0.11);
        put(ear, 122, 220, -0.01 - twitch);
        put(ear, 122, 220, 0.16 + 0.045 * wave, 144, 0, -1.02, 1);
        put(horn, 139, 204, -0.08);
        put(horn, 139, 204, -0.19, 113, -3, 1.06, 1);
        put(head);
        face(blink, joy, 1.6 * wave);
      });
      if (active) {
        for (let j = 0; j < 6; j++) {
          const age = (t + 1 - 0.21 - (j % 3) * 0.102) % 1;
          if (age > 0.48) continue;
          const f = age / 0.48, size = sin(Math.PI * f) * (j % 2 ? 9 : 14);
          const x = j < 3 ? 70 - 32 * f + (j % 2) * 38 : 323 + 67 * f + (j % 2) * 22;
          const y = (j < 3 ? 218 : 179) - 104 * f + (j % 3 - 1) * 23;
          star(x, y, size, a * 0.39 + j * 0.74);
        }
      }
    });
  });
  const c = createCanvas(384, 384), ctx = c.getContext('2d');
  ctx.imageSmoothingQuality = 'high';
  ctx.drawImage(image, 0, 0, c.width, c.height);
  return c;
}
