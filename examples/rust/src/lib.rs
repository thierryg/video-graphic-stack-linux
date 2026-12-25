//! Hand-written subset of <linux/videodev2.h>, enough for the examples.
//! Each struct has a size assertion, because the size is part of the ioctl number.
use std::fs::{File, OpenOptions};
use std::io;
use std::mem::size_of;
use std::os::fd::AsRawFd;
use std::os::unix::fs::OpenOptionsExt;

pub const CAPTURE: u32 = 1; // V4L2_BUF_TYPE_VIDEO_CAPTURE
pub const OUTPUT: u32 = 2; // V4L2_BUF_TYPE_VIDEO_OUTPUT
pub const CAP_VIDEO_CAPTURE: u32 = 0x1;
pub const CAP_VIDEO_OUTPUT: u32 = 0x2;
pub const CAP_DEVICE_CAPS: u32 = 0x8000_0000;

#[repr(C)]
#[derive(Clone, Copy)]
pub struct Capability {
    pub driver: [u8; 16],
    pub card: [u8; 32],
    pub bus_info: [u8; 32],
    pub version: u32,
    pub capabilities: u32,
    pub device_caps: u32,
    reserved: [u32; 3],
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FmtDesc {
    pub index: u32,
    pub typ: u32,
    pub flags: u32,
    pub description: [u8; 32],
    pub pixelformat: u32,
    pub mbus_code: u32,
    reserved: [u32; 3],
}

/// The C union is flattened: `dims[0..2]` is the discrete size.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct FrmSize {
    pub index: u32,
    pub pixel_format: u32,
    pub typ: u32,
    pub dims: [u32; 6],
    reserved: [u32; 2],
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct PixFormat {
    pub width: u32,
    pub height: u32,
    pub pixelformat: u32,
    pub field: u32,
    pub bytesperline: u32,
    pub sizeimage: u32,
    pub colorspace: u32,
    pub private: u32,
    pub flags: u32,
    pub ycbcr_enc: u32,
    pub quantization: u32,
    pub xfer_func: u32,
}

/// The union in struct v4l2_format is 200 bytes and, on 64-bit, 8-byte aligned.
#[repr(C, align(8))]
#[derive(Clone, Copy)]
pub struct Format {
    pub typ: u32,
    pad: u32,
    pub pix: PixFormat,
    rest: [u8; 200 - 48],
}

const _: () = assert!(size_of::<Capability>() == 104);
const _: () = assert!(size_of::<FmtDesc>() == 64);
const _: () = assert!(size_of::<FrmSize>() == 44);
const _: () = assert!(size_of::<Format>() == 208);

/// _IOC(dir, 'V', nr, size): 1 = write (user to kernel), 2 = read.
const fn ioc(dir: u64, nr: u64, size: usize) -> u64 {
    dir << 30 | (size as u64) << 16 | (b'V' as u64) << 8 | nr
}

pub struct Device(pub File);

impl Device {
    pub fn open(path: &str) -> io::Result<Self> {
        let f = OpenOptions::new()
            .read(true)
            .write(true)
            .custom_flags(libc::O_NONBLOCK)
            .open(path)?;
        Ok(Self(f))
    }

    fn ioctl<T>(&self, dir: u64, nr: u64, arg: &mut T) -> io::Result<()> {
        loop {
            // SAFETY: `arg` is a live repr(C) value whose size is encoded in the request.
            let r = unsafe { libc::ioctl(self.0.as_raw_fd(), ioc(dir, nr, size_of::<T>()) as _, &mut *arg) };
            if r >= 0 {
                return Ok(());
            }
            let e = io::Error::last_os_error();
            if e.kind() != io::ErrorKind::Interrupted {
                return Err(e);
            }
        }
    }

    pub fn capability(&self) -> io::Result<Capability> {
        // SAFETY: all-zero bytes are a valid value for these plain-integer structs.
        let mut c: Capability = unsafe { std::mem::zeroed() };
        self.ioctl(2, 0, &mut c)?;
        Ok(c)
    }

    pub fn formats(&self, typ: u32) -> impl Iterator<Item = FmtDesc> + '_ {
        (0..).map_while(move |index| {
            let mut d: FmtDesc = unsafe { std::mem::zeroed() };
            d.index = index;
            d.typ = typ;
            self.ioctl(3, 2, &mut d).ok().map(|()| d)
        })
    }

    pub fn frame_sizes(&self, pixel_format: u32) -> impl Iterator<Item = FrmSize> + '_ {
        (0..).map_while(move |index| {
            let mut s: FrmSize = unsafe { std::mem::zeroed() };
            s.index = index;
            s.pixel_format = pixel_format;
            self.ioctl(3, 74, &mut s).ok().map(|()| s)
        })
    }

    /// Set the format and return what the driver really accepted.
    pub fn set_format(&self, typ: u32, w: u32, h: u32, cc: &[u8; 4], stride: u32, size: u32) -> io::Result<PixFormat> {
        let mut f: Format = unsafe { std::mem::zeroed() };
        f.typ = typ;
        f.pix.width = w;
        f.pix.height = h;
        f.pix.pixelformat = u32::from_le_bytes(*cc);
        f.pix.field = 1; // V4L2_FIELD_NONE
        f.pix.bytesperline = stride;
        f.pix.sizeimage = size;
        f.pix.colorspace = 8; // V4L2_COLORSPACE_SRGB
        self.ioctl(3, 5, &mut f)?;
        Ok(f.pix)
    }
}

pub fn cstr(b: &[u8]) -> String {
    let end = b.iter().position(|&c| c == 0).unwrap_or(b.len());
    String::from_utf8_lossy(&b[..end]).into_owned()
}

pub fn fourcc(v: u32) -> String {
    String::from_utf8_lossy(&v.to_le_bytes()).into_owned()
}
