//! loopctl - v4l2loopback-ctl in Rust. Same commands as examples/c/loopctl.c.
//!   cargo run --release --bin loopctl -- list
use std::error::Error;
use std::fs::{self, File, OpenOptions};
use std::io;
use std::mem::size_of;
use std::os::fd::AsRawFd;

type Res<T> = Result<T, Box<dyn Error>>;

#[repr(C)]
struct Config {
    output_nr: i32,
    unused: i32,
    label: [u8; 32],
    min_width: u32,
    max_width: u32,
    min_height: u32,
    max_height: u32,
    max_buffers: i32,
    max_openers: i32,
    debug: i32,
    announce_all_caps: i32,
}
const _: () = assert!(size_of::<Config>() == 72);

impl Config {
    fn new(nr: i32) -> Self {
        Self {
            output_nr: nr, unused: -1, label: [0; 32], min_width: 0, max_width: 0, min_height: 0,
            max_height: 0, max_buffers: 0, max_openers: 0, debug: 0, announce_all_caps: -1,
        }
    }
    fn name(&self) -> String {
        let n = self.label.iter().position(|&c| c == 0).unwrap_or(32);
        String::from_utf8_lossy(&self.label[..n]).into_owned()
    }
}

/// Large V4L2 structures are arrays of u32: [index] is the offset divided by 4.
type Format = [u32; 52]; // v4l2_format: 0 type, 2 width, 3 height, 4 fourcc, 7 sizeimage
type Parm = [u32; 51]; // v4l2_streamparm: 0 type, 3 numerator, 4 denominator
type Buffer = [u32; 22]; // v4l2_buffer: 1 type, 15 memory, 16 offset, 18 length

const OUT: u32 = 2;
const KEEP_FORMAT: u32 = 0x0098_f900;
const TIMEOUT: u32 = KEEP_FORMAT + 2;
const TIMEOUT_IMAGE_IO: u32 = KEEP_FORMAT + 3;
const SYSFS: &str = "/sys/devices/virtual/video4linux";

/// 1 = write (user to kernel), 2 = read, 3 = both.
const fn ioc(dir: u64, typ: u8, nr: u64, size: usize) -> u64 {
    dir << 30 | (size as u64) << 16 | (typ as u64) << 8 | nr
}

fn open(path: &str) -> io::Result<File> {
    OpenOptions::new().read(true).write(true).open(path)
        .map_err(|e| io::Error::new(e.kind(), format!("{path}: {e}")))
}

fn control() -> io::Result<File> {
    open("/dev/v4l2loopback")
}

fn call<T>(f: &File, what: &str, dir: u64, typ: u8, nr: u64, arg: &mut T) -> io::Result<i32> {
    // SAFETY: `arg` points to a live value whose size is encoded in the request.
    let r = unsafe { libc::ioctl(f.as_raw_fd(), ioc(dir, typ, nr, size_of::<T>()) as _, arg as *mut T) };
    if r < 0 {
        let e = io::Error::last_os_error();
        return Err(io::Error::new(e.kind(), format!("{what}: {e}")));
    }
    Ok(r)
}

fn set_control(f: &File, id: u32, value: u32) -> io::Result<()> {
    call(f, "VIDIOC_S_CTRL", 3, b'V', 28, &mut [id, value]).map(drop)
}

fn number(dev: &str) -> Res<i32> {
    dev.strip_prefix("/dev/video").and_then(|n| n.parse().ok()).ok_or_else(|| format!("{dev} is not /dev/videoN").into())
}

fn attribute(nr: i32, name: &str) -> String {
    fs::read_to_string(format!("{SYSFS}/video{nr}/{name}")).unwrap_or_default().trim().to_string()
}

fn caps_of(nr: i32) -> String {
    Some(attribute(nr, "format")).filter(|c| !c.is_empty()).unwrap_or_else(|| "any".into())
}

fn set_fps(nr: i32, fps: &str) -> Res<()> {
    let (n, d) = fps.split_once('/').unwrap_or((fps, "1"));
    let (n, d): (u32, u32) = (n.parse()?, d.parse()?);
    if n == 0 || d == 0 {
        return Err("bad rate".into());
    }
    Ok(fs::write(format!("{SYSFS}/video{nr}/format"), format!("@{n}/{d}"))?)
}

fn list() -> Res<()> {
    let ctl = control()?;
    let mut devices: Vec<i32> = fs::read_dir(SYSFS)
        .into_iter().flatten().flatten()
        .filter_map(|e| e.file_name().to_str()?.strip_prefix("video")?.parse().ok())
        .collect();
    devices.sort_unstable();
    for nr in devices {
        let mut c = Config::new(nr);
        if call(&ctl, "query", 3, b'~', 3, &mut c).is_ok() {
            println!("/dev/video{nr}\t{}\t{}\t{}", c.name(), attribute(nr, "state"), caps_of(nr));
        }
    }
    Ok(())
}

fn add(args: &[String]) -> Res<()> {
    let mut c = Config::new(-1);
    for a in args {
        if a.starts_with('/') {
            c.output_nr = number(a)?;
            c.unused = c.output_nr;
            continue;
        }
        let (key, value) = a.split_once('=').ok_or("expected KEY=VALUE")?;
        match key {
            "name" => {
                let n = value.len().min(31);
                c.label[..n].copy_from_slice(&value.as_bytes()[..n]);
            }
            "exclusive_caps" => c.announce_all_caps = (value.parse::<i32>()? == 0) as i32,
            "max_buffers" => c.max_buffers = value.parse()?,
            "max_openers" => c.max_openers = value.parse()?,
            "max_width" => c.max_width = value.parse()?,
            "max_height" => c.max_height = value.parse()?,
            _ => return Err(format!("unknown option {key}").into()),
        }
    }
    if c.max_buffers > 32 {
        return Err("max_buffers must be at most 32".into());
    }
    println!("/dev/video{}", call(&control()?, "add", 1, b'~', 1, &mut c)?);
    Ok(())
}

