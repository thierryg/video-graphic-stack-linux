#!/usr/bin/env node
// loopctl.mjs - v4l2loopback-ctl in Node.js. Same commands as examples/c/loopctl.c.
//   make -C native && node loopctl.mjs list
import { closeSync, openSync, readFileSync, readdirSync, writeFileSync } from 'node:fs';
import { createRequire } from 'node:module';

const { ioctl, writeMapped } = createRequire(import.meta.url)('./native/ioctl.node');
const SYSFS = '/sys/devices/virtual/video4linux';
const [OUT, CAPTURE] = [2, 1];
const KEEP_FORMAT = 0x0098f900, TIMEOUT = KEEP_FORMAT + 2, TIMEOUT_IMAGE_IO = KEEP_FORMAT + 3;

// Multiplications, because the bit operators of JavaScript are signed 32-bit.
const ioc = (dir, type, nr, size) => dir * 2 ** 30 + size * 65536 + type.charCodeAt(0) * 256 + nr;
const REQ = {
  VERSION: ioc(2, '~', 0, 4), ADD: ioc(1, '~', 1, 72), REMOVE: ioc(1, '~', 2, 4), QUERY: ioc(3, '~', 3, 72),
  G_FMT: ioc(3, 'V', 4, 208), S_FMT: ioc(3, 'V', 5, 208), REQBUFS: ioc(3, 'V', 8, 20),
  QUERYBUF: ioc(3, 'V', 9, 88), G_PARM: ioc(3, 'V', 21, 204), S_CTRL: ioc(3, 'V', 28, 8),
};
// Offsets in struct v4l2_loopback_config
const OFFSET = { min_width: 40, max_width: 44, min_height: 48, max_height: 52, max_buffers: 56, max_openers: 60 };
const ANNOUNCE_ALL = 68;

function opened(path, fn) {
  const fd = openSync(path, 'r+');
  try { return fn(fd); } finally { closeSync(fd); }
}
const control = (fn) => opened('/dev/v4l2loopback', fn);

function number(dev) {
  const m = /^\/dev\/video(\d+)$/.exec(dev ?? '');
  if (!m) throw new Error(`${dev} is not /dev/videoN`);
  return Number(m[1]);
}
const attribute = (nr, name) => readFileSync(`${SYSFS}/video${nr}/${name}`, 'utf8').trim();
const capsOf = (nr) => attribute(nr, 'format') || 'any';

function setControl(fd, id, value) {
  const b = Buffer.alloc(8);
  b.writeUInt32LE(id, 0);
  b.writeInt32LE(value, 4);
  ioctl(fd, REQ.S_CTRL, b);
}

function query(fd, nr) {
  const b = Buffer.alloc(72);
  b.writeInt32LE(nr, 0);
  b.writeInt32LE(-1, 4);
  ioctl(fd, REQ.QUERY, b);
  const c = { label: b.toString('utf8', 8, 40).split('\0')[0], exclusive_caps: b.readInt32LE(ANNOUNCE_ALL) ? 0 : 1 };
  for (const [k, o] of Object.entries(OFFSET)) c[k] = b.readUInt32LE(o);
  return c;
}

function setFps(dev, fps) {
  const m = /^(\d+)(?:\/(\d+))?$/.exec(fps);
  if (!m || !Number(m[1]) || m[2] === '0') throw new Error(`bad rate ${fps}`);
  writeFileSync(`${SYSFS}/video${number(dev)}/format`, `@${m[1]}/${m[2] ?? 1}`);
}

