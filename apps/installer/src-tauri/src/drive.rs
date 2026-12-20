// Update over Flash Drive (docs/updates.md, "Over Flash Drive"): a
// release's System Update files for a handheld whose card is this
// computer's Flash Drive, put in one folder on that card, for the handheld
// to install with no network of its own. Nothing else of the card is
// written: never its system (cards.rs and main.rs keep refusing a Flash
// Drive for every image job), never the disk, so no password is asked.
//
// The handheld says what it is in a note at the card's root, which it
// writes as Flash Drive starts (NOTE, the launcher's up_handheld_write): its
// device, its ZyperOS and system versions, whether its card has system
// slots, its Update Channel, and whether it takes updates at all. The
// release is the one its own update program would take on that channel
// (release::for_handheld). Its files are the release's own, each checked
// here against the release's SHA256SUMS, the pack also against its list's
// pack line; the handheld's update program checks the list's signature and
// every file again, as for any source, so nothing is trusted for having
// come this way. A system's closed files (the ones its list names, as the
// Brick's does) come from where its list says they are published, checked
// against the list (closed.rs), into the folder's closed/, where the update
// program takes them first.
//
// They go in .userdata/<device>/update/drive.new/, which is renamed whole to
// drive/ once every file is there: the handheld reads drive/ only, so a copy
// cut short is never taken for a whole one, and the launcher's next start
// removes a drive.new/ left behind.
//
// The card itself is not trusted either. A card formatted with links (ext4,
// APFS, HFS+; exFAT has none) could have .userdata, the device's folder,
// update, drive.new or drive be a link to a folder of the computer's own,
// and what is removed and written here would land there. So the volume must
// be a volume's own root (volume), every folder on the way is checked to be
// a plain folder, none a link, and to be under the volume's real path
// (plain_dir), and anything else refuses the job before a byte is written.

use std::cmp::Ordering;
use std::io::Write;
use std::path::{Path, PathBuf};

use crate::cards::Device;
use crate::closed::{self, ClosedFile};
use crate::release::{self, Asset, Release};
use crate::writer::Progress;

/// The handheld's note at the card's root (src/xfer_screen.h's
/// UP_HANDHELD_FILE)
pub const NOTE: &str = ".zyperos-handheld";

/// The room the handheld's update program keeps free beyond what it stages
/// (update/main.c's SPACE_MARGIN)
const MARGIN: u64 = 32 << 20;

/// What the note says of the handheld
#[derive(serde::Serialize, Clone, Debug, PartialEq)]
pub struct Handheld {
    /// Its device id: its .userdata folder, and its lists' names
    pub device: String,
    /// ZyperOS's version (ZyperOS/VERSION)
    pub version: String,
    /// Its system's version ("-" for none)
    pub system: String,
    /// Its card has two system slots, so a new system goes in too
    pub slots: bool,
    /// Its Update Channel is Test
    pub test: bool,
    /// Why it takes no update, in words; None when it does
    pub off: Option<String>,
}

/// The note, read; None for one that isn't a handheld's note, or names a
/// device this installer doesn't know
pub fn parse(text: &str) -> Option<Handheld> {
    let mut lines = text.lines().map(str::trim).filter(|l| !l.is_empty() && !l.starts_with('#'));
    if lines.next()? != "zyperos-handheld 1" {
        return None;
    }
    let (mut device, mut version, mut system, mut slots, mut test, mut updates) =
        (None, None, None, false, false, None);
    for line in lines {
        let (key, value) = line.split_once(' ').unwrap_or((line, ""));
        match key {
            "device" => device = Device::from_id(value).map(|d| d.id().to_string()),
            "version" => version = Some(value.to_string()),
            "system" => system = Some(value.to_string()),
            "slots" => slots = value == "yes",
            "channel" => test = value == "test",
            "updates" => updates = Some(value.to_string()),
            _ => {}
        }
    }
    let version = version.filter(|v| !v.is_empty() && v != "-")?;
    let off = match updates?.as_str() {
        "on" => None,
        why => Some(off_words(why.strip_prefix("off").unwrap_or(why).trim()).to_string()),
    };
    Some(Handheld { device: device?, version, system: system.unwrap_or_else(|| "-".into()), slots, test, off })
}

fn off_words(code: &str) -> &'static str {
    match code {
        "no-system" => "This handheld's system was made without System Update. Put its card in a card reader and \
                        choose Update once to turn it on.",
        "no-key" => "This handheld's system has no key to check an update with, so it takes none this way. Put its \
                     card in a card reader to update it.",
        _ => "This handheld takes no update this way. Put its card in a card reader and choose Update.",
    }
}