fn query(nr: i32) -> Res<()> {
    let mut c = Config::new(nr);
    call(&control()?, "query", 3, b'~', 3, &mut c)?;
    println!(
        "device: /dev/video{}\nname: {}\nwidth: {}-{}\nheight: {}-{}\nmax_buffers: {}\nmax_openers: {}\nexclusive_caps: {}",
        c.output_nr, c.name(), c.min_width, c.max_width, c.min_height, c.max_height, c.max_buffers,
        c.max_openers, (c.announce_all_caps == 0) as i32
    );
    Ok(())
}

fn set_caps(dev: &str, caps: &str) -> Res<()> {
    if caps == "any" {
        return Ok(set_control(&open(dev)?, KEEP_FORMAT, 0)?);
    }
    let (mode, fps) = caps.split_once('@').map_or((caps, None), |(m, f)| (m, Some(f)));
    let (cc, size) = mode.split_once(':').ok_or("expected FOURCC:WIDTHxHEIGHT[@FPS]")?;
    let (w, h) = size.split_once('x').ok_or("expected WIDTHxHEIGHT")?;
    let cc: [u8; 4] = cc.as_bytes().try_into()?;
    let mut f: Format = [0; 52];
    (f[0], f[2], f[3], f[4]) = (OUT, w.parse()?, h.parse()?, u32::from_le_bytes(cc));
    let v = open(dev)?;
    call(&v, "VIDIOC_S_FMT", 3, b'V', 5, &mut f)?;
    set_control(&v, KEEP_FORMAT, 1)?;
    drop(v);
    fps.map_or(Ok(()), |r| set_fps(number(dev)?, r))
}

fn get_fps(dev: &str) -> Res<()> {
    let v = open(dev)?;
    let mut p: Parm = [0; 51];
    p[0] = OUT;
    if call(&v, "VIDIOC_G_PARM", 3, b'V', 21, &mut p).is_err() {
        p[0] = 1; // CAPTURE
        call(&v, "VIDIOC_G_PARM", 3, b'V', 21, &mut p)?;
    }
    println!("{}/{}", p[4], p[3]);
    Ok(())
}

fn timeout_image(dev: &str, ms: u32, file: &str) -> Res<()> {
    let picture = fs::read(file)?;
    set_control(&open(dev)?, TIMEOUT_IMAGE_IO, 1)?; // acts on the next open
    {
        let v = open(dev)?;
        let (mut f, mut r, mut b): (Format, [u32; 5], Buffer) = ([0; 52], [1, OUT, 1, 0, 0], [0; 22]);
        f[0] = OUT;
        (b[1], b[15]) = (OUT, 1);
        call(&v, "VIDIOC_G_FMT", 3, b'V', 4, &mut f)?;
        call(&v, "VIDIOC_S_FMT", 3, b'V', 5, &mut f)?;
        call(&v, "VIDIOC_REQBUFS", 3, b'V', 8, &mut r)?;
        call(&v, "VIDIOC_QUERYBUF", 3, b'V', 9, &mut b)?;
        if picture.len() != f[7] as usize {
            return Err(format!("{file}: expected {} bytes", f[7]).into());
        }
        let len = b[18] as usize;
        assert!(picture.len() <= len);
        // SAFETY: the driver gave the offset and the length; the mapping is private to this block.
        unsafe {
            let p = libc::mmap(std::ptr::null_mut(), len, libc::PROT_READ | libc::PROT_WRITE,
                               libc::MAP_SHARED, v.as_raw_fd(), b[16] as libc::off_t);
            if p == libc::MAP_FAILED {
                return Err(io::Error::last_os_error().into());
            }
            std::ptr::copy_nonoverlapping(picture.as_ptr(), p.cast(), picture.len());
            libc::munmap(p, len);
        }
    }
    Ok(set_control(&open(dev)?, TIMEOUT, ms)?)
}

fn run(args: &[String]) -> Res<()> {
    let a: Vec<&str> = args.iter().map(String::as_str).collect();
    match a[..] {
        ["version"] => {
            let mut v = 0u32;
            call(&control()?, "version", 2, b'~', 0, &mut v)?;
            println!("{}.{}.{}", v >> 16, v >> 8 & 0xff, v & 0xff);
            Ok(())
        }
        ["list"] => list(),
        ["add", ..] => add(&args[1..]),
        ["delete", dev] => {
            let (ctl, nr) = (control()?, number(dev)?);
            // SAFETY: this request takes the device number by value, not a pointer.
            if unsafe { libc::ioctl(ctl.as_raw_fd(), ioc(1, b'~', 2, 4) as _, nr as libc::c_ulong) } < 0 {
                return Err(format!("delete: {}", io::Error::last_os_error()).into());
            }
            Ok(())
        }
        ["query", dev] => query(number(dev)?),
        ["get-caps", dev] => {
            println!("{}", caps_of(number(dev)?));
            Ok(())
        }
        ["set-caps", dev, caps] => set_caps(dev, caps),
        ["get-fps", dev] => get_fps(dev),
        ["set-fps", dev, fps] => set_fps(number(dev)?, fps),
        ["timeout-image", dev, ms, file] => timeout_image(dev, ms.parse()?, file),
        _ => Err("usage: loopctl version|list|add|delete|query|get-caps|set-caps|get-fps|set-fps|timeout-image ...".into()),
    }
}

fn main() {
    let args: Vec<String> = std::env::args().skip(1).collect();
    if let Err(e) = run(&args) {
        eprintln!("loopctl: {e}");
        std::process::exit(1);
    }
}
