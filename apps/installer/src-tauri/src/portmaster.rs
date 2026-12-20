// PortMaster for use without Wi-Fi: PortMaster's own full installer,
// Install.Full.PortMaster.sh (PortMaster and the runtimes most ports need, for
// the handhelds' aarch64), from the latest release of PortMaster-GUI on
// GitHub, onto a started card's ZYPEROS volume in Roms/Ports/PortMaster-offline.
// There the handheld's Install PortMaster, on its Ports shelf, takes it with
// no network (res/portmaster/pm-install.py, OFFLINE_DIR): many handhelds have
// no Wi-Fi. Neither this installer nor the handheld ever runs it: the handheld
// reads PortMaster out of it as data, and never runs PortMaster's own
// installer.sh, which would put PortMaster's control.txt where ZyperOS's goes.
//
// It is about 664 MB, so it is downloaded once into the installer's own cache
// folder, and a download cut off goes on from where it stopped (an HTTP
// range). It is checked against the size and the SHA-256 GitHub keeps for it,
// and against its own header's size; then copied to the card under a
// temporary name, read back and compared, and renamed into place, as PICO-8's
// files are. Only for devices whose system runs ports (cards::Spec::ports),
// and only onto a card that has started: a card's ZYPEROS volume is made by
// its first start, and the file is ten times the boot partition PICO-8 rides
// in on a fresh install.

use std::io::{self, Read, Seek, SeekFrom, Write};
use std::path::{Path, PathBuf};

use sha2::{Digest, Sha256};

use crate::writer::Progress;

/// Where PortMaster's releases are
const REPO: &str = "PortsMaster/PortMaster-GUI";
/// The file: aarch64's full installer (the x86_64 one is
/// Install.Full.x86_64.PortMaster.sh, for PCs)
pub const FILE: &str = "Install.Full.PortMaster.sh";
/// Where it goes on the games partition: pm-install.py's OFFLINE_DIR under
/// the Ports folder (src/pminstall.h's PM_OFFLINE_DIR)
pub const DIR: [&str; 3] = ["Roms", "Ports", "PortMaster-offline"];
/// Room left on the card beyond the file, as pm-install.py leaves it
const MARGIN: u64 = 64 << 20;
/// makeself's header, which says the payload's size: about 28 KB
const HEADER_MAX: usize = 256 << 10;

/// PortMaster's latest release, as the page shows it
#[derive(serde::Serialize, Clone, Debug, PartialEq)]
pub struct Release {
    /// Its tag, "2026.11.17-0700"
    pub version: String,
    /// The file's size
    pub bytes: u64,
    #[serde(skip)]
    url: String,
    /// The SHA-256 GitHub keeps for the file, when it gives one
    #[serde(skip)]
    sha256: Option<String>,
}

#[derive(serde::Deserialize)]
struct GhAsset {
    name: String,
    size: u64,
    browser_download_url: String,
    #[serde(default)]
    digest: Option<String>,
}

#[derive(serde::Deserialize)]
struct GhRelease {
    tag_name: String,
    #[serde(default)]
    assets: Vec<GhAsset>,
}

fn agent() -> ureq::Agent {
    ureq::Agent::config_builder()
        .user_agent(concat!("zyperos-installer/", env!("CARGO_PKG_VERSION")))
        .timeout_connect(Some(std::time::Duration::from_secs(15)))
        .build()
        .into()
}

fn unreachable(e: ureq::Error) -> String {
    match e {
        ureq::Error::StatusCode(403) | ureq::Error::StatusCode(429) => {
            "GitHub is asking for a break: too many checks from this network for now. Try again in a while.".into()
        }
        ureq::Error::StatusCode(code) => format!("PortMaster's GitHub answered {code}. Try again in a while."),
        e => format!("Couldn't reach GitHub, where PortMaster is downloaded from: {e}"),
    }
}

