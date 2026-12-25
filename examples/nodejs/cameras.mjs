// cameras.mjs - cameras and their formats. Node.js has no ioctl(), so sysfs
// gives the topology and v4l2-ctl (v4l-utils) gives the formats.
//   node cameras.mjs [--json]
import { execFileSync } from 'node:child_process';
import { readFileSync, readdirSync, realpathSync, existsSync } from 'node:fs';
import { dirname, basename } from 'node:path';

const CLASS = '/sys/class/video4linux';
const read = (p) => { try { return readFileSync(p, 'utf8').trim(); } catch { return ''; } };

function usbParent(node) {
  let d;
  try { d = realpathSync(`${CLASS}/${node}/device`); } catch { return null; }
  for (; d.startsWith('/sys/devices/'); d = dirname(d)) {
    if (existsSync(`${d}/idVendor`)) {
      return { id: `${read(`${d}/idVendor`)}:${read(`${d}/idProduct`)}`, port: basename(d), mbps: Number(read(`${d}/speed`)) };
    }
  }
  return null;
}

export function parseFormats(text) {
  const formats = [];
  for (const line of text.split('\n')) {
    let m;
    if ((m = line.match(/^\s*\[\d+\]: '(.{4})' \((.*)\)/))) formats.push({ fourcc: m[1], description: m[2], sizes: [] });
    else if ((m = line.match(/Size: (?:Discrete (\d+x\d+)|\w+ (.*))/))) formats.at(-1)?.sizes.push({ size: m[1] ?? m[2], fps: [] });
    else if ((m = line.match(/\(([\d.]+) fps\)/))) formats.at(-1)?.sizes.at(-1)?.fps.push(Number(m[1]));
  }
  return formats;
}

export function cameras() {
  if (!existsSync(CLASS)) return [];
  return readdirSync(CLASS).filter((n) => /^video\d+$/.test(n))
    .sort((a, b) => a.slice(5) - b.slice(5))
    .map((n) => {
      let formats = [];
      try {
        formats = parseFormats(execFileSync('v4l2-ctl', ['-d', `/dev/${n}`, '--list-formats-ext'],
          { encoding: 'utf8', stdio: ['ignore', 'pipe', 'ignore'] }));
      } catch { /* not a capture node, or v4l2-ctl is missing */ }
      return { node: `/dev/${n}`, name: read(`${CLASS}/${n}/name`), usb: usbParent(n), formats };
    });
}

if (process.argv[1] === import.meta.filename || process.argv[1]?.endsWith('cameras.mjs')) {
  const list = cameras();
  if (process.argv.includes('--json')) console.log(JSON.stringify(list, null, 2));
  else for (const c of list) {
    console.log(`${c.node}  ${c.name}  ${c.usb ? `usb ${c.usb.id} port ${c.usb.port} ${c.usb.mbps} Mbit/s` : 'virtual or non-USB'}`);
    for (const f of c.formats) console.log(`  ${f.fourcc}: ${f.sizes.map((s) => `${s.size}@${Math.max(...s.fps, 0)}`).join(' ')}`);
  }
}
