// A handheld's closed files, the player's own copy (ZyperOS's spec, section
// 7): for the TrimUI Brick's system (the Brick's and the Smart Pro's),
// Imagination's PowerVR libraries and GPU firmware, and XRadio's Wi-Fi and
// Bluetooth firmware. ZyperOS's images carry none of them. Each image whose
// handheld needs them (cards::Spec's closed) has its own lists of them in its
// system, /usr/share/zyperos/closed/*.list in its root, which its start
// checks the card against (plastron's init.d/brick, closed_check): a file's
// name on the card and its size, and from 1.1.1 on its SHA-256 and where it
// is published. The installer reads those lists from the image it writes,
// the same as System Update does from a new system's list, fetches exactly
// the files they name, checks each against its sum, and puts them in closed/
// on the card's boot partition, outside the system slots, where that system
// links to them. So any image gets its own files, whichever release this
// installer came with; when one can't be had, nothing is written. They are
// fetched before anything is written, and they go into the boot partition of
// the image in memory, on its way to the card, so no card is ever mounted to
// do it.

use std::io::{self, Cursor, Read};
use std::path::{Path, PathBuf};

use sha2::{Digest, Sha256};

/// A closed file an image needs: its name on the card (in closed/), its
/// size, its sum, and where it is published
#[derive(Debug, Clone, PartialEq)]
pub struct ClosedFile {
    pub name: String,
    pub size: u64,
    pub sha256: String,
    pub url: String,
}

/// The closed files for a card: its image's list, and each file fetched and
/// checked, in the installer's cache
#[derive(Debug, Default)]
pub struct Fetched {
    pub list: Vec<ClosedFile>,
    pub files: Vec<PathBuf>,
}

/// Their folder on the boot partition
pub const FOLDER: &str = "closed";

/// Where an image's system keeps its lists of them, in its root: plastron's
/// packages pvr-ge8300 and xr829-firmware write them there
const LISTS: [&str; 4] = ["usr", "share", "zyperos", "closed"];

/// The partition an image's system is in: its second, root A (writer.rs's
/// update writes up to it)
const ROOT: usize = 1;

/// Creality's Sonic Pad SDK, at the commit every release so far took the
/// files from
const SDK: &str = "https://raw.githubusercontent.com/CrealityTech/sonic_pad_os/7f37a7fbf4ad59907034715e3d967b9177de1cd4/";

/// What the lists of the images from before 1.1.1 (1.0.6 to 1.1.0, and
/// 1.1.1's early test builds) name, by their own names and sizes only: the
/// files those images were built against, with the sums their packages
/// checked (pvr-ge8300's and xr829-firmware's files.sha256, the same 13 in
/// every one of them), all from the Sonic Pad SDK, where ZyperOS Installer
/// 1.1.0 got them. Their Wi-Fi firmware is the SDK's own,
/// 174624 bytes, not TrimUI's that 1.1.1 took up. Before 1.0.6, an image
/// carried its own copies and has no lists.
const BEFORE_SUMS: [(&str, &str, &str); 13] = [
    ("libEGL.so", "package/libs/libgpu/ge8300/fbdev/glibc/lib64/libEGL.so", "09aad21b26c0fefe35cc010739a46822e1722fc31091cd87a51cd7ef3c688ca3"),
    ("libGLESv2.so", "package/libs/libgpu/ge8300/fbdev/glibc/lib64/libGLESv2.so", "3208de84cd811c38fa39c25d5dd7ccaded377608a5e3fb08df2bae2972d72084"),
    ("libGLES_CM.so", "package/libs/libgpu/ge8300/fbdev/glibc/lib64/libGLES_CM.so", "f22bf493799f7302912dbb66b48a10b65d01641bd064ad4c870d4a786780b4ec"),
    ("libIMGegl.so", "package/libs/libgpu/ge8300/fbdev/glibc/lib64/libIMGegl.so", "cae9835bc514ef15b83a7c30ca0f989134110b6ccb45ba761e7d8962cd4b1251"),
    ("libsrv_um.so", "package/libs/libgpu/ge8300/fbdev/glibc/lib64/libsrv_um.so", "7b21d0437d8ca00251595103bb5c1812b1a47ec8f7fd0b67776bc20889b755dc"),
    ("libglslcompiler.so", "package/libs/libgpu/ge8300/fbdev/glibc/lib64/libglslcompiler.so", "4aeac50dcbbd8d8ce88e31f7f4159a497c1e322157a1ea982a51f8fb69316470"),
    ("libusc.so", "package/libs/libgpu/ge8300/fbdev/glibc/lib64/libusc.so", "1f3fc37aac597ec89132dda290418192c10a2f545e72fa7a8c8fb20ac9f4676b"),
    ("libpvrNULL_WSEGL.so", "package/libs/libgpu/ge8300/fbdev/glibc/lib64/libpvrNULL_WSEGL.so", "33cbe242f3f4b05e9e990444fc2f2dd037cf92ccbf8f63f47d8355c0218a9e1b"),
    ("rgx.fw.22.102.54.38", "package/libs/libgpu/ge8300/fbdev/glibc/lib64/firmware/rgx.fw.22.102.54.38", "6f91fdeca61e40976ed37f078870b6b8ad57b329cd0d94e0ff56945611cb6f59"),
    ("boot_xr829.bin", "package/firmware/linux-firmware/xr829/boot_xr829.bin", "4912ad59f8fcdadba8c10f2ace82f5dce3a4ac37d5e03e5cb814656ce53efff5"),
    ("fw_xr829.bin", "package/firmware/linux-firmware/xr829/fw_xr829.bin", "223d69bc853e38dfd99b5094debd73f70b5d431a6d26c7be08e7003ad86f6e2d"),
    ("fw_xr829_bt.bin", "package/firmware/linux-firmware/xr829/fw_xr829_bt.bin", "6220399dda4204f5039de286ec92bc8792d10f278660634ce6abd815bb0ead99"),
    ("sdd_xr829.bin", "package/firmware/linux-firmware/xr829/sdd_xr829.bin", "a504e3517d45b70404495c6a810fd04231a5d70143d9efac9ffd3de4caf14cdd"),
];

/// The biggest a closed file can be, which a list line and a download are
/// held to: the largest any image lists, ARM's Mali-G57 driver for the TrimUI
/// Smart Pro S (libmali.so.0.32.0, 49377264 bytes, 47.1 MiB), with room for a
/// later build of it. Each file is read whole into memory, here and in the
/// Android app.
const MAX_BYTES: u64 = 64 << 20;

fn hex(bytes: &[u8]) -> String {
    bytes.iter().map(|b| format!("{b:02x}")).collect()
}

fn sum_of(bytes: &[u8]) -> String {
    hex(&Sha256::digest(bytes))
}