/// GitHub's API, or another server for the tests:
/// ZYPEROS_INSTALLER_PM_API names a base like http://127.0.0.1:8000, which
/// answers /repos/PortsMaster/PortMaster-GUI/releases/latest as GitHub does,
/// and whose own addresses the file may then come from. Debug builds only.
fn api() -> (String, String) {
    #[cfg(debug_assertions)]
    if let Ok(base) = std::env::var("ZYPEROS_INSTALLER_PM_API") {
        let base = base.trim_end_matches('/').to_string();
        return (base.clone(), base + "/");
    }
    ("https://api.github.com".into(), format!("https://github.com/{REPO}/releases/download/"))
}

/// PortMaster's latest release and its full installer
pub fn latest() -> Result<Release, String> {
    let (api, downloads) = api();
    latest_from(&api, &downloads)
}

/// The same from the API at `api`; the file must come from under
/// `downloads`, PortMaster's own releases
fn latest_from(api: &str, downloads: &str) -> Result<Release, String> {
    let mut response = agent()
        .get(&format!("{api}/repos/{REPO}/releases/latest"))
        .header("Accept", "application/vnd.github+json")
        .call()
        .map_err(unreachable)?;
    let text = response.body_mut().read_to_string().map_err(unreachable)?;
    let release: GhRelease = serde_json::from_str(&text).map_err(|e| format!("Reading PortMaster's release: {e}"))?;
    let version = release.tag_name.trim().to_string();
    if version.is_empty() || version.len() > 31 || !version.bytes().all(|b| b.is_ascii_alphanumeric() || b"._-".contains(&b)) {
        return Err(format!("PortMaster's latest release has an odd name: {version:?}"));
    }
    let asset = release
        .assets
        .into_iter()
        .find(|a| a.name == FILE)
        .ok_or_else(|| format!("PortMaster {version} has no {FILE} to download."))?;
    if !asset.browser_download_url.starts_with(downloads) || asset.size == 0 {
        return Err(format!("PortMaster {version}'s {FILE} isn't on PortMaster's own releases."));
    }
    let sha256 = asset
        .digest
        .as_deref()
        .and_then(|d| d.strip_prefix("sha256:"))
        .filter(|h| h.len() == 64 && h.bytes().all(|b| b.is_ascii_hexdigit()))
        .map(str::to_ascii_lowercase);
    Ok(Release { version, bytes: asset.size, url: asset.browser_download_url, sha256 })
}

fn hex(bytes: &[u8]) -> String {
    bytes.iter().map(|b| format!("{b:02x}")).collect()
}

/// Whether a makeself archive's header says the size it is: its first
/// skip= lines, then the payload filesizes= names. Read as text, never run.
/// What the handheld checks first too (pm-install.py's makeself_parts), so a
/// file cut short or not PortMaster's is never put on the card.
pub fn whole(path: &Path) -> Result<(), String> {
    let mut f = std::fs::File::open(path).map_err(|e| format!("Reading {FILE}: {e}"))?;
    let size = f.metadata().map_err(|e| format!("Reading {FILE}: {e}"))?.len();
    let mut head = Vec::with_capacity(HEADER_MAX);
    (&mut f).take(HEADER_MAX as u64).read_to_end(&mut head).map_err(|e| format!("Reading {FILE}: {e}"))?;
    let not = || format!("The download isn't PortMaster's {FILE}: its header doesn't say its size.");
    let field = |text: &[u8], key: &str| -> Option<String> {
        let text = String::from_utf8_lossy(text);
        let line = text.lines().find(|l| l.starts_with(&format!("{key}=\"")))?;
        let rest = &line[key.len() + 2..];
        Some(rest[..rest.find('"')?].to_string())
    };
    if !head.starts_with(b"#!") {
        return Err(not());
    }
    let skip: usize = field(&head, "skip").and_then(|s| s.parse().ok()).ok_or_else(not)?;
    let mut offset = 0usize;
    for _ in 0..skip {
        offset += head[offset..].iter().position(|&b| b == b'\n').ok_or_else(not)? + 1;
    }
    let sizes = field(&head[..offset], "filesizes").ok_or_else(not)?;
    let payload: u64 = sizes.split_whitespace().map(|s| s.parse::<u64>().map_err(|_| not())).sum::<Result<u64, _>>()?;
    if offset as u64 + payload != size {
        return Err(format!("{FILE} is {size} bytes, and its header says {}. Try again.", offset as u64 + payload));
    }
    Ok(())
}

