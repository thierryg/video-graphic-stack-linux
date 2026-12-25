// browser-camera-test.mjs - prove that Chrome or Chromium sees a virtual camera:
// start it headless, enumerate the devices, open the one whose label matches,
// and measure the frame rate. It drives the DevTools protocol directly over a
// pipe, so there is no npm dependency.
//   node browser-camera-test.mjs "Virtual Camera" [chrome-binary]
//
// Privacy: only the camera whose label contains the given text is opened.
import { spawn } from 'node:child_process';
import { createServer } from 'node:http';
import { mkdtempSync, rmSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';

const label = process.argv[2] ?? 'Virtual Camera';
const chrome = process.argv[3] ?? process.env.CHROME ?? 'google-chrome';
const profile = mkdtempSync(join(tmpdir(), 'camtest-'));

// getUserMedia needs a secure context: https:// or http://localhost.
const server = createServer((_, res) => res.end('<!doctype html><video autoplay muted playsinline></video>'));
await new Promise((r) => server.listen(0, '127.0.0.1', r));
const origin = `http://localhost:${server.address().port}`;

const proc = spawn(chrome, ['--headless=new', '--no-first-run', `--user-data-dir=${profile}`,
  '--remote-debugging-pipe', 'about:blank'], { stdio: ['ignore', 'ignore', 'ignore', 'pipe', 'pipe'] });
const pending = new Map();
let id = 0, acc = '';
proc.stdio[4].on('data', (d) => {
  acc += d;
  const parts = acc.split('\0');
  acc = parts.pop();
  for (const p of parts) {
    const m = JSON.parse(p);
    pending.get(m.id)?.(m);
    pending.delete(m.id);
  }
});
const send = (method, params = {}, sessionId) => new Promise((ok, ko) => {
  pending.set(++id, (m) => (m.error ? ko(new Error(m.error.message)) : ok(m.result)));
  proc.stdio[3].write(JSON.stringify({ id, method, params, sessionId }) + '\0');
});

async function inPage(wanted) {     // runs inside the browser
  const cams = (await navigator.mediaDevices.enumerateDevices()).filter((d) => d.kind === 'videoinput');
  const cam = cams.find((d) => d.label.includes(wanted));
  if (!cam) return { labels: cams.map((c) => c.label), error: 'not found' };
  const stream = await navigator.mediaDevices.getUserMedia({ video: { deviceId: { exact: cam.deviceId } } });
  const video = document.querySelector('video');
  video.srcObject = stream;
  await video.play();
  let frames = 0;
  const count = () => { frames++; video.requestVideoFrameCallback(count); };
  video.requestVideoFrameCallback(count);
  const t0 = performance.now();
  await new Promise((r) => setTimeout(r, 3000));
  const fps = frames * 1000 / (performance.now() - t0);
  const { width, height, frameRate } = stream.getVideoTracks()[0].getSettings();
  stream.getTracks().forEach((t) => t.stop());
  return { labels: cams.map((c) => c.label), opened: cam.label, width, height, frameRate, measuredFps: Number(fps.toFixed(1)) };
}

let code = 1;
const guard = setTimeout(() => { console.error('timeout'); proc.kill(); process.exit(1); }, 30000);
try {
  await send('Browser.grantPermissions', { origin, permissions: ['videoCapture'] });
  const { targetId } = await send('Target.createTarget', { url: origin });
  const { sessionId } = await send('Target.attachToTarget', { targetId, flatten: true });
  await new Promise((r) => setTimeout(r, 1000));
  const r = await send('Runtime.evaluate', { expression: `(${inPage})(${JSON.stringify(label)})`, awaitPromise: true, returnByValue: true }, sessionId);
  if (r.exceptionDetails) throw new Error(r.exceptionDetails.exception?.description ?? r.exceptionDetails.text);
  console.log(JSON.stringify(r.result.value, null, 2));
  code = r.result.value.measuredFps > 0 ? 0 : 1;
} catch (e) {
  console.error(e.message);
} finally {
  clearTimeout(guard);
  await send('Browser.close').catch(() => {});
  server.close();
  await new Promise((r) => (proc.exitCode ?? proc.signalCode) !== null ? r() : proc.once('exit', r));
  // Helper processes may still write to the profile for a moment.
  try { rmSync(profile, { recursive: true, force: true, maxRetries: 10, retryDelay: 200 }); }
  catch { console.error(`could not remove ${profile}`); }
}
process.exit(code);
