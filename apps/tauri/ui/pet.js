import { Container, ImageSource, Rectangle, Sprite, Texture, Ticker, WebGLRenderer, VERSION } from 'pixi.js';
import 'pixi.js/unsafe-eval'; // prewritten shader sync functions, no runtime eval

const { invoke } = window.__TAURI__.core;
const report = (kind, data) => invoke('report', { kind, data });
const fail = (error) => report('error', String(error?.message ?? error));
window.addEventListener('error', (event) => fail(event.message));
window.addEventListener('unhandledrejection', (event) => fail(event.reason));

async function start() {
  const options = await invoke('options');
  const { pixels, points, columns, actions, sha256, interaction } = options.pack;
  const clips = new Map(actions.map(clip => [clip.key, clip]));
  const canvas = document.querySelector('canvas');
  const renderer = new WebGLRenderer();
  await renderer.init({
    canvas, width: points, height: points, resolution: pixels / points,
    backgroundAlpha: 0, antialias: false, autoDensity: true, hello: false,
    skipExtensionImports: true, gcActive: false, eventMode: 'none'
  });
  // Pixi's resource scheduler installs a system ticker even without Application.
  // The only resident texture never expires. Don't wake up at monitor frequency.
  for (const ticker of [Ticker.system, Ticker.shared]) {
    ticker.autoStart = false;
    ticker.stop();
  }

  const atlas = new Image();
  atlas.src = options.pack.atlas;
  await atlas.decode();
  if (atlas.naturalWidth !== pixels * columns || atlas.naturalHeight !== atlas.naturalWidth)
    throw new Error('Invalid texture atlas');
  const source = new ImageSource({ resource: atlas, scaleMode: 'nearest', autoGenerateMipmaps: false });
  const tiles = Array.from({ length: columns ** 2 }, (_, i) => new Texture({
    source, frame: new Rectangle(i % columns * pixels, Math.floor(i / columns) * pixels, pixels, pixels)
  }));
  const stage = new Container(), sprite = new Sprite(tiles[0]);
  sprite.width = sprite.height = points;
  stage.addChild(sprite);

  const frames = [], modes = [], visibility = [], captures = new Set();
  let timer, base = options.scene, failed = 0;
  function visible() { visibility.push([Date.now(), document.visibilityState]); }
  if (options.record) {
    visible();
    document.addEventListener('visibilitychange', visible);
  }
  canvas.addEventListener('webglcontextlost', () => { failed++; });
  canvas.addEventListener('webglcontextrestored', () => play(base));

  function play(mode, once = false) {
    clearTimeout(timer);
    const clip = clips.get(mode) ?? clips.get('idle'), t0 = performance.now();
    if (options.record) modes.push([Date.now(), clip.key]);
    let previous = -1;
    function tick() {
      const step = Math.floor((performance.now() - t0) * clip.fps / 1000);
      if (once && step >= clip.frames.length) { play(base); return; }
      if (step !== previous) {
        const index = clip.frames[step % clip.frames.length];
        sprite.texture = tiles[index];
        renderer.render(stage);
        previous = step;
        if (options.record) frames.push([Date.now(), index]);
        if (options.check && [0, 11, 16, 36, 46].includes(index) && !captures.has(index)) {
          captures.add(index);
          invoke('proof', { tile: index, image: canvas.toDataURL('image/png').split(',')[1] });
        }
      }
      if (clip.fps) {
        const due = t0 + (step + 1) * 1000 / clip.fps;
        timer = setTimeout(tick, Math.max(1, Math.ceil(due - performance.now())));
      }
    }
    tick();
  }

  window.petAction = (action) => {
    if (action === -3) {
      clearTimeout(timer);
      report('end', { frames, modes, visibility, failed });
    } else if (action === -1) play(interaction, true);
    else if (action >= 0) {
      base = actions[action]?.key ?? 'idle';
      play(base);
    }
  };
  play(base);
  if (options.record) await report('ready', {
    engine: 'Tauri / PixiJS ' + VERSION + ' / ' + renderer.gl.getParameter(renderer.gl.VERSION),
    pixels: [renderer.gl.drawingBufferWidth, renderer.gl.drawingBufferHeight],
    viewport: [innerWidth, innerHeight], dpr: devicePixelRatio,
    alpha: renderer.gl.getContextAttributes().alpha, sha256
  });
}

start().catch(fail);
