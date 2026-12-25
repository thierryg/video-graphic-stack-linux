// displays.mjs - outputs and EDID data from sysfs, with hotplug monitoring.
//   node displays.mjs            list once
//   node displays.mjs --watch    also report each connector change
import { readFileSync, readdirSync } from 'node:fs';
import { spawn } from 'node:child_process';

const DRM = '/sys/class/drm';
const read = (p) => { try { return readFileSync(p, 'utf8').trim(); } catch { return ''; } };

export function parseEdid(b) {
  if (b.length < 128 || b.readBigUInt64BE(0) !== 0x00ffffffffffff00n) return null;
  if (b.subarray(0, 128).reduce((a, v) => (a + v) & 255, 0)) return null;     // checksum
  const id = b.readUInt16BE(8);
  const out = {
    vendor: [10, 5, 0].map((s) => String.fromCharCode(64 + ((id >> s) & 31))).join(''),
    year: 1990 + b[17], digital: Boolean(b[20] & 0x80), cm: [b[21], b[22]],
  };
  for (let i = 54; i < 126; i += 18) {
    if (b.readUInt32BE(i) === 0xfc) out.name = b.toString('latin1', i + 5, i + 18).split('\n')[0];
    else if (b.readUInt16LE(i) && !out.native) {
      out.native = `${b[i + 2] | (b[i + 4] & 0xf0) << 4}x${b[i + 5] | (b[i + 7] & 0xf0) << 4}`;
    }
  }
  return out;
}

export function displays() {
  let names = [];
  try { names = readdirSync(DRM); } catch { /* no DRM driver */ }
  return names.filter((n) => /^card\d+-/.test(n)).map((n) => {
    let edid = Buffer.alloc(0);
    try { edid = readFileSync(`${DRM}/${n}/edid`); } catch { /* writeback connector */ }
    return { connector: n, status: read(`${DRM}/${n}/status`), mode: read(`${DRM}/${n}/modes`).split('\n')[0] || null, monitor: parseEdid(edid) };
  });
}

if (process.argv[1]?.endsWith('displays.mjs')) {
  console.table(displays().map(({ monitor: m, ...d }) => ({ ...d, monitor: m?.name ?? m?.vendor ?? '', native: m?.native ?? '', cm: m?.cm.join('x') ?? '' })));
  if (process.argv.includes('--watch')) {
    // The kernel sends a "change" uevent for the card on every hotplug.
    const mon = spawn('udevadm', ['monitor', '--udev', '--subsystem-match=drm'], { stdio: ['ignore', 'pipe', 'inherit'] });
    let last = JSON.stringify(displays());
    mon.stdout.on('data', () => {
      const now = displays(), s = JSON.stringify(now);
      if (s !== last) { last = s; console.log(new Date().toISOString(), now.map((d) => `${d.connector}=${d.status}`).join(' ')); }
    });
  }
}