/// The note on the Flash Drive mounted at `root`, if there is one
pub fn read(root: &Path) -> Option<Handheld> {
    let path = root.join(NOTE);
    // The note itself, never a file of the computer's a link points to
    std::fs::symlink_metadata(&path).ok().filter(|m| m.is_file())?;
    let bytes = std::fs::read(path).ok().filter(|b| b.len() <= 4096)?;
    parse(std::str::from_utf8(&bytes).ok()?)
}

/// What a release's update list says that matters here
#[derive(Debug, Default)]
struct List {
    version: String,
    min_system: String,
    /// pack <name> <size> <sha256>
    pack: Option<(String, u64, String)>,
    /// Every file's size: the room its copy takes on the handheld's card
    files: u64,
    closed: Vec<ClosedFile>,
}

fn read_list(text: &str) -> Result<List, String> {
    let mut l = List::default();
    for line in text.lines() {
        let f: Vec<&str> = line.split(' ').collect();
        match f[..] {
            ["version", v] => l.version = v.to_string(),
            ["min-system", v] => l.min_system = v.to_string(),
            ["pack", name, size, sha] => l.pack = Some((name.to_string(), size.parse().unwrap_or(0), sha.to_string())),
            ["file", _, size, ..] => l.files += size.parse::<u64>().unwrap_or(0),
            ["closed", sha, size, name, url] => {
                l.closed.push(closed::file(size, name, sha, url).map_err(|why| format!("a closed line ({why})"))?)
            }
            ["end", ..] => break,
            _ => {}
        }
    }
    Ok(l)
}

/// What went on the card
#[derive(Debug, PartialEq)]
pub struct Staged {
    pub version: String,
    /// A new system came too
    pub system: bool,
}

/// Bytes in a folder's files, all of them
fn size_of(dir: &Path) -> u64 {
    std::fs::read_dir(dir).into_iter().flatten().flatten().fold(0, |n, e| match e.file_type() {
        Ok(t) if t.is_dir() => n + size_of(&e.path()),
        Ok(_) => n + e.metadata().map(|m| m.len()).unwrap_or(0),
        Err(_) => n,
    })
}

fn remove(dir: &Path) {
    let _ = std::fs::remove_dir_all(dir);
}

/// `root`, where the computer mounted the Flash Drive, is a volume's own
/// root, and no link: on Windows a drive's root, elsewhere a mount point (a
/// folder on another device than the folder it is in). A folder inside
/// another volume is never taken for the card, whatever its path says, and
/// neither is the computer's own root
pub fn volume(root: &Path) -> Result<(), String> {
    let not = || format!("{} is not the Flash Drive's own volume. Nothing was written.", root.display());
    let m = std::fs::symlink_metadata(root)
        .map_err(|e| format!("Reading the Flash Drive at {}: {e}", root.display()))?;
    if !m.is_dir() {
        return Err(not());
    }
    #[cfg(unix)]
    {
        use std::os::unix::fs::MetadataExt;
        let parent = root.parent().ok_or_else(not)?;
        let around = std::fs::metadata(parent).map_err(|e| format!("Reading {}: {e}", parent.display()))?;
        if around.dev() == m.dev() {
            return Err(not());
        }
    }
    #[cfg(windows)]
    {
        use std::path::Component;
        if !root.components().all(|c| matches!(c, Component::Prefix(_) | Component::RootDir)) {
            return Err(not());
        }
    }
    Ok(())
}

/// The refusal for a link, or a file, where the card's folder `parts`
/// should be
fn linked(parts: &[&str]) -> String {
    format!(
        "The handheld's card has a link or a file where its folder {} should be, and the installer never writes \
         through one. Nothing was written.",
        parts.join("/")
    )
}

/// The card's folder `parts` (each one a name, from the root down), with
/// each part made where it isn't there yet. Every part of the way, the root
/// too, must be a plain folder and no link, and the folder's real path must
/// be under the root's: anything else refuses the job. A part is only made
/// where none was, so once one is made the ones under it are new too, and a
/// refusal has written nothing
fn plain_dir(root: &Path, parts: &[&str]) -> Result<PathBuf, String> {
    let mut at = root.to_path_buf();
    for n in 0..=parts.len() {
        if n > 0 {
            at.push(parts[n - 1]);
        }
        match std::fs::symlink_metadata(&at) {
            Ok(m) if m.is_dir() => {}
            Ok(_) => return Err(linked(&parts[..n])),
            Err(e) if n > 0 && e.kind() == std::io::ErrorKind::NotFound => std::fs::create_dir(&at)
                .map_err(|e| format!("Making {} on the handheld's card: {e}", parts[..n].join("/")))?,
            Err(e) => return Err(format!("Reading {} on the handheld's card: {e}", at.display())),
        }
    }
    let real = |p: &Path| p.canonicalize().map_err(|e| format!("Reading {} on the handheld's card: {e}", p.display()));
    if !real(&at)?.starts_with(real(root)?) {
        return Err(linked(parts));
    }
    Ok(at)
}

