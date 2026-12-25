// vcam-feed.mjs - write generated frames to a v4l2loopback device from pure
// JavaScript. The format is set first with v4l2-ctl; the module then accepts
// plain write() calls, one frame per call.
//   node vcam-feed.mjs /dev/video10 640x480 30 [frames]
import { execFileSync } from 'node:child_process';
import { openSync, writeSync, closeSync } from 'node:fs';
import { setTimeout as sleep } from 'node:timers/promises';

const [dev = '/dev/video10', size = '640x480', rate = '30', count = '0'] = process.argv.slice(2);
const [w, h] = size.split('x').map(Number);
if (!(w > 0 && h > 0) || w % 2 || !(Number(rate) > 0)) throw new Error('usage: vcam-feed.mjs DEVICE WxH FPS [FRAMES]');

const fd = openSync(dev, 'r+');
execFileSync('v4l2-ctl', ['-d', dev, `--set-fmt-video-out=width=${w},height=${h},pixelformat=YUYV`]);
const frame = Buffer.alloc(w * h * 2);
let run = true;
process.on('SIGINT', () => { run = false; });

const start = performance.now();
let n = 0;
for (; run && (!Number(count) || n < Number(count)); n++) {
  const cx = w / 2 + Math.cos(n / 20) * w / 4, cy = h / 2 + Math.sin(n / 20) * h / 4, r2 = (h / 6) ** 2;
  for (let y = 0, i = 0; y < h; y++) {
    for (let x = 0; x < w; x += 2, i += 4) {
      const inside = (x - cx) ** 2 + (y - cy) ** 2 < r2;
      frame[i] = frame[i + 2] = inside ? 200 : 40;    // Y
      frame[i + 1] = inside ? 60 : 150;               // Cb
      frame[i + 3] = inside ? 170 : 110;              // Cr
    }
  }
  writeSync(fd, frame);
  await sleep(Math.max(0, start + (n + 1) * 1000 / Number(rate) - performance.now()));
}
closeSync(fd);
console.log(`${n} frames`);