/// `dir`, made if it isn't there, private to whoever runs this: 0700 and
/// theirs, so no one else can put a file or a link where the closed files
/// are kept
fn private_dir(dir: &Path) -> Result<(), String> {
    std::fs::create_dir_all(dir).map_err(|e| format!("Making a folder for the closed files: {e}"))?;
    #[cfg(unix)]
    {
        use std::os::unix::fs::{MetadataExt, PermissionsExt};
        let meta = std::fs::symlink_metadata(dir).map_err(|e| format!("The closed files' folder: {e}"))?;
        // SAFETY: geteuid has no preconditions and cannot fail
        if !meta.is_dir() || meta.uid() != unsafe { libc::geteuid() } {
            return Err("The folder for the closed files isn't this user's own.".into());
        }
        std::fs::set_permissions(dir, std::fs::Permissions::from_mode(0o700))
            .map_err(|e| format!("The closed files' folder: {e}"))?;
    }
    Ok(())
}

/// A file's bytes, opened without following a link at its name
fn read_no_follow(path: &Path) -> std::io::Result<Vec<u8>> {
    let mut opts = std::fs::OpenOptions::new();
    opts.read(true);
    #[cfg(unix)]
    std::os::unix::fs::OpenOptionsExt::custom_flags(&mut opts, libc::O_NOFOLLOW);
    let mut v = Vec::new();
    opts.open(path)?.read_to_end(&mut v)?;
    Ok(v)
}

/// `bytes` into a new file at `path`: never over one there, never through a
/// link
fn write_new(path: &Path, bytes: &[u8]) -> std::io::Result<()> {
    let _ = std::fs::remove_file(path);
    let mut opts = std::fs::OpenOptions::new();
    opts.write(true).create_new(true);
    #[cfg(unix)]
    std::os::unix::fs::OpenOptionsExt::custom_flags(&mut opts, libc::O_NOFOLLOW);
    io::Write::write_all(&mut opts.open(path)?, bytes)
}

/// A URL's bytes, from the network
pub fn http_get(url: &str) -> Result<Vec<u8>, String> {
    let agent: ureq::Agent = ureq::Agent::config_builder()
        .user_agent(concat!("zyperos-installer/", env!("CARGO_PKG_VERSION")))
        .timeout_connect(Some(std::time::Duration::from_secs(15)))
        .build()
        .into();
    let mut response = agent.get(url).call().map_err(|e| e.to_string())?;
    response
        .body_mut()
        .with_config()
        .limit(MAX_BYTES)
        .read_to_vec()
        .map_err(|e| e.to_string())
}

/// A list line's file, each field checked: a name that is a file's own in
/// closed/, a size the start can check, a SHA-256, an https URL. Also a
/// system's update list's closed lines (drive.rs), in their own order
pub(crate) fn file(size: &str, name: &str, sha256: &str, url: &str) -> Result<ClosedFile, String> {
    let size: u64 = size.parse().ok().filter(|n| (1..=MAX_BYTES).contains(n)).ok_or("its size")?;
    let name_ok = (1..=120).contains(&name.len())
        && !name.starts_with('.')
        && name.bytes().all(|b| b.is_ascii_alphanumeric() || b"._+-".contains(&b));
    if !name_ok {
        return Err("its name".into());
    }
    if sha256.len() != 64 || !sha256.bytes().all(|b| b.is_ascii_digit() || (b'a'..=b'f').contains(&b)) {
        return Err("its SHA-256".into());
    }
    if !url.starts_with("https://") || url.len() > 500 || !url.bytes().all(|b| b.is_ascii_graphic()) {
        return Err("its URL".into());
    }
    Ok(ClosedFile { name: name.into(), size, sha256: sha256.into(), url: url.into() })
}

/// One of an image's lists: a file a line, its size and name on the card,
/// then from 1.1.1 on its SHA-256 and URL (plastron's closed-files.sh list);
/// a list from before has the size and name only (BEFORE_SUMS)
pub fn parse_list(text: &str) -> Result<Vec<ClosedFile>, String> {
    let mut out = Vec::new();
    for line in text.lines() {
        let f: Vec<&str> = line.split_whitespace().collect();
        let got = match f[..] {
            [] => continue,
            [size, name, sha256, url] => file(size, name, sha256, url),
            [size, name] => match BEFORE_SUMS.iter().find(|(n, _, _)| *n == name) {
                Some((_, path, sha256)) => file(size, name, sha256, &format!("{SDK}{path}")),
                None => {
                    return Err(format!(
                        "the image needs {name}, and its list doesn't say where it is published. Nothing was written."
                    ))
                }
            },
            _ => Err("not a list line".into()),
        };
        out.push(got.map_err(|why| format!("a line of the image's list is not right ({why}): {line}"))?);
    }
    Ok(out)
}

/// The closed files the image's own system needs, from its lists (LISTS):
/// every file of every list, each once. None for an image whose system has
/// no lists, from before them, which carries its own copies. `progress`
/// hears the bytes of the image read, in each of the two passes
/// (squashfs.rs).
pub fn of_image(
    open: crate::squashfs::Open,
    progress: &mut dyn FnMut(u64, u64),
    cancelled: &dyn Fn() -> bool,
) -> Result<Vec<ClosedFile>, String> {
    let (at, len) = span(&mut *open().map_err(|e| format!("Opening the image: {e}"))?, ROOT, "system")?;
    let lists = crate::squashfs::files_in(open, at, len, &LISTS, ".list", progress, cancelled)?;
    merge(lists.unwrap_or_default())
}

/// Every file of every list, each once
fn merge(lists: Vec<(String, Vec<u8>)>) -> Result<Vec<ClosedFile>, String> {
    let mut all: Vec<ClosedFile> = Vec::new();
    for (list, bytes) in lists {
        let text = std::str::from_utf8(&bytes).map_err(|_| format!("The image's {list} isn't text."))?;
        for f in parse_list(text).map_err(|e| format!("In the image's {list}, {e}"))? {
            match all.iter().find(|g| g.name == f.name) {
                Some(g) if *g == f => {}
                Some(_) => return Err(format!("The image's lists name {} twice, as two files.", f.name)),
                None => all.push(f),
            }
        }
    }
    Ok(all)
}

/// The host a URL is on, for what an error says
fn host(url: &str) -> &str {
    url.trim_start_matches("https://").split('/').next().unwrap_or(url)
}