/// The card's folder `parts`, where one may be from before: a plain folder
/// or nothing, never a link or a file
fn plain_or_none(root: &Path, parts: &[&str]) -> Result<(), String> {
    let at = parts.iter().fold(root.to_path_buf(), |p, part| p.join(part));
    match std::fs::symlink_metadata(&at) {
        Ok(m) if m.is_dir() => Ok(()),
        Ok(_) => Err(linked(parts)),
        Err(e) if e.kind() == std::io::ErrorKind::NotFound => Ok(()),
        Err(e) => Err(format!("Reading {} on the handheld's card: {e}", at.display())),
    }
}

/// The update for `h` from `release` (with its SHA256SUMS, `sums`) into the
/// card mounted at `root`. `download` saves a file of the release into a
/// folder, checked against the sums, telling `progress` (release::download);
/// `get` fetches a closed file; `cache` keeps those between cards; `free`
/// says the room left on a volume. On an error or a stop nothing of this
/// copy is left, and a drive/ put there before stays as it was.
#[allow(clippy::too_many_arguments)]
pub fn stage(
    root: &Path,
    h: &Handheld,
    release: &Release,
    sums: &str,
    download: &mut dyn FnMut(&Asset, &Path, &mut dyn FnMut(Progress)) -> Result<PathBuf, String>,
    get: &dyn Fn(&str) -> Result<Vec<u8>, String>,
    cache: Option<&Path>,
    free: &dyn Fn(&Path) -> Option<u64>,
    progress: &mut dyn FnMut(Progress),
    cancelled: &dyn Fn() -> bool,
) -> Result<Staged, String> {
    if let Some(why) = &h.off {
        return Err(format!("{why} Nothing was written."));
    }
    let device = Device::from_id(&h.device).ok_or("The handheld is one this installer doesn't know.")?;
    let the = device.spec().the;
    let version = release.version().to_string();
    if release::version_cmp(&version, &h.version) != Ordering::Greater {
        return Err(format!(
            "{} has ZyperOS {}, and ZyperOS {version} is the newest on its {} channel. There is no update to copy.",
            capital(the),
            h.version,
            if h.test { "Test" } else { "Stable" }
        ));
    }
    // Every folder on the way a plain one, and drive.new and drive plain
    // folders or none, before anything is removed or written
    let update = [".userdata", h.device.as_str(), "update"];
    let (new_parts, live_parts) = ([&update[..], &["drive.new"]].concat(), [&update[..], &["drive"]].concat());
    let dir = plain_dir(root, &update)?;
    plain_or_none(root, &new_parts)?;
    plain_or_none(root, &live_parts)?;
    let new = dir.join("drive.new");
    let live = dir.join("drive");
    remove(&new);
    std::fs::create_dir(&new).map_err(|e| format!("Making the update's folder on the handheld's card: {e}"))?;
    let result = stage_into(&new, root, h, device, release, sums, download, get, cache, free, progress, cancelled)
        .and_then(|staged| {
            // Whole, or not at all: the old copy goes only now, checked
            // again as it goes
            plain_or_none(root, &live_parts)?;
            remove(&live);
            std::fs::rename(&new, &live).map_err(|e| format!("Putting the update in place on the handheld's card: {e}"))?;
            Ok(staged)
        });
    if result.is_err() {
        remove(&new);
    }
    result
}

fn capital(s: &str) -> String {
    let mut c = s.chars();
    c.next().map(|f| f.to_uppercase().chain(c).collect()).unwrap_or_default()
}

