//! Feed a v4l2loopback device with a moving RGB gradient.
//!   cargo run --release --bin vcam-feed -- /dev/video10 640 480 30 [frames]
use std::io::{Error, ErrorKind, Write};
use std::time::{Duration, Instant};
use video_examples::{Device, OUTPUT};

fn main() -> std::io::Result<()> {
    let args: Vec<String> = std::env::args().collect();
    let num = |i: usize, d: u32| args.get(i).and_then(|s| s.parse().ok()).unwrap_or(d);
    let path = args.get(1).map_or("/dev/video10", String::as_str);
    let (w, h, fps, frames) = (num(2, 640), num(3, 480), num(4, 30).max(1), num(5, 0));

    let mut dev = Device::open(path)?;
    let got = dev.set_format(OUTPUT, w, h, b"YUYV", w * 2, w * h * 2)?;
    if (got.width, got.height, got.pixelformat) != (w, h, u32::from_le_bytes(*b"YUYV")) {
        return Err(Error::new(ErrorKind::Unsupported, "the driver changed the format"));
    }
    let mut buf = vec![0u8; (w * h * 2) as usize];
    let start = Instant::now();
    let mut n = 0u32;
    while frames == 0 || n < frames {
        for (y, row) in buf.chunks_exact_mut((w * 2) as usize).enumerate() {
            for (x, p) in row.chunks_exact_mut(4).enumerate() {
                let luma = 16 + ((x as u32 * 2 + n * 4) % w * 219 / w) as u8;
                p.copy_from_slice(&[luma, (y as u32 * 255 / h) as u8, luma, 128]);
            }
        }
        dev.0.write_all(&buf)?;
        n += 1;
        // Sleep until an absolute deadline, so that rounding does not accumulate.
        let due = Duration::from_secs_f64(f64::from(n) / f64::from(fps));
        std::thread::sleep(due.saturating_sub(start.elapsed()));
    }
    println!("{n} frames in {:.2} s", start.elapsed().as_secs_f64());
    Ok(())
}