/// The installer's own folder for PortMaster's file, `cache`/portmaster,
/// this user's alone
fn private_dir(dir: &Path) -> Result<(), String> {
    std::fs::create_dir_all(dir).map_err(|e| format!("Making a folder for PortMaster's file: {e}"))?;
    #[cfg(unix)]
    {
        use std::os::unix::fs::{MetadataExt, PermissionsExt};
        let meta = std::fs::symlink_metadata(dir).map_err(|e| format!("PortMaster's folder: {e}"))?;
        // SAFETY: geteuid has no preconditions and cannot fail
        if !meta.is_dir() || meta.uid() != unsafe { libc::geteuid() } {
            return Err("The folder for PortMaster's file isn't this user's own.".into());
        }
        std::fs::set_permissions(dir, std::fs::Permissions::from_mode(0o700))
            .map_err(|e| format!("PortMaster's folder: {e}"))?;
    }
    Ok(())
}

/// The first `bytes` of a file into `hash`
fn sum_of(file: &mut std::fs::File, bytes: u64, hash: &mut Sha256) -> io::Result<()> {
    file.seek(SeekFrom::Start(0))?;
    const CHUNK: usize = 1 << 20;
    let mut buf = vec![0u8; CHUNK];
    let mut left = bytes;
    while left > 0 {
        let n = file.read(&mut buf[..left.min(CHUNK as u64) as usize])?;
        if n == 0 {
            return Err(io::Error::new(io::ErrorKind::UnexpectedEof, "shorter than it was"));
        }
        hash.update(&buf[..n]);
        left -= n as u64;
    }
    Ok(())
}