/// The files of `list` in `cache`, by their names: one already there with
/// its sum and size is kept, the rest got with `get` from their URLs and
/// checked. An error names the file and says what went wrong; then nothing
/// is to be written. `progress` hears the bytes done of all of them.
pub fn fetch(
    list: &[ClosedFile],
    cache: &Path,
    get: &dyn Fn(&str) -> Result<Vec<u8>, String>,
    progress: &mut dyn FnMut(u64, u64),
    cancelled: &dyn Fn() -> bool,
) -> Result<Vec<PathBuf>, String> {
    private_dir(cache)?;
    let total = list.iter().map(|f| f.size).sum();
    let mut done = 0;
    let mut out = Vec::with_capacity(list.len());
    for f in list {
        if cancelled() {
            return Err("cancelled".into());
        }
        progress(done, total);
        let path = cache.join(&f.name);
        let kept = read_no_follow(&path).map(|b| b.len() as u64 == f.size && sum_of(&b) == f.sha256).unwrap_or(false);
        if !kept {
            let from = host(&f.url);
            let bytes = get(&f.url)
                .map_err(|e| format!("Couldn't get the closed file {} from {from}: {e}. Nothing was written.", f.name))?;
            if sum_of(&bytes) != f.sha256 {
                return Err(format!(
                    "The closed file {} from {from} isn't the one the image needs (its checksum differs). Nothing was written.",
                    f.name
                ));
            }
            // The start checks each file's size: a list whose size and sum
            // don't agree is a card that can't start
            if bytes.len() as u64 != f.size {
                return Err(format!(
                    "The image's list says the closed file {} is {} bytes, and the one with its checksum is {}. Nothing was written.",
                    f.name,
                    f.size,
                    bytes.len()
                ));
            }
            let part = cache.join(format!("{}.part", f.name));
            write_new(&part, &bytes)
                .and_then(|_| std::fs::rename(&part, &path))
                .map_err(|e| format!("Keeping the closed file {}: {e}", f.name))?;
        }
        done += f.size;
        out.push(path);
    }
    progress(total, total);
    Ok(out)
}

/// The closed files a card gets from the image `open` reads: its own lists
/// (of_image), then each file they name fetched with `get` into `cache` and
/// checked (fetch); nothing for an image that needs none. `reading` hears
/// the image read, `fetching` the files' bytes.
pub fn for_image(
    open: crate::squashfs::Open,
    cache: Option<&Path>,
    get: &dyn Fn(&str) -> Result<Vec<u8>, String>,
    reading: &mut dyn FnMut(u64, u64),
    fetching: &mut dyn FnMut(u64, u64),
    cancelled: &dyn Fn() -> bool,
) -> Result<Fetched, String> {
    let list = of_image(open, reading, cancelled)?;
    if list.is_empty() {
        return Ok(Fetched::default());
    }
    let cache = cache.ok_or("This computer has no folder for the installer's own files. Nothing was written.")?;
    let files = fetch(&list, cache, get, fetching, cancelled)?;
    Ok(Fetched { list, files })
}

/// The closed files at `files`, each checked again here against `list`: its
/// name one of the list's, opened without following a link, its bytes the
/// size and sum the list has; and every file of the list there. What goes
/// on the card is exactly these bytes. The installer's helper runs this as
/// root on Linux, from paths the window gave it and the list it read from
/// the image itself, so it trusts nothing about them.
pub fn load_checked(list: &[ClosedFile], files: &[PathBuf]) -> Result<Vec<(String, Vec<u8>)>, String> {
    let checked: Vec<(String, Vec<u8>)> = files
        .iter()
        .map(|path| {
            let name = path.file_name().and_then(|n| n.to_str()).ok_or("A closed file has no name")?;
            let want = list
                .iter()
                .find(|f| f.name == name)
                .ok_or_else(|| format!("{name} isn't one of the files the image needs."))?;
            let bytes = read_no_follow(path).map_err(|e| format!("Reading the closed file {name}: {e}"))?;
            if bytes.len() as u64 != want.size || sum_of(&bytes) != want.sha256 {
                return Err(format!("The closed file {name} changed after it was checked. Nothing was written."));
            }
            Ok((name.to_string(), bytes))
        })
        .collect::<Result<_, String>>()?;
    for f in list {
        match checked.iter().filter(|(n, _)| *n == f.name).count() {
            1 => {}
            0 => return Err(format!("The image needs the closed file {}, and it wasn't fetched. Nothing was written.", f.name)),
            _ => return Err(format!("The closed file {} was given twice. Nothing was written.", f.name)),
        }
    }
    Ok(checked)
}

/// Files for a folder on the boot partition: (name, bytes)
pub type Files = [(String, Vec<u8>)];

/// How many clusters `folder` with `files` takes on a FAT whose clusters are
/// `cluster` bytes, less what its files there already take (written over),
/// and whether the folder is there yet. Its directory: a name of up to 39
/// characters (a closed file's name on the card is 17 more than its own)
/// takes three long entries of 32 bytes and its short one.
fn clusters_for<T: io::Read + io::Write + io::Seek>(
    root: &fatfs::Dir<T>,
    folder: &str,
    files: &Files,
    cluster: u64,
) -> u64 {
    let of = |bytes: u64| bytes.div_ceil(cluster);
    let mut need: u64 = files.iter().map(|(_, b)| of(b.len() as u64)).sum();
    match root.open_dir(folder) {
        Ok(dir) => {
            for e in dir.iter().flatten() {
                if e.is_file() && files.iter().any(|(n, _)| e.file_name().eq_ignore_ascii_case(n)) {
                    need = need.saturating_sub(of(e.len()));
                }
            }
        }
        // A new folder: its entries, and one more in the folder above
        Err(_) => need += of((files.len() as u64 * 4 + 2) * 32) + 1,
    }
    need
}

/// Why `folders` don't fit, with what they need and what is free, in bytes
fn no_room(folders: &[(&str, &Files)], need: &[u64], free: u64) -> String {
    let mb = |n: u64| format!("{:.1}", n as f64 / 1e6);
    match folders.iter().position(|(f, _)| *f == crate::pico8::FOLDER) {
        Some(i) => {
            let others: u64 = need.iter().enumerate().filter(|(j, _)| *j != i).map(|(_, n)| n).sum();
            format!(
                "Your PICO-8 doesn't fit in the card image's boot partition: it needs {} MB, and {} MB are free. \
                 Install without it, and add it with Add PICO-8 after the card's first start. Nothing was written.",
                mb(need[i]),
                mb(free.saturating_sub(others))
            )
        }
        None => format!(
            "The closed files don't fit in the card image's boot partition: they need {} MB, and {} MB are free. \
             Nothing was written.",
            mb(need.iter().sum()),
            mb(free)
        ),
    }
}

