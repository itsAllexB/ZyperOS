// A file at the top of a card's boot partition, read where it is: on the
// opened card itself, in place, with nothing mounted and nothing written, or
// on its boot partition where this computer mounted it. What an update keeps
// of the card's own boot file (its panel, panels.rs; the R36S's board lines,
// r36s.rs) is read this way, as the update then writes the boot partition
// from the image. Each read is held to a few KB: a card's own folder entry
// can say any size.

use std::io::{Read, Seek, SeekFrom, Write};
use std::path::Path;

/// The most a boot file is read of: each is a few KB. A card's own file
/// claiming more (a damaged or made-up card) is read as no file at all
pub const MAX_TXT: u64 = 64 * 1024;

/// The most of a card's boot partition the in-place read goes through
/// (on_device): its boot sector, its FAT's first sectors, its root folder
/// and one file need far less; a damaged card whose chains loop stops here
const MAX_READ: u64 = 16 << 20;

/// A card's boot partition, read in place on the opened card: a window of
/// `len` bytes from `start`, read in whole blocks, as a raw disk takes only
/// reads of whole sectors, and never written. Stops after MAX_READ bytes
struct Window<'a, T: Read + Seek> {
    card: &'a mut T,
    start: u64,
    len: u64,
    pos: u64,
    block: Option<(u64, Vec<u8>)>,
    read: u64,
}

/// A block of the window: a whole number of 512- and 4096-byte sectors
const BLOCK: u64 = 4096;

impl<T: Read + Seek> Read for Window<'_, T> {
    fn read(&mut self, buf: &mut [u8]) -> std::io::Result<usize> {
        if self.pos >= self.len || buf.is_empty() {
            return Ok(0);
        }
        let n = self.pos / BLOCK;
        if self.block.as_ref().is_none_or(|(at, _)| *at != n) {
            self.read += BLOCK;
            if self.read > MAX_READ {
                return Err(std::io::Error::other("the card's boot partition reads on and on"));
            }
            let size = BLOCK.min(self.len - n * BLOCK) as usize;
            let mut data = vec![0u8; BLOCK as usize];
            self.card.seek(SeekFrom::Start(self.start + n * BLOCK))?;
            self.card.read_exact(&mut data)?;
            data.truncate(size);
            self.block = Some((n, data));
        }
        let (_, data) = self.block.as_ref().expect("read just now");
        let at = (self.pos - n * BLOCK) as usize;
        let take = buf.len().min(data.len().saturating_sub(at));
        buf[..take].copy_from_slice(&data[at..at + take]);
        self.pos += take as u64;
        Ok(take)
    }
}

impl<T: Read + Seek> Seek for Window<'_, T> {
    fn seek(&mut self, to: SeekFrom) -> std::io::Result<u64> {
        let pos = match to {
            SeekFrom::Start(p) => Some(p),
            SeekFrom::End(d) => self.len.checked_add_signed(d),
            SeekFrom::Current(d) => self.pos.checked_add_signed(d),
        };
        self.pos = pos.ok_or_else(|| std::io::Error::other("seek before the partition"))?;
        Ok(self.pos)
    }
}

impl<T: Read + Seek> Write for Window<'_, T> {
    fn write(&mut self, _: &[u8]) -> std::io::Result<usize> {
        Err(std::io::Error::other("the card is only read here"))
    }
    fn flush(&mut self) -> std::io::Result<()> {
        Ok(())
    }
}

/// The file `name` at the top of the boot partition (the card's own
/// partition table's first) of an opened card, read in place in whole
/// blocks, nothing mounted and nothing written. None for no file, a file
/// over MAX_TXT, and a boot partition that doesn't read as a FAT; an error
/// only when the card itself can't be read
pub fn on_device<T: Read + Seek>(card: &mut T, name: &str) -> Result<Option<String>, String> {
    let read = |e: std::io::Error| format!("Reading the card's {name}: {e}");
    card.seek(SeekFrom::Start(0)).map_err(read)?;
    let (start, len) = crate::closed::span(card, 0, "boot")
        .map_err(|_| format!("Reading the card's {name}: the card has no partition table"))?;
    let mut window = Window { card, start, len, pos: 0, block: None, read: 0 };
    let Ok(fs) = fatfs::FileSystem::new(&mut window, fatfs::FsOptions::new()) else { return Ok(None) };
    let root = fs.root_dir();
    let Some(entry) = root.iter().take(4096).filter_map(Result::ok).find(|e| e.is_file() && e.file_name().eq_ignore_ascii_case(name))
    else {
        return Ok(None);
    };
    if entry.len() > MAX_TXT {
        return Ok(None);
    }
    let mut text = String::new();
    if entry.to_file().take(MAX_TXT).read_to_string(&mut text).is_err() {
        return Ok(None);
    }
    Ok(Some(text))
}

/// The file `name` at the top of a boot partition mounted at `root`, None
/// when it isn't there, can't be read, or is over MAX_TXT
pub fn on_volume(root: &Path, name: &str) -> Option<String> {
    let file = std::fs::File::open(root.join(name)).ok()?;
    if file.metadata().ok()?.len() > MAX_TXT {
        return None;
    }
    let mut text = String::new();
    file.take(MAX_TXT).read_to_string(&mut text).ok()?;
    Some(text)
}