/// PortMaster's full installer in the installer's cache folder, `cache`:
/// the one there when it is whole and checks out, else downloaded, going on
/// from what a download cut off left (FILE.part), and checked. Older
/// releases' files there go. Returns its path.
pub fn fetch(
    release: &Release,
    cache: &Path,
    progress: &mut dyn FnMut(Progress),
    cancelled: &dyn Fn() -> bool,
) -> Result<PathBuf, String> {
    let top = cache.join("portmaster");
    private_dir(&top)?;
    // One release kept: a newer one's file replaces the last one's
    for e in std::fs::read_dir(&top).map_err(|e| format!("PortMaster's folder: {e}"))?.flatten() {
        if e.file_name().as_os_str() != std::ffi::OsStr::new(&release.version) {
            let _ = std::fs::remove_dir_all(e.path());
        }
    }
    let dir = top.join(&release.version);
    private_dir(&dir)?;
    let path = dir.join(FILE);
    let part = dir.join(format!("{FILE}.part"));
    let total = release.bytes;
    let check = |hash: Sha256| -> Result<(), String> {
        let got = hex(&hash.finalize());
        match &release.sha256 {
            Some(want) if *want != got => Err(format!(
                "{FILE} didn't match the checksum GitHub keeps for it, so it wasn't used. Try again."
            )),
            _ => Ok(()),
        }
    };
    // Kept from a card before: used again when it still checks out
    if std::fs::metadata(&path).is_ok_and(|m| m.is_file() && m.len() == total) {
        let mut hash = Sha256::new();
        let kept = std::fs::File::open(&path).and_then(|mut f| sum_of(&mut f, total, &mut hash)).is_ok()
            && check(hash).is_ok()
            && whole(&path).is_ok();
        if kept {
            progress(Progress::PortMaster { done: total, total });
            return Ok(path);
        }
        let _ = std::fs::remove_file(&path);
    }
    // Opened to write, not to append: Windows refuses to cut short a file
    // opened only to append, and a start over cuts it to nothing
    let mut file = std::fs::OpenOptions::new()
        .read(true)
        .write(true)
        .create(true)
        .truncate(false)
        .open(&part)
        .map_err(|e| format!("Saving PortMaster's file: {e}"))?;
    let saving = |e: io::Error| format!("Saving PortMaster's file: {e}");
    // Nothing kept: the file emptied, and written from its start
    let restart = |file: &mut std::fs::File| -> Result<(), String> {
        file.set_len(0).map_err(saving)?;
        file.seek(SeekFrom::Start(0)).map(|_| ()).map_err(saving)
    };
    let mut have = file.metadata().map_err(saving)?.len();
    if have > total {
        restart(&mut file)?;
        have = 0;
    }
    // What a cut-off download left, hashed again: the rest goes on after it
    let mut hash = Sha256::new();
    if have > 0 && sum_of(&mut file, have, &mut hash).is_err() {
        restart(&mut file)?;
        hash = Sha256::new();
        have = 0;
    }
    file.seek(SeekFrom::Start(have)).map_err(saving)?;
    progress(Progress::PortMaster { done: have, total });
    if have < total {
        let mut request = agent().get(&release.url);
        if have > 0 {
            request = request.header("Range", &format!("bytes={have}-"));
        }
        let response = request.call().map_err(unreachable)?;
        // A server that sends it whole, not from where it stopped: from the
        // start again
        if have > 0 && response.status().as_u16() != 206 {
            restart(&mut file)?;
            hash = Sha256::new();
            have = 0;
        }
        let mut body = response.into_body().into_reader();
        let mut buf = vec![0u8; 256 * 1024];
        loop {
            if cancelled() {
                file.sync_all().map_err(|e| format!("Saving PortMaster's file: {e}"))?;
                return Err("cancelled".into());
            }
            let n = body.read(&mut buf).map_err(|e| format!("Downloading {FILE}: {e}. Try again: it goes on from there."))?;
            if n == 0 {
                break;
            }
            if have + n as u64 > total {
                drop(file);
                let _ = std::fs::remove_file(&part);
                return Err(format!("GitHub sent more of {FILE} than its {total} bytes. Try again."));
            }
            file.write_all(&buf[..n]).map_err(|e| format!("Saving PortMaster's file: {e}"))?;
            hash.update(&buf[..n]);
            have += n as u64;
            progress(Progress::PortMaster { done: have, total });
        }
        file.sync_all().map_err(|e| format!("Saving PortMaster's file: {e}"))?;
    }
    drop(file);
    if have != total {
        return Err(format!("The download of {FILE} stopped at {have} of {total} bytes. Try again: it goes on from there."));
    }
    if let Err(e) = check(hash).and_then(|()| whole(&part)) {
        let _ = std::fs::remove_file(&part);
        return Err(e);
    }
    std::fs::rename(&part, &path).map_err(|e| format!("Saving PortMaster's file: {e}"))?;
    Ok(path)
}

/// Whether a mounted games partition has PortMaster's full installer in
/// Roms/Ports/PortMaster-offline
pub fn on_card(root: &Path) -> bool {
    DIR.iter().fold(root.to_path_buf(), |p, part| p.join(part)).join(FILE).is_file()
}

/// Free bytes on the volume at `path`, None when the system doesn't say
#[cfg(unix)]
#[allow(clippy::unnecessary_cast)] // statvfs's field types differ between systems
pub(crate) fn free_bytes(path: &Path) -> Option<u64> {
    use std::os::unix::ffi::OsStrExt;
    let c = std::ffi::CString::new(path.as_os_str().as_bytes()).ok()?;
    // SAFETY: statvfs fills the struct it is given from a NUL-terminated path
    let mut st: libc::statvfs = unsafe { std::mem::zeroed() };
    (unsafe { libc::statvfs(c.as_ptr(), &mut st) } == 0).then(|| st.f_bavail as u64 * st.f_frsize as u64)
}

#[cfg(windows)]
pub(crate) fn free_bytes(path: &Path) -> Option<u64> {
    use std::os::windows::ffi::OsStrExt;
    use windows::core::PCWSTR;
    use windows::Win32::Storage::FileSystem::GetDiskFreeSpaceExW;
    let wide: Vec<u16> = path.as_os_str().encode_wide().chain(Some(0)).collect();
    let mut free = 0u64;
    // SAFETY: a NUL-terminated path and a u64 to fill
    unsafe { GetDiskFreeSpaceExW(PCWSTR(wide.as_ptr()), Some(&mut free as *mut u64), None, None) }.ok()?;
    Some(free)
}