const commands = {
  version() {
    const b = Buffer.alloc(4);
    control((fd) => ioctl(fd, REQ.VERSION, b));
    console.log(`${b[2]}.${b[1]}.${b[0]}`);
  },
  list() {
    control((fd) => {
      let names = [];
      try { names = readdirSync(SYSFS); } catch { /* no virtual device */ }
      for (const nr of names.map((n) => Number(n.slice(5))).sort((a, b) => a - b)) {
        let c;
        try { c = query(fd, nr); } catch { continue; }
        console.log([`/dev/video${nr}`, c.label, attribute(nr, 'state'), capsOf(nr)].join('\t'));
      }
    });
  },
  add(...args) {
    const b = Buffer.alloc(72);
    for (const o of [0, 4, ANNOUNCE_ALL]) b.writeInt32LE(-1, o);
    for (const a of args) {
      const [key, value] = [a.split('=', 1)[0], a.slice(a.indexOf('=') + 1)];
      if (a.startsWith('/')) [0, 4].forEach((o) => b.writeInt32LE(number(a), o));
      else if (key === 'name') Buffer.from(value).copy(b, 8, 0, 31);
      else if (key === 'exclusive_caps') b.writeInt32LE(Number(value) ? 0 : 1, ANNOUNCE_ALL);
      else if (key in OFFSET) b.writeUInt32LE(Number(value), OFFSET[key]);
      else throw new Error(`unknown option ${a}`);
    }
    if (b.readUInt32LE(OFFSET.max_buffers) > 32) throw new Error('max_buffers must be at most 32');
    console.log(`/dev/video${control((fd) => ioctl(fd, REQ.ADD, b))}`);
  },
  delete: (dev) => control((fd) => ioctl(fd, REQ.REMOVE, number(dev))),      // by value
  query(dev) {
    const nr = number(dev), c = control((fd) => query(fd, nr));
    console.log(`device: /dev/video${nr}\nname: ${c.label}\nwidth: ${c.min_width}-${c.max_width}\n`
      + `height: ${c.min_height}-${c.max_height}\nmax_buffers: ${c.max_buffers}\n`
      + `max_openers: ${c.max_openers}\nexclusive_caps: ${c.exclusive_caps}`);
  },
  'get-caps': (dev) => console.log(capsOf(number(dev))),
  'set-caps'(dev, caps) {
    if (caps === 'any') { opened(dev, (fd) => setControl(fd, KEEP_FORMAT, 0)); return; }
    const m = /^(.{4}):(\d+)x(\d+)(?:@(\S+))?$/.exec(caps ?? '');
    if (!m) throw new Error('expected FOURCC:WIDTHxHEIGHT[@FPS]');
    const f = Buffer.alloc(208);
    f.writeUInt32LE(OUT, 0);
    f.writeUInt32LE(Number(m[2]), 8);
    f.writeUInt32LE(Number(m[3]), 12);
    f.write(m[1], 16, 'latin1');
    opened(dev, (fd) => { ioctl(fd, REQ.S_FMT, f); setControl(fd, KEEP_FORMAT, 1); });
    if (m[4]) setFps(dev, m[4]);
  },
  'get-fps'(dev) {
    const p = Buffer.alloc(204);
    opened(dev, (fd) => {
      p.writeUInt32LE(OUT, 0);
      try { ioctl(fd, REQ.G_PARM, p); } catch { p.fill(0).writeUInt32LE(CAPTURE, 0); ioctl(fd, REQ.G_PARM, p); }
    });
    console.log(`${p.readUInt32LE(16)}/${p.readUInt32LE(12)}`);
  },
  'set-fps': setFps,
  'timeout-image'(dev, ms, file) {
    const picture = readFileSync(file);
    opened(dev, (fd) => setControl(fd, TIMEOUT_IMAGE_IO, 1));       // acts on the next open
    opened(dev, (fd) => {
      const f = Buffer.alloc(208), r = Buffer.alloc(20), b = Buffer.alloc(88);
      f.writeUInt32LE(OUT, 0);
      ioctl(fd, REQ.G_FMT, f);
      ioctl(fd, REQ.S_FMT, f);
      const size = f.readUInt32LE(28);
      if (picture.length !== size) throw new Error(`${file}: expected ${size} bytes`);
      [1, OUT, 1].forEach((v, i) => r.writeUInt32LE(v, i * 4));
      ioctl(fd, REQ.REQBUFS, r);
      b.writeUInt32LE(OUT, 4);
      b.writeUInt32LE(1, 60);
      ioctl(fd, REQ.QUERYBUF, b);
      writeMapped(fd, b.readUInt32LE(64), b.readUInt32LE(72), picture);
    });
    opened(dev, (fd) => setControl(fd, TIMEOUT, Number(ms)));
  },
};

const [name, ...args] = process.argv.slice(2);
try {
  if (!Object.hasOwn(commands, name ?? '')) throw new Error(`usage: loopctl.mjs ${Object.keys(commands).join('|')} ...`);
  commands[name](...args);
} catch (e) {
  console.error(`loopctl: ${e.message}`);
  process.exit(1);
}