#[allow(clippy::too_many_arguments)]
fn stage_into(
    new: &Path,
    root: &Path,
    h: &Handheld,
    device: Device,
    release: &Release,
    sums: &str,
    download: &mut dyn FnMut(&Asset, &Path, &mut dyn FnMut(Progress)) -> Result<PathBuf, String>,
    get: &dyn Fn(&str) -> Result<Vec<u8>, String>,
    cache: Option<&Path>,
    free: &dyn Fn(&Path) -> Option<u64>,
    progress: &mut dyn FnMut(Progress),
    cancelled: &dyn Fn() -> bool,
) -> Result<Staged, String> {
    let (id, version) = (h.device.as_str(), release.version());
    let the = device.spec().the;
    let file = |name: &str| -> Result<&Asset, String> {
        release.file(name).ok_or_else(|| format!("ZyperOS {version} has no update for {the} ({name})."))
    };
    // A list: downloaded, checked against the sums, read; its pack named
    // as the release names it, with the size and sum the release gives it.
    // The folder's list is of the release's own version; a system's has the
    // system's, which the handheld weighs against its own
    let mut list_of = |name: &str, pack: &str, progress: &mut dyn FnMut(Progress)| -> Result<(List, Asset), String> {
        let path = download(file(name)?, new, progress)?;
        let text = std::fs::read_to_string(&path).map_err(|e| format!("Reading {name}: {e}"))?;
        let list = read_list(&text).map_err(|e| format!("{name}: {e}"))?;
        let asset = file(pack)?.clone();
        let folder = name.ends_with("-update.txt");
        let agrees = (!folder || list.version == version)
            && list.pack.as_ref().is_some_and(|(n, size, sha)| {
                *n == asset.name && *size == asset.size && release::sum_for(sums, n).is_some_and(|s| s == *sha)
            });
        if !agrees {
            return Err(format!("ZyperOS {version}'s {name} and its pack don't agree. Nothing was written."));
        }
        Ok((list, asset))
    };
    let (folder_list, folder_pack) =
        list_of(&format!("ZyperOS-{id}-update.txt"), &format!("ZyperOS-v{version}-{id}-update.zpk"), progress)?;
    // A new system as well, on a card with slots, when the release has a
    // newer one than the handheld's
    let system_list = format!("ZyperOS-{id}-system.txt");
    let mut system = None;
    if h.slots && release.file(&system_list).is_some() {
        let (list, pack) = list_of(&system_list, &format!("ZyperOS-v{version}-{id}-system.zpk"), progress)?;
        if release::version_cmp(&list.version, &h.system) == Ordering::Greater {
            system = Some((list, pack));
        } else {
            let _ = std::fs::remove_file(new.join(&system_list));
        }
    }
    // A ZyperOS that needs a newer system than the handheld has, and none
    // comes with it: only a card reader's Update writes a system
    if system.is_none() && release::version_cmp(&folder_list.min_system, &h.system) == Ordering::Greater {
        return Err(format!(
            "ZyperOS {version} needs a newer system than {the} has ({}), and only an Update with the card in a card \
             reader writes one. Nothing was written.",
            h.system
        ));
    }
    // The system's closed files, fetched and checked first: a failure
    // costs no pack download
    let closed: Vec<(String, Vec<u8>)> = match &system {
        Some((list, _)) if !list.closed.is_empty() => {
            let cache = cache.ok_or("This computer has no folder for the installer's own files. Nothing was written.")?;
            let files = closed::fetch(
                &list.closed,
                &cache.join("brick-closed"),
                get,
                &mut |done, total| progress(Progress::Fetching { done, total }),
                cancelled,
            )?;
            closed::load_checked(&list.closed, &files)?
        }
        _ => Vec::new(),
    };
    // Room for the packs and closed files, and for the copy the handheld
    // makes of the folder as it installs it, with the update program's own
    // margin. A copy put there before goes, so its room counts as free
    let packs: Vec<Asset> = std::iter::once(folder_pack).chain(system.iter().map(|(_, p)| p.clone())).collect();
    let need = packs.iter().map(|a| a.size).sum::<u64>()
        + closed.iter().map(|(_, b)| b.len() as u64).sum::<u64>()
        + folder_list.files
        + MARGIN;
    if let Some(have) = free(root).map(|f| f + size_of(&new.with_file_name("drive"))) {
        if have < need {
            return Err(format!(
                "The handheld's card needs {} MB more free for this update. Make room on it, then try again. \
                 Nothing was written.",
                (need - have).div_ceil(1 << 20)
            ));
        }
    }
    // The packs, as one download for the bar
    let total: u64 = packs.iter().map(|a| a.size).sum();
    let mut before = 0;
    for pack in &packs {
        download(pack, new, &mut |p| match p {
            Progress::Downloading { done, .. } => progress(Progress::Downloading { done: before + done, total }),
            other => progress(other),
        })?;
        before += pack.size;
    }
    if !closed.is_empty() {
        // Checked as the update's folder is; each file new, so none is
        // written through a link of its name
        let dir = plain_dir(root, &[".userdata", id, "update", "drive.new", closed::FOLDER])?;
        for (name, bytes) in &closed {
            let mut f = std::fs::OpenOptions::new()
                .write(true)
                .create_new(true)
                .open(dir.join(name))
                .map_err(|e| format!("Copying {name}: {e}"))?;
            f.write_all(bytes).and_then(|_| f.sync_all()).map_err(|e| format!("Copying {name}: {e}"))?;
        }
    }
    if cancelled() {
        return Err("cancelled".into());
    }
    Ok(Staged { version: version.to_string(), system: system.is_some() })
}