/// A file's bytes as the card has them, not as this computer's memory does
/// (pico8.rs's read_back, for a file too big to hold whole): its SHA-256
fn card_sum(path: &Path, total: u64, progress: &mut dyn FnMut(Progress), cancelled: &dyn Fn() -> bool)
    -> Result<[u8; 32], String> {
    let mut file = std::fs::File::open(path).map_err(|e| format!("Reading {FILE} back from the card: {e}"))?;
    #[cfg(target_os = "macos")]
    {
        use std::os::unix::io::AsRawFd;
        // SAFETY: a valid descriptor, and F_NOCACHE takes an int
        unsafe { libc::fcntl(file.as_raw_fd(), libc::F_NOCACHE, 1) };
    }
    #[cfg(target_os = "linux")]
    {
        use std::os::unix::io::AsRawFd;
        // SAFETY: a valid descriptor; advice only
        unsafe { libc::posix_fadvise(file.as_raw_fd(), 0, 0, libc::POSIX_FADV_DONTNEED) };
    }
    let mut hash = Sha256::new();
    let mut buf = vec![0u8; 1 << 20];
    let mut done = 0u64;
    loop {
        if cancelled() {
            return Err("cancelled".into());
        }
        let n = file.read(&mut buf).map_err(|e| format!("Reading {FILE} back from the card: {e}"))?;
        if n == 0 {
            break;
        }
        hash.update(&buf[..n]);
        done += n as u64;
        progress(Progress::PortMasterCheck { done: done.min(total), total });
    }
    Ok(hash.finalize().into())
}

/// PortMaster's file, `src` (fetched and checked), into
/// Roms/Ports/PortMaster-offline on a mounted games partition: to a
/// temporary name, synced, read back and compared, then renamed over the
/// one there, so a copy that fails or is stopped leaves the card as it was.
pub fn copy_to(
    volume: &Path,
    src: &Path,
    progress: &mut dyn FnMut(Progress),
    cancelled: &dyn Fn() -> bool,
) -> Result<(), String> {
    let dir = DIR.iter().fold(volume.to_path_buf(), |p, part| p.join(part));
    let total = std::fs::metadata(src).map_err(|e| format!("Reading {FILE}: {e}"))?.len();
    std::fs::create_dir_all(&dir)
        .map_err(|e| format!("Making Roms/Ports/PortMaster-offline on the card: {e}. Nothing was written."))?;
    let dest = dir.join(FILE);
    let part = dir.join(format!("{FILE}.part"));
    let _ = std::fs::remove_file(&part);
    // The one there now is replaced, so its room counts
    let there = std::fs::metadata(&dest).map(|m| m.len()).unwrap_or(0);
    if let Some(free) = free_bytes(&dir) {
        let need = total + MARGIN;
        if free + there < need {
            return Err(format!(
                "The card needs {} MB free for PortMaster's file, and has {} MB. Nothing was written.",
                need.div_ceil(1_000_000),
                (free + there) / 1_000_000
            ));
        }
    }
    let result = (|| {
        let mut from = std::fs::File::open(src).map_err(|e| format!("Reading {FILE}: {e}"))?;
        let mut to = std::fs::OpenOptions::new()
            .write(true)
            .create_new(true)
            .open(&part)
            .map_err(|e| format!("Copying {FILE} to the card: {e}"))?;
        let mut want = Sha256::new();
        let mut buf = vec![0u8; 1 << 20];
        let mut done = 0u64;
        progress(Progress::PortMasterCopy { done, total });
        loop {
            if cancelled() {
                return Err("cancelled".to_string());
            }
            let n = from.read(&mut buf).map_err(|e| format!("Reading {FILE}: {e}"))?;
            if n == 0 {
                break;
            }
            to.write_all(&buf[..n]).map_err(|e| format!("Copying {FILE} to the card: {e}"))?;
            want.update(&buf[..n]);
            done += n as u64;
            progress(Progress::PortMasterCopy { done, total });
        }
        to.sync_all().map_err(|e| format!("Copying {FILE} to the card: {e}"))?;
        drop(to);
        let want: [u8; 32] = want.finalize().into();
        if card_sum(&part, total, progress, cancelled)? != want {
            return Err(format!(
                "The card didn't read back {FILE} as it was written. The card may be failing: try again, or another card."
            ));
        }
        std::fs::rename(&part, &dest)
            .or_else(|_| std::fs::remove_file(&dest).and_then(|_| std::fs::rename(&part, &dest)))
            .map_err(|e| format!("Putting {FILE} in Roms/Ports/PortMaster-offline: {e}"))
    })();
    if result.is_err() {
        let _ = std::fs::remove_file(&part);
    }
    result
}