/// A boot partition's FAT (its whole bytes) with each folder's files (closed/
/// for the closed files, pico8/ for the player's PICO-8): a folder made if it isn't
/// there, a file there already written over, everything else left as it was.
/// Refused, with nothing changed, when they don't fit in its free space.
pub fn into_boot(boot: Vec<u8>, folders: &[(&str, &Files)]) -> Result<Vec<u8>, String> {
    let mut disk = Cursor::new(boot);
    {
        let fs = fatfs::FileSystem::new(&mut disk, fatfs::FsOptions::new())
            .map_err(|e| format!("Reading the image's boot partition: {e}"))?;
        {
            let root = fs.root_dir();
            let stats = fs.stats().map_err(|e| format!("Reading the image's boot partition: {e}"))?;
            let cluster = u64::from(stats.cluster_size());
            let need: Vec<u64> = folders.iter().map(|(f, files)| clusters_for(&root, f, files, cluster)).collect();
            let free = u64::from(stats.free_clusters());
            if need.iter().sum::<u64>() > free {
                let bytes: Vec<u64> = need.iter().map(|n| n * cluster).collect();
                return Err(no_room(folders, &bytes, free * cluster));
            }
            for (folder, files) in folders {
                let dir = match root.open_dir(folder) {
                    Ok(d) => d,
                    Err(_) => root
                        .create_dir(folder)
                        .map_err(|e| format!("Making {folder}/ on the boot partition: {e}"))?,
                };
                for (name, bytes) in files.iter() {
                    let name = name.as_str();
                    let mut file =
                        dir.create_file(name).map_err(|e| format!("Putting {name} on the boot partition: {e}"))?;
                    file.truncate().map_err(|e| format!("Putting {name} on the boot partition: {e}"))?;
                    io::Write::write_all(&mut file, bytes).map_err(|e| {
                        format!("Putting {name} on the boot partition: {e} (is the image's boot partition full?)")
                    })?;
                    io::Write::flush(&mut file).map_err(|e| format!("Putting {name} on the boot partition: {e}"))?;
                }
            }
        }
        fs.unmount().map_err(|e| format!("Finishing the boot partition: {e}"))?;
    }
    Ok(disk.into_inner())
}

/// An image read with other bytes over part of it: `data` in place of the
/// image's own from byte `at`. The writer reads the image twice (writing,
/// then checking the card), so both see the same.
pub struct Overlay<R: Read> {
    inner: R,
    pos: u64,
    at: u64,
    data: std::sync::Arc<Vec<u8>>,
}

impl<R: Read> Overlay<R> {
    pub fn new(inner: R, at: u64, data: std::sync::Arc<Vec<u8>>) -> Self {
        Overlay { inner, pos: 0, at, data }
    }
}

impl<R: Read> Read for Overlay<R> {
    fn read(&mut self, buf: &mut [u8]) -> io::Result<usize> {
        let n = self.inner.read(buf)?;
        let (start, end) = (self.pos, self.pos + n as u64);
        let (over_start, over_end) = (self.at, self.at + self.data.len() as u64);
        let (from, to) = (start.max(over_start), end.min(over_end));
        if from < to {
            let dst = (from - start) as usize..(to - start) as usize;
            let src = (from - over_start) as usize..(to - over_start) as usize;
            buf[dst].copy_from_slice(&self.data[src]);
        }
        self.pos = end;
        Ok(n)
    }
}

/// The image's partition `index` (0 its boot partition, ROOT its system):
/// where it starts and how many bytes it is, from the image's own table.
/// Reads only the head.
pub(crate) fn span(image: &mut dyn Read, index: usize, what: &str) -> Result<(u64, u64), String> {
    use crate::writer::{table_of, HEAD, SECTOR};
    let mut head = vec![0u8; HEAD];
    image.read_exact(&mut head).map_err(|e| format!("Reading the image: {e}"))?;
    let table = table_of(&head).ok_or("The image has no partition table")?;
    let p = table.get(index).copied().flatten().ok_or_else(|| format!("The image has no {what} partition"))?;
    Ok((p.start * SECTOR, p.sectors * SECTOR))
}

/// The image's boot partition, read from its start: where it starts and its
/// whole bytes, for what goes over the image's own at its offset (Overlay)
pub fn boot_of(open: &dyn Fn() -> io::Result<Box<dyn Read + Send>>) -> Result<(u64, Vec<u8>), String> {
    let (at, len) = span(&mut *open().map_err(|e| format!("Opening the image: {e}"))?, 0, "boot")?;
    let mut image = open().map_err(|e| format!("Opening the image: {e}"))?;
    io::copy(&mut (&mut image).take(at), &mut io::sink()).map_err(|e| format!("Reading the image: {e}"))?;
    let mut boot = vec![0u8; len as usize];
    image.read_exact(&mut boot).map_err(|e| format!("Reading the image's boot partition: {e}"))?;
    Ok((at, boot))
}

/// The image's boot partition with each folder's files in (into_boot)
#[cfg(test)]
pub fn boot_with(
    open: &dyn Fn() -> io::Result<Box<dyn Read + Send>>,
    folders: &[(&str, &Files)],
) -> Result<(u64, Vec<u8>), String> {
    let (at, boot) = boot_of(open)?;
    Ok((at, into_boot(boot, folders)?))
}

#[cfg(test)]
pub(crate) mod tests {
    use super::*;
    use std::io::{Seek, SeekFrom, Write};

