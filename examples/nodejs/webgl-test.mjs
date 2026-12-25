// webgl-test.mjs - run web/webgl.html and web/webgpu.html in a headless Chrome.
//   node webgl-test.mjs [chrome-binary]
// Chrome generates the camera itself (--use-fake-device-for-media-stream):
// no physical camera is opened.
import { spawn } from 'node:child_process';
import { createServer } from 'node:http';
import { mkdtempSync, readFileSync, rmSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';

const web = new URL('../web/', import.meta.url);
const chrome = process.argv[2] ?? process.env.CHROME ?? 'google-chrome';
const profile = mkdtempSync(join(tmpdir(), 'webgl-'));
const server = createServer((q, res) => {
  const name = { '/webgl.html': 'webgl.html', '/webgpu.html': 'webgpu.html' }[q.url];
  res.writeHead(name ? 200 : 404, { 'content-type': 'text/html' }).end(name && readFileSync(new URL(name, web)));
});
await new Promise((r) => server.listen(0, '127.0.0.1', r));
const origin = `http://localhost:${server.address().port}`;
const proc = spawn(chrome, ['--headless=new', '--no-first-run', `--user-data-dir=${profile}`, '--remote-debugging-pipe',
  '--use-fake-device-for-media-stream', '--use-fake-ui-for-media-stream',
  '--enable-unsafe-swiftshader',            // allow software WebGL when there is no GPU
  ...(process.env.CHROME_FLAGS?.split(' ') ?? []),
  'about:blank'], { stdio: ['ignore', 'ignore', 'ignore', 'pipe', 'pipe'] });
const pending = new Map();
let id = 0, acc = '';
proc.stdio[4].on('data', (d) => {
  const parts = (acc += d).split('\0');
  acc = parts.pop();
  for (const p of parts) { const m = JSON.parse(p); pending.get(m.id)?.(m); pending.delete(m.id); }
});
const send = (method, params = {}, sessionId) => new Promise((ok, ko) => {
  pending.set(++id, (m) => (m.error ? ko(new Error(m.error.message)) : ok(m.result)));
  proc.stdio[3].write(JSON.stringify({ id, method, params, sessionId }) + '\0');
});
async function inPage(url, fn) {
  const { targetId } = await send('Target.createTarget', { url });
  const { sessionId } = await send('Target.attachToTarget', { targetId, flatten: true });
  await new Promise((r) => setTimeout(r, 1500));
  const r = await send('Runtime.evaluate', { expression: `(${fn})()`, awaitPromise: true, returnByValue: true }, sessionId);
  if (r.exceptionDetails) throw new Error(r.exceptionDetails.exception?.description ?? r.exceptionDetails.text);
  return r.result.value;
}

const guard = setTimeout(() => { console.error('timeout'); proc.kill(); process.exit(1); }, 45000);
let code = 1;
try {
  const webgl = await inPage(`${origin}/webgl.html`, async () => {
    const { gl, canvas, start, select, effects } = window.demo;
    const ext = gl.getExtension('WEBGL_debug_renderer_info');
    const cam = await start(), result = { renderer: gl.getParameter(ext ? ext.UNMASKED_RENDERER_WEBGL : gl.RENDERER) };
    const n = cam.count(), t = performance.now();
    await new Promise((r) => setTimeout(r, 2000));
    result.size = `${canvas.width}x${canvas.height}`;
    result.fps = Number(((cam.count() - n) * 1000 / (performance.now() - t)).toFixed(1));
    result.effects = {};
    for (const e of effects) {          // read a pixel in the same task as the drawing
      select.value = e;
      result.effects[e] = await new Promise((r) => cam.video.requestVideoFrameCallback(() => {
        const px = new Uint8Array(4 * 64);
        gl.readPixels(canvas.width / 2, canvas.height / 2, 64, 1, gl.RGBA, gl.UNSIGNED_BYTE, px);
        r(gl.getError() === 0 && px[3] === 255 ? 'ok' : 'FAILED');
      }));
    }
    cam.video.srcObject.getTracks().forEach((track) => track.stop());
    return result;
  });
  const webgpu = await inPage(`${origin}/webgpu.html`, () => window.run());
  console.log(JSON.stringify({ webgl, webgpu }, null, 2));
  code = webgl.fps > 5 && Object.values(webgl.effects).every((v) => v === 'ok') && webgpu.identical !== false ? 0 : 1;
} catch (e) {
  console.error(e.message);
} finally {
  clearTimeout(guard);
  await send('Browser.close').catch(() => {});
  server.close();
  await new Promise((r) => ((proc.exitCode ?? proc.signalCode) !== null ? r() : proc.once('exit', r)));
  try { rmSync(profile, { recursive: true, force: true, maxRetries: 10, retryDelay: 200 }); } catch { console.error(`could not remove ${profile}`); }
}
process.exit(code);