#[cfg(test)]
mod tests {
    use super::*;
    use sha2::{Digest, Sha256};
    use std::collections::BTreeMap;

    /// A folder of its own for one test, removed after it
    struct Scratch(PathBuf);

    impl Scratch {
        fn new() -> Scratch {
            static N: std::sync::atomic::AtomicU32 = std::sync::atomic::AtomicU32::new(0);
            let n = N.fetch_add(1, std::sync::atomic::Ordering::Relaxed);
            let d = std::env::temp_dir().join(format!("zyperos-drive-{}-{n}", std::process::id()));
            let _ = std::fs::remove_dir_all(&d);
            std::fs::create_dir_all(&d).unwrap();
            Scratch(d)
        }

        fn path(&self) -> &Path {
            &self.0
        }
    }

    impl Drop for Scratch {
        fn drop(&mut self) {
            let _ = std::fs::remove_dir_all(&self.0);
        }
    }

    fn hex(b: &[u8]) -> String {
        Sha256::digest(b).iter().map(|x| format!("{x:02x}")).collect()
    }

    fn note(rest: &str) -> String {
        format!("# ZyperOS: this handheld\nzyperos-handheld 1\ndevice pixel2\nversion 1.1.1\nsystem 1.1.1\n{rest}")
    }

    #[test]
    fn reads_the_handhelds_note() {
        let h = parse(&note("slots yes\nchannel test\nupdates on\n")).unwrap();
        assert_eq!(
            h,
            Handheld { device: "pixel2".into(), version: "1.1.1".into(), system: "1.1.1".into(), slots: true,
                       test: true, off: None }
        );
        let off = parse(&note("slots no\nchannel stable\nupdates off no-key\n")).unwrap();
        assert!(!off.slots && !off.test && off.off.unwrap().contains("no key"));
        assert!(parse(&note("updates on\n").replace("pixel2", "gameboy")).is_none(), "a device it doesn't know");
        assert!(parse(&note("updates on\n").replace("device pixel2", "device ../x")).is_none());
        assert!(parse(&note("slots no\n")).is_none(), "no updates line: not a whole note");
        assert!(parse("zyperos-handheld 2\ndevice pixel2\nversion 1\nupdates on\n").is_none(), "another format");
        assert!(parse("").is_none());
    }

    /// The note as the launcher writes it (src/xfer_screen.c's
    /// up_handheld_write), where it writes it (src/xfer_screen.h), with
    /// every value it can write, is read as it means
    #[test]
    fn reads_the_note_the_launcher_writes() {
        let h = include_str!("../../../../src/xfer_screen.h");
        assert!(h.contains(&format!("#define UP_HANDHELD_FILE \"{NOTE}\"")), "xfer_screen.h's UP_HANDHELD_FILE");
        let c = include_str!("../../../../src/xfer_screen.c");
        let form = r#""zyperos-handheld 1\ndevice %s\nversion %s\nsystem %s\nslots %s\nchannel %s\nupdates %s%s%s\n""#;
        assert!(c.contains(form), "up_handheld_write's lines are not the ones read here");
        for code in ["no-program", "no-system", "no-key"] {
            assert!(c.contains(&format!("= \"{code}\"")), "{code}");
        }
        let fill = |slots: &str, channel: &str, updates: &str| {
            format!("# ZyperOS: this handheld, for ZyperOS Installer over Flash Drive\nzyperos-handheld 1\ndevice brick\n\
                     version 1.1.1-rc.3\nsystem -\nslots {slots}\nchannel {channel}\nupdates {updates}\n")
        };
        let h = parse(&fill("no", "test", "on")).unwrap();
        assert_eq!((h.device.as_str(), h.version.as_str(), h.system.as_str(), h.slots, h.test, h.off),
                   ("brick", "1.1.1-rc.3", "-", false, true, None));
        assert!(parse(&fill("yes", "stable", "on")).is_some_and(|h| h.slots && !h.test));
        for code in ["no-program", "no-system", "no-key"] {
            assert!(parse(&fill("yes", "stable", &format!("off {code}"))).unwrap().off.is_some(), "{code}");
        }
    }

    /// A release of `version` for the Pixel 2 (and its system when `sys`),
    /// its files in `dir` by name, and its SHA256SUMS
    struct Fake {
        release: Release,
        sums: String,
        files: BTreeMap<String, Vec<u8>>,
    }