    fn temp(name: &str) -> PathBuf {
        let d = std::env::temp_dir().join(format!("zyperos-closed-{name}-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&d);
        std::fs::create_dir_all(&d).unwrap();
        d
    }

    // A boot partition as the Brick's image has it: FAT, a/ with its kernel,
    // bootstate.txt
    pub(crate) fn boot_fat() -> Vec<u8> {
        let mut disk = Cursor::new(vec![0u8; 8 << 20]);
        fatfs::format_volume(&mut disk, fatfs::FormatVolumeOptions::new().volume_label(*b"BRICKBOOT  ")).unwrap();
        {
            let fs = fatfs::FileSystem::new(&mut disk, fatfs::FsOptions::new()).unwrap();
            {
                let a = fs.root_dir().create_dir("a").unwrap();
                a.create_file("Image.lz4").unwrap().write_all(b"kernel").unwrap();
                fs.root_dir().create_file("bootstate.txt").unwrap().write_all(b"slot=a\n").unwrap();
            }
            fs.unmount().unwrap();
        }
        disk.into_inner()
    }

    pub(crate) fn read_in(boot: &[u8], path: &str) -> Option<Vec<u8>> {
        let mut disk = Cursor::new(boot.to_vec());
        let fs = fatfs::FileSystem::new(&mut disk, fatfs::FsOptions::new()).unwrap();
        let mut f = fs.root_dir().open_file(path).ok()?;
        let mut v = Vec::new();
        f.read_to_end(&mut v).unwrap();
        Some(v)
    }

    /// The lists as 1.1.1's Brick and Smart Pro images have them (read from
    /// both, and in testdata/squashfs/v111.sqfs)
    fn lists_111() -> Vec<(String, Vec<u8>)> {
        let fs = crate::squashfs::tests::fixture("v111.sqfs");
        let open = || -> io::Result<Box<dyn Read + Send>> { Ok(Box::new(Cursor::new(fs.clone()))) };
        crate::squashfs::files_in(&open, 0, fs.len() as u64, &LISTS, ".list", &mut |_, _| {}, &|| false).unwrap().unwrap()
    }

    /// The Android app reads the same lists from the same place in an image
    /// (installer-data.json), and knows the same files of the images from
    /// before their sums
    #[test]
    fn the_android_app_reads_the_same_lists() {
        let data = crate::cards::installer_data();
        let c = &data["closed"];
        assert_eq!(c["lists"], serde_json::json!(LISTS));
        assert_eq!(c["suffix"], ".list");
        assert_eq!(c["folder"], FOLDER);
        assert_eq!(c["root_partition"], ROOT + 1);
        assert_eq!(c["max_bytes"], MAX_BYTES);
        assert_eq!(c["sdk"], SDK);
        let before: Vec<serde_json::Value> = BEFORE_SUMS
            .iter()
            .map(|(name, path, sha256)| serde_json::json!({"name": name, "path": path, "sha256": sha256}))
            .collect();
        assert_eq!(c["before_sums"], serde_json::Value::Array(before));
    }

    #[test]
    fn reads_a_list_as_1_1_1_has_it() {
        let lists = lists_111();
        let all: Vec<ClosedFile> =
            lists.iter().flat_map(|(_, b)| parse_list(std::str::from_utf8(b).unwrap()).unwrap()).collect();
        assert_eq!(all.len(), 13);
        let egl = &all[0];
        assert_eq!((egl.size, egl.name.as_str()), (8984, "09aad21b26c0fefe-libEGL.so"));
        assert_eq!(egl.url, format!("{SDK}package/libs/libgpu/ge8300/fbdev/glibc/lib64/libEGL.so"));
        // The Wi-Fi firmware is TrimUI's own (XR_C09.08.52.73), from Knulli's copy
        let wifi = all.iter().find(|f| f.name == "f702cd028538830b-fw_xr829.bin").unwrap();
        assert_eq!(wifi.size, 175384);
        assert_eq!(wifi.sha256, "f702cd028538830b8c197c90efd76f6de278a04caec8d626d6625d32ab0669e4");
        assert_eq!(wifi.url, "https://raw.githubusercontent.com/knulli-cfw/knulli-linux/7dabcbbfaa93512530e99a130e40ab1e4166987a/board/allwinner/a133/fsoverlay/lib/firmware/fw_xr829.bin");
    }

    /// ARM's Mali-G57 driver, the largest closed file an image lists (the
    /// TrimUI Smart Pro S's mali-g57.list), is a line like any other
    #[test]
    fn reads_the_largest_file_a_list_names() {
        let name = "c281fdb19a4384e4-libmali.so.0.32.0";
        let url = "https://raw.githubusercontent.com/knulli-cfw/mali-g57-sunxi-drivers/fe75f26365e6027bafdfe8c20359db04177f8f83/fbdev/arm64/libmali.so.0.32.0";
        // Its name's 16 digits, the rest of the sum standing in
        let line = format!("49377264 {name} c281fdb19a4384e4{} {url}", "0".repeat(48));
        let mali = parse_list(&line).unwrap().remove(0);
        assert_eq!((mali.size, mali.name.as_str(), mali.url.as_str()), (49377264, name, url));
        assert!(mali.size <= MAX_BYTES);
    }

    #[test]
    fn reads_a_list_from_before_sums() {
        // 1.0.6 to 1.1.0: the size and the file's own name, which is its name
        // on the card; the sum and URL are those that image was built against
        let all = parse_list("2184 boot_xr829.bin\n174624 fw_xr829.bin\n\n118784 rgx.fw.22.102.54.38\n").unwrap();
        assert_eq!(all.len(), 3);
        let wifi = &all[1];
        assert_eq!((wifi.name.as_str(), wifi.size), ("fw_xr829.bin", 174624));
        // The Sonic Pad SDK's own Wi-Fi firmware, not TrimUI's
        assert_eq!(wifi.sha256, "223d69bc853e38dfd99b5094debd73f70b5d431a6d26c7be08e7003ad86f6e2d");
        assert_eq!(wifi.url, format!("{SDK}package/firmware/linux-firmware/xr829/fw_xr829.bin"));
        assert_eq!(all[2].url, format!("{SDK}package/libs/libgpu/ge8300/fbdev/glibc/lib64/firmware/rgx.fw.22.102.54.38"));
    }

    #[test]
    fn refuses_a_line_it_cannot_trust() {
        let sum = "09aad21b26c0fefe35cc010739a46822e1722fc31091cd87a51cd7ef3c688ca3";
        let good = format!("8984 09aad21b26c0fefe-libEGL.so {sum} https://example.org/libEGL.so");
        assert!(parse_list(&good).is_ok());
        for line in [
            format!("8984 ../libEGL.so {sum} https://example.org/x"),
            format!("8984 a/libEGL.so {sum} https://example.org/x"),
            format!("8984 .hidden {sum} https://example.org/x"),
            format!("8984 libEGL.so {} https://example.org/x", &sum[..63]),
            format!("8984 libEGL.so {} https://example.org/x", sum.to_uppercase()),
            format!("8984 libEGL.so {sum} http://example.org/x"),
            format!("0 libEGL.so {sum} https://example.org/x"),
            format!("{} libEGL.so {sum} https://example.org/x", MAX_BYTES + 1),
            format!("8984 libEGL.so {sum}"),
            "8984".to_string(),
            // A file an image from before sums names, which none did
            "8984 libGL.so".to_string(),
        ] {
            assert!(parse_list(&line).is_err(), "{line}");
        }
    }

    /// An image as the Brick's: a GPT, the boot partition (FAT) at 1 MiB, the
    /// squashfs `root` as its second partition
    fn image_with(root: &[u8]) -> Vec<u8> {
        let fat = boot_fat();
        let boot_at = 1 << 20;
        let root_at = boot_at + fat.len();
        let root_len = root.len().next_multiple_of(512) + (1 << 20);
        let mut image = vec![0u8; root_at + root_len + (1 << 20)];
        image[boot_at..root_at].copy_from_slice(&fat);
        image[root_at..root_at + root.len()].copy_from_slice(root);
        let table = crate::writer::tests::gpt_with(&[
            (boot_at as u64 / 512, fat.len() as u64 / 512),
            (root_at as u64 / 512, root_len as u64 / 512),
        ]);
        image[..table.len()].copy_from_slice(&table);
        image
    }

    fn opener(image: Vec<u8>) -> impl Fn() -> io::Result<Box<dyn Read + Send>> {
        move || Ok(Box::new(Cursor::new(image.clone())))
    }

    #[test]
    fn the_image_says_what_it_needs() {
        let of = |f: &str| of_image(&opener(image_with(&crate::squashfs::tests::fixture(f))), &mut |_, _| {}, &|| false);
        let new = of("v111.sqfs").unwrap();
        assert_eq!(new.len(), 13);
        assert!(new.iter().all(|f| f.name[..16] == f.sha256[..16]));
        let old = of("v110.sqfs").unwrap();
        assert_eq!(old.len(), 13);
        assert!(old.iter().any(|f| f.name == "fw_xr829.bin" && f.size == 174624));
        // From before the lists: the image carries its own copies
        assert_eq!(of("v105.sqfs").unwrap(), vec![]);
        // Read through an .img.xz, as a download is
        let dir = temp("xz");
        let p = dir.join("brick.img.xz");
        let mut w = lzma_rust2::XzWriter::new(Vec::new(), lzma_rust2::XzOptions::with_preset(1)).unwrap();
        io::Write::write_all(&mut w, &image_with(&crate::squashfs::tests::fixture("future.sqfs"))).unwrap();
        std::fs::write(&p, w.finish().unwrap()).unwrap();
        let future = of_image(&|| crate::image::open(&p), &mut |_, _| {}, &|| false).unwrap();
        assert_eq!(future, FUTURE.iter().map(|(n, b)| future_file(n, b)).collect::<Vec<_>>());
        // No system partition
        let mut one = image_with(&[]);
        let table = crate::writer::tests::gpt_with(&[(2048, 16384)]);
        one[..table.len()].copy_from_slice(&table);
        assert!(of_image(&opener(one), &mut |_, _| {}, &|| false).unwrap_err().contains("no system partition"));
    }

    /// The made-up files testdata/squashfs/future.sqfs's lists name: an
    /// image whose files are other than any release's so far
    const FUTURE: [(&str, &[u8]); 3] = [
        ("libEGL.so", b"egl, a later build"),
        ("rgx.fw.22.102.54.38", b"gpu firmware, a later one"),
        ("fw_xr829.bin", b"wifi firmware, a later one"),
    ];

    fn future_file(own: &str, bytes: &[u8]) -> ClosedFile {
        let sha256 = sum_of(bytes);
        ClosedFile {
            name: format!("{}-{own}", &sha256[..16]),
            size: bytes.len() as u64,
            url: format!("https://example.invalid/closed/{own}"),
            sha256,
        }
    }

    /// The start's own check (plastron's init.d/brick, closed_check) of a
    /// boot partition against the image's lists, as the Brick runs it
    #[cfg(unix)]
    fn start_check(boot: &[u8], lists: &[(String, Vec<u8>)]) -> Result<(), String> {
        static RUN: std::sync::atomic::AtomicUsize = std::sync::atomic::AtomicUsize::new(0);
        let dir = temp(&format!("start-{}", RUN.fetch_add(1, std::sync::atomic::Ordering::Relaxed)));
        std::fs::create_dir_all(dir.join("lists")).unwrap();
        std::fs::create_dir_all(dir.join("closed")).unwrap();
        for (name, bytes) in lists {
            std::fs::write(dir.join("lists").join(name), bytes).unwrap();
        }
        let mut disk = Cursor::new(boot.to_vec());
        let fs = fatfs::FileSystem::new(&mut disk, fatfs::FsOptions::new()).unwrap();
        if let Ok(closed) = fs.root_dir().open_dir(FOLDER) {
            for e in closed.iter().flatten().filter(|e| e.is_file()) {
                let mut v = Vec::new();
                let mut f = e.to_file();
                f.read_to_end(&mut v).unwrap();
                std::fs::write(dir.join("closed").join(e.file_name()), v).unwrap();
            }
        }
        let init = concat!(env!("CARGO_MANIFEST_DIR"), "/../../plastron/buildroot/board/brick/rootfs-overlay/etc/init.d/brick");
        let out = std::process::Command::new("sh")
            .arg("-c")
            .arg(format!(". '{init}'; closed_check"))
            .env("BRICK_INIT_TEST", "1")
            .env("CLOSED_LISTS", dir.join("lists"))
            .env("CLOSED_DIR", dir.join("closed"))
            .output()
            .unwrap();
        let said = String::from_utf8_lossy(&out.stdout).trim().to_string();
        if out.status.success() { Ok(()) } else { Err(format!("closed_check: {said} missing")) }
    }

    #[cfg(unix)]
    #[test]
    fn a_card_gets_exactly_the_files_its_image_needs() {
        // An image whose lists are not the ones this installer's release
        // has: its own files, under its own names, pass its start's check
        let root = crate::squashfs::tests::fixture("future.sqfs");
        let image = image_with(&root);
        let open = opener(image);
        let cache = temp("future-cache");
        let asked = std::cell::RefCell::new(Vec::new());
        let get = |url: &str| -> Result<Vec<u8>, String> {
            asked.borrow_mut().push(url.to_string());
            FUTURE
                .iter()
                .find(|(own, _)| url == format!("https://example.invalid/closed/{own}"))
                .map(|(_, b)| b.to_vec())
                .ok_or_else(|| format!("no such file: {url}"))
        };
        let fetched = for_image(&open, Some(&cache), &get, &mut |_, _| {}, &mut |_, _| {}, &|| false).unwrap();
        assert_eq!(asked.borrow().len(), 3);
        let checked = load_checked(&fetched.list, &fetched.files).unwrap();
        let (_, boot) = boot_with(&open, &[(FOLDER, &checked)]).unwrap();
        let fs_open = || -> io::Result<Box<dyn Read + Send>> { Ok(Box::new(Cursor::new(root.clone()))) };
        let lists = crate::squashfs::files_in(&fs_open, 0, root.len() as u64, &LISTS, ".list", &mut |_, _| {}, &|| false)
            .unwrap()
            .unwrap();
        start_check(&boot, &lists).unwrap();
        // And not a file more
        let mut disk = Cursor::new(boot.clone());
        let fs = fatfs::FileSystem::new(&mut disk, fatfs::FsOptions::new()).unwrap();
        let mut on_card: Vec<String> =
            fs.root_dir().open_dir(FOLDER).unwrap().iter().flatten().filter(|e| e.is_file()).map(|e| e.file_name()).collect();
        on_card.sort();
        let mut want: Vec<String> = FUTURE.iter().map(|(n, b)| future_file(n, b).name).collect();
        want.sort();
        assert_eq!(on_card, want);
    }

    #[cfg(unix)]
    #[test]
    fn the_start_check_fails_without_them() {
        // The check itself: a card without the image's files, or with another
        // release's under other names (as an installer with its own list
        // wrote), does not start
        let root = crate::squashfs::tests::fixture("future.sqfs");
        let fs_open = || -> io::Result<Box<dyn Read + Send>> { Ok(Box::new(Cursor::new(root.clone()))) };
        let lists = crate::squashfs::files_in(&fs_open, 0, root.len() as u64, &LISTS, ".list", &mut |_, _| {}, &|| false)
            .unwrap()
            .unwrap();
        assert!(start_check(&boot_fat(), &lists).is_err());
        let other = vec![("libEGL.so".to_string(), b"egl, a later build".to_vec())];
        let boot = into_boot(boot_fat(), &[(FOLDER, &other)]).unwrap();
        assert!(start_check(&boot, &lists).unwrap_err().contains("libEGL.so"));
    }

    /// A real image's lists, and how long reading them takes:
    /// IMAGE=path cargo test --release real_image_lists -- --ignored --nocapture
    /// With CLOSED=folder, where each file is by its own name (as in the
    /// packages' folders), the files the lists name come from there instead
    /// of their URLs, go into the image's boot partition, and its start's
    /// check runs on that against the image's own lists.
    #[test]
    #[ignore]
    fn real_image_lists() {
        let p = PathBuf::from(std::env::var("IMAGE").expect("IMAGE"));
        let open = || crate::image::open(&p);
        let t = std::time::Instant::now();
        let mut passes = Vec::new();
        let list = of_image(&open, &mut |d, t| if d == t { passes.push(t) }, &|| false).unwrap();
        println!("{} files, read to {passes:?} in {} ms", list.len(), t.elapsed().as_millis());
        for f in &list {
            println!("{} {} {} {}", f.size, f.name, f.sha256, f.url);
        }
        #[cfg(unix)]
        if let Ok(dir) = std::env::var("CLOSED") {
            let dir = PathBuf::from(dir);
            let get = |url: &str| std::fs::read(dir.join(url.rsplit('/').next().unwrap())).map_err(|e| format!("{url}: {e}"));
            let fetched = for_image(&open, Some(&temp("real")), &get, &mut |_, _| {}, &mut |_, _| {}, &|| false).unwrap();
            let checked = load_checked(&fetched.list, &fetched.files).unwrap();
            let (_, boot) = boot_with(&open, &[(FOLDER, &checked)]).unwrap();
            let (at, len) = span(&mut *open().unwrap(), ROOT, "system").unwrap();
            let lists =
                crate::squashfs::files_in(&open, at, len, &LISTS, ".list", &mut |_, _| {}, &|| false).unwrap().unwrap();
            start_check(&boot, &lists).unwrap();
            println!("its start's check passes on the {} files", checked.len());
        }
    }

    #[test]
    fn an_image_needing_none_gets_none() {
        // Nothing fetched, and no cache folder needed
        let open = opener(image_with(&crate::squashfs::tests::fixture("v105.sqfs")));
        let get = |_: &str| -> Result<Vec<u8>, String> { panic!("nothing to fetch") };
        let f = for_image(&open, None, &get, &mut |_, _| {}, &mut |_, _| {}, &|| false).unwrap();
        assert!(f.list.is_empty() && f.files.is_empty());
    }

    #[test]
    fn a_list_that_disagrees_with_itself_is_refused() {
        // The bytes with the list's sum, but another size than it says: the
        // start would refuse the card
        let cache = temp("size");
        let mut list = fixture_list(&[("libEGL.so", b"egl")]);
        list[0].size = 4;
        let e = fetch(&list, &cache, &|_: &str| Ok(b"egl".to_vec()), &mut |_, _| {}, &|| false).unwrap_err();
        assert!(e.contains("is 4 bytes") && e.contains("Nothing was written"), "{e}");
        // Two lists naming one file as two; the same file twice is once
        let line = |size: u32| format!("{size} 0000000000000000-x.bin {} https://a/x\n", "0".repeat(64)).into_bytes();
        let e = merge(vec![("a.list".into(), line(3)), ("b.list".into(), line(4))]).unwrap_err();
        assert!(e.contains("twice"), "{e}");
        assert_eq!(merge(vec![("a.list".into(), line(3)), ("b.list".into(), line(3))]).unwrap().len(), 1);
        assert!(merge(vec![("a.list".into(), vec![0xFF, 0xFE])]).unwrap_err().contains("isn't text"));
    }

    fn fixture_list(bytes: &[(&str, &[u8])]) -> Vec<ClosedFile> {
        bytes
            .iter()
            .map(|(name, b)| ClosedFile {
                name: name.to_string(),
                size: b.len() as u64,
                url: format!("base/{name}"),
                sha256: sum_of(b),
            })
            .collect()
    }

    #[test]
    fn fetches_checks_and_keeps() {
        let cache = temp("fetch");
        let list = fixture_list(&[("libEGL.so", b"egl"), ("fw_xr829.bin", b"wifi")]);
        let asked = std::cell::RefCell::new(Vec::new());
        let get = |url: &str| {
            asked.borrow_mut().push(url.to_string());
            Ok(match url { "base/libEGL.so" => b"egl".to_vec(), _ => b"wifi".to_vec() })
        };
        let files = fetch(&list, &cache, &get, &mut |_, _| {}, &|| false).unwrap();
        assert_eq!(files.len(), 2);
        assert_eq!(std::fs::read(cache.join("libEGL.so")).unwrap(), b"egl");
        // A second time, the cache has them: nothing fetched
        asked.borrow_mut().clear();
        fetch(&list, &cache, &get, &mut |_, _| {}, &|| false).unwrap();
        assert!(asked.borrow().is_empty());
        // A cached file that changed is fetched again
        std::fs::write(cache.join("fw_xr829.bin"), b"broken").unwrap();
        fetch(&list, &cache, &get, &mut |_, _| {}, &|| false).unwrap();
        assert_eq!(asked.borrow().as_slice(), ["base/fw_xr829.bin"]);
    }

    #[test]
    fn a_wrong_sum_or_no_network_names_the_file() {
        let cache = temp("wrong");
        let list = fixture_list(&[("libEGL.so", b"egl")]);
        let e = fetch(&list, &cache, &|_: &str| Ok(b"other".to_vec()), &mut |_, _| {}, &|| false).unwrap_err();
        assert!(e.contains("libEGL.so") && e.contains("checksum") && e.contains("Nothing was written"), "{e}");
        assert!(!cache.join("libEGL.so").exists());
        let e = fetch(&list, &cache, &|_: &str| Err("offline".into()), &mut |_, _| {}, &|| false).unwrap_err();
        assert!(e.contains("libEGL.so") && e.contains("offline") && e.contains("Nothing was written"), "{e}");
    }

    #[test]
    fn into_the_boot_partition_and_nothing_else() {
        let files = vec![
            ("libGLESv2.so".to_string(), b"gles".to_vec()),
            ("rgx.fw.22.102.54.38".to_string(), b"firmware".to_vec()),
        ];
        let boot = into_boot(boot_fat(), &[(FOLDER, &files)]).unwrap();
        assert_eq!(read_in(&boot, "closed/libGLESv2.so").unwrap(), b"gles");
        assert_eq!(read_in(&boot, "closed/rgx.fw.22.102.54.38").unwrap(), b"firmware");
        assert_eq!(read_in(&boot, "a/Image.lz4").unwrap(), b"kernel");
        assert_eq!(read_in(&boot, "bootstate.txt").unwrap(), b"slot=a\n");
        // A folder from before, one file cut short: written over whole
        let again = into_boot(boot, &[(FOLDER, &[("libGLESv2.so".to_string(), b"gles, all of it".to_vec())])]).unwrap();
        assert_eq!(read_in(&again, "closed/libGLESv2.so").unwrap(), b"gles, all of it");
        assert_eq!(read_in(&again, "closed/rgx.fw.22.102.54.38").unwrap(), b"firmware");
    }

    // A root folder's first two entries, read from the FAT's own bytes: each
    // one's 11-byte short name and its attributes. FAT12 and FAT16 (a root
    // directory of fixed size), as boot_fat makes and the Brick's image has
    fn first_two(boot: &[u8], folder: &str) -> Vec<([u8; 11], u8)> {
        let u16at = |o: usize| usize::from(u16::from_le_bytes([boot[o], boot[o + 1]]));
        let (bps, spc, reserved, fats, roots, fat_sectors) =
            (u16at(11), usize::from(boot[13]), u16at(14), usize::from(boot[16]), u16at(17), u16at(22));
        let root = (reserved + fats * fat_sectors) * bps;
        let data = root + roots * 32;
        let mut name = [b' '; 11];
        name[..folder.len()].copy_from_slice(folder.to_ascii_uppercase().as_bytes());
        let entry = (0..roots)
            .map(|i| root + i * 32)
            .find(|&e| boot[e..e + 11] == name && boot[e + 11] & 0x10 != 0)
            .expect("the folder's short entry in the root");
        let dir = data + (u16at(entry + 26) - 2) * spc * bps;
        (0..2).map(|i| (boot[dir + i * 32..dir + i * 32 + 11].try_into().unwrap(), boot[dir + i * 32 + 11])).collect()
    }

    #[test]
    fn a_new_folder_starts_with_dot_and_dotdot() {
        // A FAT folder's first two entries are "." and "..", plain short
        // entries. fatfs 0.3.6 put a long-name entry before each, and a Mac's
        // repair of a card pulled without Eject took closed/ for a file and
        // freed the Brick's files in it (Cargo.toml's [patch])
        let files = vec![("libEGL.so".to_string(), b"egl".to_vec())];
        let boot = into_boot(boot_fat(), &[(FOLDER, &files), (crate::pico8::FOLDER, &files)]).unwrap();
        for folder in [FOLDER, crate::pico8::FOLDER] {
            assert_eq!(first_two(&boot, folder), vec![(*b".          ", 0x10), (*b"..         ", 0x10)], "{folder}/");
        }
    }

    #[test]
    fn the_helper_checks_each_file_again() {
        let dir = temp("checked");
        let list = fixture_list(&[("libEGL.so", b"egl")]);
        std::fs::write(dir.join("libEGL.so"), b"egl").unwrap();
        let ok = load_checked(&list, &[dir.join("libEGL.so")]).unwrap();
        assert_eq!(ok, vec![("libEGL.so".to_string(), b"egl".to_vec())]);
        // Changed after the window checked it
        std::fs::write(dir.join("libEGL.so"), b"not egl").unwrap();
        assert!(load_checked(&list, &[dir.join("libEGL.so")]).unwrap_err().contains("changed"));
        // A name that isn't the list's
        std::fs::write(dir.join("other.so"), b"egl").unwrap();
        assert!(load_checked(&list, &[dir.join("other.so")]).unwrap_err().contains("isn't one of"));
        // A link where the file should be is not followed
        #[cfg(unix)]
        {
            std::fs::write(dir.join("real"), b"egl").unwrap();
            let link = temp("link").join("libEGL.so");
            std::os::unix::fs::symlink(dir.join("real"), &link).unwrap();
            assert!(load_checked(&list, &[link]).is_err());
        }
    }

    #[cfg(unix)]
    #[test]
    fn the_cache_is_private() {
        use std::os::unix::fs::PermissionsExt;
        let cache = temp("private").join("brick-closed");
        let list = fixture_list(&[("libEGL.so", b"egl")]);
        fetch(&list, &cache, &|_: &str| Ok(b"egl".to_vec()), &mut |_, _| {}, &|| false).unwrap();
        assert_eq!(std::fs::metadata(&cache).unwrap().permissions().mode() & 0o777, 0o700);
    }

    #[test]
    fn the_overlay_puts_its_bytes_in_place() {
        let image: Vec<u8> = (0..100u8).collect();
        let data = std::sync::Arc::new(vec![0xEEu8; 10]);
        // Read in odd pieces, across the overlay's edges
        let mut r = Overlay::new(Cursor::new(image.clone()), 37, data);
        let mut out = Vec::new();
        let mut buf = [0u8; 7];
        loop {
            let n = r.read(&mut buf).unwrap();
            if n == 0 {
                break;
            }
            out.extend_from_slice(&buf[..n]);
        }
        let mut want = image;
        want[37..47].fill(0xEE);
        assert_eq!(out, want);
    }

    #[test]
    fn the_boot_partition_from_a_gpt_image() {
        // A GPT image whose first partition is a FAT at 1 MiB: boot_with
        // reads it, puts the files in, and says where it goes
        let fat = boot_fat();
        let mut image = vec![0u8; (1 << 20) + fat.len() + (1 << 20)];
        image[(1 << 20)..(1 << 20) + fat.len()].copy_from_slice(&fat);
        let table = crate::writer::tests::gpt_with(&[(2048, (fat.len() as u64) / 512)]);
        image[..table.len()].copy_from_slice(&table);
        let path = temp("gpt").join("brick.img");
        std::fs::write(&path, &image).unwrap();
        let open = || crate::image::open(&path);
        let (at, boot) = boot_with(&open, &[(FOLDER, &[("fw_xr829.bin".to_string(), b"wifi".to_vec())])]).unwrap();
        assert_eq!(at, 1 << 20);
        assert_eq!(boot.len(), fat.len());
        assert_eq!(read_in(&boot, "closed/fw_xr829.bin").unwrap(), b"wifi");
        // The image file itself is not changed
        let mut f = std::fs::File::open(&path).unwrap();
        f.seek(SeekFrom::Start(1 << 20)).unwrap();
        let mut first = vec![0u8; 512];
        f.read_exact(&mut first).unwrap();
        assert_eq!(first, fat[..512]);
    }
}
