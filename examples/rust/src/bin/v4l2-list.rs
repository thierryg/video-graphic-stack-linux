//! List the capture devices, their formats and frame sizes.
//!   cargo run --release --bin v4l2-list
use video_examples::{cstr, fourcc, Device, CAPTURE, CAP_DEVICE_CAPS, CAP_VIDEO_CAPTURE};

fn main() -> std::io::Result<()> {
    let mut nodes: Vec<_> = std::fs::read_dir("/dev")?
        .filter_map(|e| e.ok()?.file_name().into_string().ok())
        .filter(|n| n.strip_prefix("video").is_some_and(|d| d.parse::<u32>().is_ok()))
        .collect();
    nodes.sort_by_key(|n| n[5..].parse::<u32>().unwrap_or(0));

    for node in nodes {
        let path = format!("/dev/{node}");
        let dev = match Device::open(&path) {
            Ok(d) => d,
            Err(e) => {
                eprintln!("{path}: {e}");
                continue;
            }
        };
        let cap = dev.capability()?;
        let caps = if cap.capabilities & CAP_DEVICE_CAPS != 0 { cap.device_caps } else { cap.capabilities };
        if caps & CAP_VIDEO_CAPTURE == 0 {
            continue;
        }
        println!("{path}  {}  driver={} bus={}", cstr(&cap.card), cstr(&cap.driver), cstr(&cap.bus_info));
        for f in dev.formats(CAPTURE) {
            let sizes: Vec<_> = dev
                .frame_sizes(f.pixelformat)
                .map(|s| match s.typ {
                    1 => format!("{}x{}", s.dims[0], s.dims[1]),
                    // stepwise: min_w, max_w, step_w, min_h, max_h, step_h
                    _ => format!("{}x{}..{}x{}", s.dims[0], s.dims[3], s.dims[1], s.dims[4]),
                })
                .take(16)
                .collect();
            println!("  {} {}: {}", fourcc(f.pixelformat), cstr(&f.description), sizes.join(" "));
        }
    }
    Ok(())
}