    fn fake(version: &str, min_system: &str, sys: Option<(&str, &[ClosedFile])>) -> Fake {
        let mut files = BTreeMap::new();
        let mut lists = vec![];
        let pack = format!("ZyperOS-v{version}-pixel2-update.zpk");
        let bytes = format!("the folder's pack {version}").into_bytes();
        lists.push((
            "ZyperOS-pixel2-update.txt".to_string(),
            format!(
                "zyperos-update 1\ndevice pixel2\nversion {version}\nmin-system {min_system}\npack {pack} {} {}\n\
                 file {} 4000 0 10 r zyperos.elf\nend 1\nsign k s\n",
                bytes.len(),
                hex(&bytes),
                hex(b"x")
            ),
        ));
        files.insert(pack, bytes);
        if let Some((sv, closed)) = sys {
            let pack = format!("ZyperOS-v{version}-pixel2-system.zpk");
            let bytes = format!("the system's pack {sv}").into_bytes();
            let lines: String =
                closed.iter().map(|c| format!("closed {} {} {} {}\n", c.sha256, c.size, c.name, c.url)).collect();
            lists.push((
                "ZyperOS-pixel2-system.txt".to_string(),
                format!(
                    "zyperos-update 2\nkind system\ndevice pixel2\nversion {sv}\npack {pack} {} {}\n{lines}end 0\nsign k s\n",
                    bytes.len(),
                    hex(&bytes)
                ),
            ));
            files.insert(pack, bytes);
        }
        for (n, t) in lists {
            files.insert(n, t.into_bytes());
        }
        let sums: String = files.iter().map(|(n, b)| format!("{}  {n}\n", hex(b))).collect();
        let names: Vec<(&str, u64)> = files.iter().map(|(n, b)| (n.as_str(), b.len() as u64)).collect();
        let mut with_sums = names.clone();
        with_sums.push(("SHA256SUMS", sums.len() as u64));
        Fake { release: release::made_up(&format!("v{version}"), &with_sums, false), sums, files }
    }

    fn handheld(slots: bool) -> Handheld {
        Handheld { device: "pixel2".into(), version: "1.1.1".into(), system: "1.1.1".into(), slots, test: false,
                   off: None }
    }

    /// Every file under `root`, by its path with / between its parts on
    /// every system (Windows' paths have \\), with its bytes
    fn tree(root: &Path) -> BTreeMap<String, Vec<u8>> {
        let mut out = BTreeMap::new();
        fn walk(dir: &Path, root: &Path, out: &mut BTreeMap<String, Vec<u8>>) {
            for e in std::fs::read_dir(dir).unwrap().flatten() {
                let p = e.path();
                if p.is_dir() {
                    walk(&p, root, out);
                } else {
                    let parts: Vec<String> =
                        p.strip_prefix(root).unwrap().iter().map(|c| c.to_string_lossy().into_owned()).collect();
                    out.insert(parts.join("/"), std::fs::read(&p).unwrap());
                }
            }
        }
        walk(root, root, &mut out);
        out
    }

    /// A Flash Drive's card: some games and the handheld's own data
    fn card() -> Scratch {
        let t = Scratch::new();
        std::fs::create_dir_all(t.path().join("Roms/NES")).unwrap();
        std::fs::write(t.path().join("Roms/NES/Mario.nes"), b"game").unwrap();
        std::fs::create_dir_all(t.path().join(".userdata/pixel2/update")).unwrap();
        std::fs::write(t.path().join(".userdata/pixel2/update/status"), b"state idle\n").unwrap();
        t
    }

    fn run(
        root: &Path,
        h: &Handheld,
        f: &Fake,
        fail_on: Option<&str>,
        get: &dyn Fn(&str) -> Result<Vec<u8>, String>,
        free: u64,
        cache: &Path,
    ) -> Result<Staged, String> {
        stage(
            root,
            h,
            &f.release,
            &f.sums,
            &mut |a, dir, _p| {
                if fail_on == Some(a.name.as_str()) {
                    // A cut download: part of it written, then gone
                    std::fs::write(dir.join(&a.name), b"part").unwrap();
                    let _ = std::fs::remove_file(dir.join(&a.name));
                    return Err("The download ended early.".into());
                }
                let path = dir.join(&a.name);
                std::fs::write(&path, &f.files[&a.name]).unwrap();
                Ok(path)
            },
            get,
            Some(cache),
            &|_| Some(free),
            &mut |_| {},
            &|| false,
        )
    }

    const ROOM: u64 = 1 << 40;
    fn no_get(_: &str) -> Result<Vec<u8>, String> {
        Err("no network in the tests".into())
    }

