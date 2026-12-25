//! Outputs, modes and monitor names from sysfs: no DRM library, no privilege.
//!   cargo run --release --bin drm-outputs
use std::fs;

/// Name descriptor (tag 0xFC) of a base EDID block.
fn monitor_name(edid: &[u8]) -> Option<String> {
    let base = edid.get(..128)?;
    if base[..8] != [0, 255, 255, 255, 255, 255, 255, 0]
        || base.iter().fold(0u8, |a, &b| a.wrapping_add(b)) != 0
    {
        return None;
    }
    base[54..126]
        .chunks_exact(18)
        .find(|d| d[..4] == [0, 0, 0, 0xfc])
        .map(|d| String::from_utf8_lossy(&d[5..]).trim_end().to_string())
}

fn main() -> std::io::Result<()> {
    let mut dirs: Vec<_> = fs::read_dir("/sys/class/drm")?
        .filter_map(|e| Some(e.ok()?.path()))
        .filter(|p| p.join("status").exists())
        .collect();
    dirs.sort();
    for d in dirs {
        let read = |f: &str| fs::read_to_string(d.join(f)).unwrap_or_default().trim().to_string();
        let modes = read("modes");
        let edid = fs::read(d.join("edid")).unwrap_or_default();
        println!(
            "{:<20} {:<13} {:<9} {:<18} preferred {}",
            d.file_name().unwrap_or_default().to_string_lossy(),
            read("status"),
            read("enabled"),
            monitor_name(&edid).unwrap_or_else(|| "-".into()),
            modes.lines().next().unwrap_or("-")
        );
    }
    Ok(())
}