#[cfg(test)]
mod tests {
    use super::*;

    fn temp(name: &str) -> PathBuf {
        let d = std::env::temp_dir().join(format!("zyperos-installer-pm-{name}-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&d);
        std::fs::create_dir_all(&d).unwrap();
        d
    }

    /// A makeself archive's shape, as PortMaster's are: its header's lines,
    /// skip= of them, then `payload` bytes (made-up, never a real payload)
    fn makeself(payload: &[u8]) -> Vec<u8> {
        let lines = [
            "#!/bin/sh".to_string(),
            "# This script was generated using Makeself 2.5.0".to_string(),
            format!("filesizes=\"{}\"", payload.len()),
            "skip=\"4\"".to_string(),
        ];
        let mut v = (lines.join("\n") + "\n").into_bytes();
        v.extend_from_slice(payload);
        v
    }

    fn payload() -> Vec<u8> {
        (0..300_000u32).map(|i| (i * 31 % 251) as u8).collect()
    }

    /// A server on this computer answering as GitHub does: the latest
    /// release, and the file (with ranges, unless `ranges` is false), at most
    /// `requests` requests; each request's Range header is kept in `asked`
    fn fake_github(file: Vec<u8>, digest: String, ranges: bool, requests: usize, cut: Option<usize>)
        -> (String, std::sync::Arc<std::sync::Mutex<Vec<String>>>) {
        use std::io::{BufRead, BufReader};
        let listener = std::net::TcpListener::bind("127.0.0.1:0").unwrap();
        let base = format!("http://{}", listener.local_addr().unwrap());
        let api = base.clone();
        let asked = std::sync::Arc::new(std::sync::Mutex::new(Vec::new()));
        let log = asked.clone();
        std::thread::spawn(move || {
            for stream in listener.incoming().take(requests) {
                let mut stream = stream.unwrap();
                let mut reader = BufReader::new(stream.try_clone().unwrap());
                let mut line = String::new();
                reader.read_line(&mut line).unwrap();
                let path = line.split_whitespace().nth(1).unwrap_or("").to_string();
                let mut range = String::new();
                loop {
                    let mut h = String::new();
                    if reader.read_line(&mut h).unwrap() <= 2 {
                        break;
                    }
                    if let Some(v) = h.to_ascii_lowercase().strip_prefix("range: bytes=") {
                        range = v.trim().trim_end_matches('-').to_string();
                    }
                }
                log.lock().unwrap().push(format!("{path} {range}"));
                let json = format!(
                    r#"{{"tag_name":"2026.11.17-0700","assets":[
                        {{"name":"Install.Full.x86_64.PortMaster.sh","size":9,"browser_download_url":"{api}/dl/x86"}},
                        {{"name":"Install.Full.PortMaster.sh","size":{},"digest":"{digest}","browser_download_url":"{api}/dl/full"}}]}}"#,
                    file.len()
                );
                let (status, body): (&str, Vec<u8>) = match path.as_str() {
                    "/repos/PortsMaster/PortMaster-GUI/releases/latest" => ("200 OK", json.into_bytes()),
                    "/dl/full" if ranges && !range.is_empty() => {
                        ("206 Partial Content", file[range.parse::<usize>().unwrap()..].to_vec())
                    }
                    "/dl/full" => ("200 OK", file.clone()),
                    _ => ("404 Not Found", b"{}".to_vec()),
                };
                // A connection that drops partway: the length promised, part sent
                let send = match (path.as_str(), cut) {
                    ("/dl/full", Some(n)) if range.is_empty() => &body[..n],
                    _ => &body[..],
                };
                let head = format!("HTTP/1.1 {status}\r\nContent-Length: {}\r\nConnection: close\r\n\r\n", body.len());
                let _ = stream.write_all(head.as_bytes());
                let _ = stream.write_all(send);
            }
        });
        (base, asked)
    }

    #[test]
    fn finds_the_full_installer_in_portmasters_latest_release() {
        let file = makeself(&payload());
        let digest = format!("sha256:{}", hex(&Sha256::digest(&file)));
        let (base, _) = fake_github(file.clone(), digest.clone(), true, 2, None);
        let r = latest_from(&base, &(base.clone() + "/")).unwrap();
        assert_eq!((r.version.as_str(), r.bytes), ("2026.11.17-0700", file.len() as u64));
        assert_eq!(r.sha256.as_deref(), Some(&digest[7..]));
        assert!(r.url.ends_with("/dl/full"), "the aarch64 one, not x86_64's: {}", r.url);
        // Anywhere but PortMaster's own releases is refused
        let e = latest_from(&base, "https://github.com/PortsMaster/PortMaster-GUI/releases/download/").unwrap_err();
        assert!(e.contains("isn't on PortMaster's own releases"), "{e}");
    }

    #[test]
    fn downloads_checks_keeps_and_goes_on_after_a_cut() {
        let file = makeself(&payload());
        let digest = format!("sha256:{}", hex(&Sha256::digest(&file)));
        let cache = temp("fetch");

        // Cut off partway: what came is kept, and the next try asks for the rest
        let (base, asked) = fake_github(file.clone(), digest.clone(), true, 4, Some(100_000));
        let r = latest_from(&base, &(base.clone() + "/")).unwrap();
        let e = fetch(&r, &cache, &mut |_| {}, &|| false).unwrap_err();
        assert!(e.contains("goes on from there"), "{e}");
        let part = cache.join("portmaster/2026.11.17-0700").join(format!("{FILE}.part"));
        assert_eq!(std::fs::metadata(&part).unwrap().len(), 100_000);
        let mut last = None;
        let path = fetch(&r, &cache, &mut |p| last = Some(p), &|| false).unwrap();
        assert_eq!(std::fs::read(&path).unwrap(), file);
        assert_eq!(last, Some(Progress::PortMaster { done: file.len() as u64, total: file.len() as u64 }));
        assert!(asked.lock().unwrap().contains(&"/dl/full 100000".to_string()), "{:?}", asked.lock().unwrap());
        assert!(!part.exists());

        // A second card: the kept file, nothing downloaded
        let before = asked.lock().unwrap().len();
        assert_eq!(fetch(&r, &cache, &mut |_| {}, &|| false).unwrap(), path);
        assert_eq!(asked.lock().unwrap().len(), before);

        // A newer release: the last one's file goes
        let newer = Release { version: "2026.12.01-0000".into(), ..r.clone() };
        let (base2, _) = fake_github(file.clone(), digest.clone(), false, 1, None);
        let newer = Release { url: format!("{base2}/dl/full"), ..newer };
        fetch(&newer, &cache, &mut |_| {}, &|| false).unwrap();
        assert!(!cache.join("portmaster/2026.11.17-0700").exists());
        let _ = std::fs::remove_dir_all(&cache);
    }

    #[test]
    fn a_server_without_ranges_starts_over() {
        let file = makeself(&payload());
        let digest = format!("sha256:{}", hex(&Sha256::digest(&file)));
        let cache = temp("noranges");
        let (base, _) = fake_github(file.clone(), digest, false, 3, Some(50_000));
        let r = latest_from(&base, &(base.clone() + "/")).unwrap();
        assert!(fetch(&r, &cache, &mut |_| {}, &|| false).is_err());
        let path = fetch(&r, &cache, &mut |_| {}, &|| false).unwrap();
        assert_eq!(std::fs::read(path).unwrap(), file);
        let _ = std::fs::remove_dir_all(&cache);
    }

    #[test]
    fn a_wrong_checksum_or_header_is_refused() {
        let file = makeself(&payload());
        let cache = temp("wrong");
        let (base, _) = fake_github(file.clone(), format!("sha256:{}", "0".repeat(64)), true, 2, None);
        let r = latest_from(&base, &(base.clone() + "/")).unwrap();
        let e = fetch(&r, &cache, &mut |_| {}, &|| false).unwrap_err();
        assert!(e.contains("didn't match the checksum"), "{e}");
        assert!(!cache.join("portmaster/2026.11.17-0700").join(FILE).exists());

        // Its header saying another size: not PortMaster's, or cut
        let dir = temp("header");
        let mut short = file.clone();
        short.truncate(file.len() - 10);
        std::fs::write(dir.join("a"), &short).unwrap();
        assert!(whole(&dir.join("a")).unwrap_err().contains("its header says"));
        std::fs::write(dir.join("b"), b"<html>not it</html>").unwrap();
        assert!(whole(&dir.join("b")).is_err());
        std::fs::write(dir.join("c"), &file).unwrap();
        assert!(whole(&dir.join("c")).is_ok());
        let _ = std::fs::remove_dir_all(&cache);
        let _ = std::fs::remove_dir_all(&dir);
    }

    #[test]
    fn copies_to_the_card_reads_back_and_replaces() {
        let file = makeself(&payload());
        let src = temp("src").join(FILE);
        std::fs::write(&src, &file).unwrap();
        let volume = temp("volume");
        assert!(!on_card(&volume));
        let mut phases = Vec::new();
        copy_to(&volume, &src, &mut |p| phases.push(p), &|| false).unwrap();
        assert!(on_card(&volume));
        let dest = volume.join("Roms/Ports/PortMaster-offline").join(FILE);
        assert_eq!(std::fs::read(&dest).unwrap(), file);
        assert!(!dest.with_file_name(format!("{FILE}.part")).exists());
        let n = file.len() as u64;
        assert!(phases.contains(&Progress::PortMasterCopy { done: n, total: n }));
        assert_eq!(phases.last(), Some(&Progress::PortMasterCheck { done: n, total: n }));
        // Again over it: replaced
        std::fs::write(&dest, b"an older one").unwrap();
        copy_to(&volume, &src, &mut |_| {}, &|| false).unwrap();
        assert_eq!(std::fs::read(&dest).unwrap(), file);
        // Stopped: the card as it was, no temporary file
        std::fs::write(&dest, b"an older one").unwrap();
        assert_eq!(copy_to(&volume, &src, &mut |_| {}, &|| true).unwrap_err(), "cancelled");
        assert_eq!(std::fs::read(&dest).unwrap(), b"an older one");
        assert!(!dest.with_file_name(format!("{FILE}.part")).exists());
        let _ = std::fs::remove_dir_all(&volume);
        let _ = std::fs::remove_dir_all(src.parent().unwrap());
    }

    /// The folder and the file are the handheld's (src/pminstall.h's
    /// PM_OFFLINE_DIR, PM_OFFLINE_FILES, the first of them)
    #[test]
    fn the_handheld_looks_where_this_puts_it() {
        let header = include_str!("../../../../src/pminstall.h");
        let dir = header.lines().find_map(|l| l.strip_prefix("#define PM_OFFLINE_DIR ")).unwrap().trim();
        assert_eq!(dir, format!("\"{}\"", DIR[2]));
        assert_eq!(&DIR[..2], ["Roms", "Ports"]);
        let files = header.lines().find_map(|l| l.strip_prefix("#define PM_OFFLINE_FILES ")).unwrap();
        assert!(files.trim().starts_with(&format!("\"{FILE}\"")), "{files}");
    }

    /// The real thing, over the network: PortMaster's latest release's full
    /// installer, its size and checksum
    #[test]
    #[ignore]
    fn finds_portmasters_latest() {
        let r = latest().unwrap();
        println!("PortMaster {} {} bytes sha256 {:?}", r.version, r.bytes, r.sha256);
        assert!(r.bytes > 100 << 20 && r.sha256.is_some());
    }
}