    /// The folder's update: its list and pack in drive/, and nothing else of
    /// the card changed
    #[test]
    fn puts_only_the_update_folder_on_the_card() {
        let t = card();
        let cache = Scratch::new();
        let before = tree(t.path());
        let f = fake("1.2.0", "1.1.0", None);
        let got = run(t.path(), &handheld(false), &f, None, &no_get, ROOM, cache.path()).unwrap();
        assert_eq!(got, Staged { version: "1.2.0".into(), system: false });
        let mut after = tree(t.path());
        let drive = ".userdata/pixel2/update/drive/";
        let staged: Vec<String> = after.keys().filter(|k| k.starts_with(drive)).cloned().collect();
        assert_eq!(staged, [format!("{drive}ZyperOS-pixel2-update.txt"), format!("{drive}ZyperOS-v1.2.0-pixel2-update.zpk")]);
        for k in &staged {
            assert_eq!(after[k], f.files[k.trim_start_matches(drive)], "{k} as the release has it");
            after.remove(k);
        }
        assert_eq!(after, before, "nothing else of the card changed");
    }

    /// A copy cut short leaves no drive/ and no drive.new/; one put there
    /// before stays as it was
    #[test]
    fn a_cut_copy_is_never_taken_for_a_whole_one() {
        let t = card();
        let cache = Scratch::new();
        let f = fake("1.2.0", "1.1.0", None);
        let before = tree(t.path());
        let e = run(t.path(), &handheld(false), &f, Some("ZyperOS-v1.2.0-pixel2-update.zpk"), &no_get, ROOM, cache.path());
        assert!(e.is_err());
        assert_eq!(tree(t.path()), before, "nothing of the cut copy is left");
        // An update put there before, then a newer one cut short
        run(t.path(), &handheld(false), &f, None, &no_get, ROOM, cache.path()).unwrap();
        let kept = tree(t.path());
        let g = fake("1.3.0", "1.1.0", None);
        assert!(run(t.path(), &handheld(false), &g, Some("ZyperOS-v1.3.0-pixel2-update.zpk"), &no_get, ROOM, cache.path())
            .is_err());
        assert_eq!(tree(t.path()), kept, "the copy before stays whole");
        assert!(!t.path().join(".userdata/pixel2/update/drive.new").exists());
    }

    /// Up to date, updates off, too little room, a newer system needed with
    /// no slots, a list and pack that don't agree: nothing written
    #[test]
    fn writes_nothing_it_should_not() {
        let cache = Scratch::new();
        let check = |h: &Handheld, f: &Fake, free: u64, says: &str| {
            let t = card();
            let before = tree(t.path());
            let e = run(t.path(), h, f, None, &no_get, free, cache.path()).unwrap_err();
            assert!(e.contains(says), "{e}");
            assert_eq!(tree(t.path()), before, "{says}");
        };
        check(&handheld(false), &fake("1.1.1", "1.1.0", None), ROOM, "There is no update to copy");
        check(&handheld(false), &fake("1.1.0", "1.1.0", None), ROOM, "There is no update to copy");
        let off = Handheld { off: Some(off_words("no-key").into()), ..handheld(false) };
        check(&off, &fake("1.2.0", "1.1.0", None), ROOM, "no key");
        check(&handheld(false), &fake("1.2.0", "1.1.0", None), 16 << 20, "MB more free");
        check(&handheld(false), &fake("1.2.0", "1.2.0", None), ROOM, "needs a newer system");
        let mut bad = fake("1.2.0", "1.1.0", None);
        bad.sums = bad.sums.replace(&hex(&bad.files["ZyperOS-v1.2.0-pixel2-update.zpk"]), &hex(b"other"));
        check(&handheld(false), &bad, ROOM, "don't agree");
    }

    /// A card with slots: a newer system goes too, and its closed files
    /// come from where its list says, checked, into drive/closed/
    #[test]
    fn a_system_comes_with_its_closed_files() {
        let t = card();
        let cache = Scratch::new();
        let fw = b"firmware bytes".to_vec();
        let c = ClosedFile { name: "fw_xr829.bin".into(), size: fw.len() as u64, sha256: hex(&fw),
                             url: "https://example.com/fw_xr829.bin".into() };
        let f = fake("1.2.0", "1.2.0", Some(("1.2.0", std::slice::from_ref(&c))));
        let get = |url: &str| if url == c.url { Ok(fw.clone()) } else { Err("not found".into()) };
        let got = run(t.path(), &handheld(true), &f, None, &get, ROOM, cache.path()).unwrap();
        assert_eq!(got, Staged { version: "1.2.0".into(), system: true });
        let drive = t.path().join(".userdata/pixel2/update/drive");
        assert_eq!(std::fs::read(drive.join("closed/fw_xr829.bin")).unwrap(), fw);
        assert!(drive.join("ZyperOS-v1.2.0-pixel2-system.zpk").is_file() && drive.join("ZyperOS-pixel2-system.txt").is_file());
        // One that isn't what the list names: nothing written
        let t = card();
        let before = tree(t.path());
        let cache = Scratch::new();
        let wrong = |_: &str| Ok(b"other bytes".to_vec());
        assert!(run(t.path(), &handheld(true), &f, None, &wrong, ROOM, cache.path()).unwrap_err().contains("checksum"));
        assert_eq!(tree(t.path()), before);
        // The same system the handheld has: only the folder's files
        let t = card();
        let same = fake("1.2.0", "1.1.0", Some(("1.1.1", &[])));
        let got = run(t.path(), &handheld(true), &same, None, &no_get, ROOM, cache.path()).unwrap();
        assert!(!got.system);
        assert!(!t.path().join(".userdata/pixel2/update/drive/ZyperOS-pixel2-system.txt").exists());
    }

    /// A card whose folder on the way to drive/ is a link to a folder of the
    /// computer's own, with folders there named as the card's would be:
    /// the job is refused, and nothing there is removed or written
    #[cfg(unix)]
    #[test]
    fn a_link_on_the_card_is_never_followed() {
        let f = fake("1.2.0", "1.1.0", None);
        for at in [
            ".userdata",
            ".userdata/pixel2",
            ".userdata/pixel2/update",
            ".userdata/pixel2/update/drive.new",
            ".userdata/pixel2/update/drive",
        ] {
            let t = Scratch::new();
            let home = Scratch::new();
            let cache = Scratch::new();
            for d in ["drive", "drive.new", "update/drive", "update/drive.new", "pixel2/update/drive",
                      "pixel2/update/drive.new"] {
                std::fs::create_dir_all(home.path().join(d)).unwrap();
                std::fs::write(home.path().join(d).join("mine.txt"), b"the computer's own").unwrap();
            }
            let link = t.path().join(at);
            std::fs::create_dir_all(link.parent().unwrap()).unwrap();
            std::os::unix::fs::symlink(home.path(), &link).unwrap();
            let before = tree(home.path());
            let e = run(t.path(), &handheld(false), &f, None, &no_get, ROOM, cache.path()).unwrap_err();
            assert!(e.contains("a link or a file") && e.contains("Nothing was written"), "{at}: {e}");
            assert_eq!(tree(home.path()), before, "{at}: nothing of the computer's own touched");
            assert!(std::fs::symlink_metadata(&link).unwrap().file_type().is_symlink(), "{at}: the link stays");
        }
    }

    /// A file where a folder of the update goes is refused too, and stays
    #[test]
    fn a_file_where_a_folder_goes_is_refused() {
        let f = fake("1.2.0", "1.1.0", None);
        for at in [".userdata/pixel2/update", ".userdata/pixel2/update/drive.new", ".userdata/pixel2/update/drive"] {
            let t = Scratch::new();
            let cache = Scratch::new();
            let file = t.path().join(at);
            std::fs::create_dir_all(file.parent().unwrap()).unwrap();
            std::fs::write(&file, b"a file").unwrap();
            let before = tree(t.path());
            let e = run(t.path(), &handheld(false), &f, None, &no_get, ROOM, cache.path()).unwrap_err();
            assert!(e.contains("a link or a file"), "{at}: {e}");
            assert_eq!(tree(t.path()), before, "{at}: nothing written");
        }
    }

    /// Only a volume's own root is taken for the Flash Drive: never a folder
    /// in another volume, a link to a volume, or the computer's own root
    #[test]
    fn only_a_volumes_own_root_is_a_flash_drive() {
        let t = Scratch::new();
        assert!(volume(t.path()).unwrap_err().contains("not the Flash Drive's own volume"));
        assert!(volume(&t.path().join("none")).is_err());
        #[cfg(unix)]
        {
            assert!(volume(Path::new("/")).is_err(), "the computer's own root");
            assert!(volume(Path::new("/dev")).is_ok(), "a mount point");
            let link = t.path().join("volume");
            std::os::unix::fs::symlink("/dev", &link).unwrap();
            assert!(volume(&link).is_err(), "a link to a mount point");
        }
        #[cfg(windows)]
        assert!(volume(Path::new("C:\\")).is_ok(), "a drive's root");
    }

    /// The note is the card's own file, never a file a link points to
    #[cfg(unix)]
    #[test]
    fn a_linked_note_is_not_read() {
        let t = Scratch::new();
        let home = Scratch::new();
        std::fs::write(home.path().join("note"), note("updates on\n")).unwrap();
        std::os::unix::fs::symlink(home.path().join("note"), t.path().join(NOTE)).unwrap();
        assert!(read(t.path()).is_none());
        std::fs::remove_file(t.path().join(NOTE)).unwrap();
        std::fs::copy(home.path().join("note"), t.path().join(NOTE)).unwrap();
        assert!(read(t.path()).is_some());
    }
}
