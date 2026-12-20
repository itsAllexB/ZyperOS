// The screen panel, picked on the page, of a handheld whose units come with
// one of a few panels that nothing on the unit tells apart: the BatleXP
// G350's two and the Anbernic RG35XX SP's two. Its card drives the first
// one, its default, with nothing set, and the line zy_panel=VALUE in a file
// at the top of its boot partition (each handheld's own: g350-boot.txt,
// rg35xxsp-boot.txt) picks another (plastron's board/<board>/boot-prelude.cmd
// reads it). The page lists each handheld's panels from its row here, and
// the installer writes the line into the image's boot partition on its way
// to the card, in memory, as the R36S's board goes (r36s.rs): the player
// never edits the file. The writer then reads the whole card back and
// compares it, the line included.
//
// An update writes the boot partition too, from the image: the page starts
// an update on the panel the card's own file picks (on_card), so a card set
// to another panel keeps it.

use serde::Serialize;
use std::io::{Cursor, Read, Seek, SeekFrom, Write};
use std::path::Path;

/// The line's key, as each boot-prelude.cmd reads it
pub const KEY: &str = "zy_panel";

/// One panel a handheld's units come with
#[derive(Serialize, Clone, Copy, Debug, PartialEq)]
pub struct Panel {
    /// The page's value for it: unique across every handheld, as the write
    /// is told it alone (find)
    pub id: &'static str,
    /// What the page shows
    pub name: &'static str,
    /// Under its name: what the handheld's docs say tells it
    pub what: &'static str,
    /// The zy_panel= value it gets, or None for the card's own default,
    /// with nothing written (the first row)
    pub panel: Option<&'static str>,
    /// The file on the image's boot partition that drives it, which an
    /// image must have for its line (an image from before it has none)
    #[serde(skip)]
    pub file: &'static str,
}

/// A handheld's panels and the file its line goes in
#[derive(Debug)]
pub struct Panels {
    /// The file at the boot partition's top its boot script imports
    pub boot_txt: &'static str,
    /// Its panels, the card's own default first
    pub rows: &'static [Panel],
}

/// The BatleXP G350's (plastron's board/g350: boot-prelude.cmd,
/// overlays/README, g350-boot.txt; docs/devices/g350.md): Panel 0, the
/// ST7703 of its stock rk3326-batlexp-linux.dtb, which the card drives with
/// nothing set, and Panel 1, the NV3051D of its stock
/// rk3326-batlexp-linux1.dtb, overlays/panel-1.dtbo, for a unit whose screen
/// stays black on Panel 0
pub static G350: Panels = Panels {
    boot_txt: "g350-boot.txt",
    rows: &[
        Panel { id: "g350-panel0", name: "Panel 0 · ST7703", what: "The card's own default.", panel: None, file: "" },
        Panel {
            id: "g350-panel1",
            name: "Panel 1 · NV3051D",
            what: "If the screen stays black with Panel 0, install again with this one.",
            panel: Some("1"),
            file: "overlays/panel-1.dtbo",
        },
    ],
};

/// The Anbernic RG35XX SP's (plastron's board/rg35xxsp: boot-prelude.cmd,
/// dts/README, rg35xxsp-boot.txt; docs/devices/rg35xxsp.md): the plus panel,
/// the one most units have, which the card drives with nothing set, and the
/// v2 panel, its own device tree in each slot (a/rg35xxsp-v2panel.dtb), for
/// a unit whose screen stays black on the plus panel
pub static RG35XXSP: Panels = Panels {
    boot_txt: "rg35xxsp-boot.txt",
    rows: &[
        Panel { id: "rg35xxsp-plus", name: "Plus panel", what: "The card's own default, the panel most units have.", panel: None, file: "" },
        Panel {
            id: "rg35xxsp-v2",
            name: "V2 panel",
            what: "If the screen stays black with the plus panel, install again with this one.",
            panel: Some("v2"),
            file: "a/rg35xxsp-v2panel.dtb",
        },
    ],
};

/// A panel by the page's value for it, with its handheld's panels
pub fn find(id: &str) -> Option<(&'static Panels, &'static Panel)> {
    crate::cards::Device::all()
        .filter_map(|d| d.spec().panels)
        .find_map(|p| p.rows.iter().find(|r| r.id == id).map(|r| (p, r)))
}

/// Whether a write puts a line in the boot file for `id`: a panel that is
/// not the card's own default
pub fn writes(id: &str) -> bool {
    find(id).is_some_and(|(_, p)| p.panel.is_some())
}

/// The row of `panels` a boot file's text picks: its last zy_panel= line not
/// commented out, as U-Boot's env import reads it; None for no line, and
/// for a value no row has (the card's own default then drives it)
pub fn picked<'a>(panels: &'a Panels, text: &str) -> Option<&'a Panel> {
    let value = crate::r36s::value_in(text, KEY)?;
    panels.rows.iter().find(|r| r.panel == Some(value))
}

/// The row a card's boot partition, mounted at `root`, picks for handheld
/// `d`, by its id: what the page starts an update on. None for a handheld
/// whose panel isn't picked, a file with no line, and a file not there
pub fn on_card(root: &Path, d: crate::cards::Device) -> Option<String> {
    let panels = d.spec().panels?;
    let text = crate::cardfile::on_volume(root, panels.boot_txt)?;
    picked(panels, &text).map(|r| r.id.to_string())
}

/// The row of `panels` the boot file on an opened card picks, read in place
/// (cardfile.rs): what an update keeps. None for no line, no file, a file
/// over cardfile::MAX_TXT, and a boot partition that doesn't read as a FAT
/// (the update writes a new one); an error only when the card itself can't
/// be read
pub fn on_device<T: Read + Seek>(card: &mut T, panels: &'static Panels) -> Result<Option<&'static Panel>, String> {
    Ok(crate::cardfile::on_device(card, panels.boot_txt)?.and_then(|text| picked(panels, &text)))
}

fn fat(e: impl std::fmt::Display) -> String {
    format!("Reading the image's boot partition: {e}")
}

/// The boot file `name` from a boot partition's FAT (its whole bytes;
/// fatfs opens only what it may write, so a copy), or None without it
fn read_txt(boot: &[u8], name: &str) -> Result<Option<String>, String> {
    let mut disk = Cursor::new(boot.to_vec());
    let fs = fatfs::FileSystem::new(&mut disk, fatfs::FsOptions::new()).map_err(fat)?;
    let Ok(file) = fs.root_dir().open_file(name) else { return Ok(None) };
    let mut text = String::new();
    file.take(crate::cardfile::MAX_TXT + 1).read_to_string(&mut text).map_err(fat)?;
    if text.len() as u64 > crate::cardfile::MAX_TXT {
        return Err(format!("{name} in the image's boot partition is too big"));
    }
    Ok(Some(text))
}

/// A boot partition's FAT (its whole bytes) with its handheld's boot file
/// picking panel `id` (one that writes), its own zy_panel= lines taken out
/// and the new one put after the commented-out example (#zy_panel=), where
/// its help says to set it, everything else as it was; then read back from
/// the FAT written. Refused, with nothing written, when the image has no
/// file for the panel (one from before it), no boot file, or the file
/// doesn't read back as written.
pub fn into_boot(boot: Vec<u8>, id: &str) -> Result<Vec<u8>, String> {
    let (panels, row) = find(id).ok_or_else(|| format!("There is no panel {id}. Nothing was written."))?;
    let value = row.panel.ok_or_else(|| format!("There is no panel {id}. Nothing was written."))?;
    let name = panels.boot_txt;
    let text = read_txt(&boot, name)?
        .ok_or_else(|| format!("This image's boot partition has no {name}. Nothing was written."))?;
    let want = crate::r36s::with_line(&text, &[KEY], KEY, Some(value));
    let mut disk = Cursor::new(boot);
    {
        let fs = fatfs::FileSystem::new(&mut disk, fatfs::FsOptions::new()).map_err(fat)?;
        {
            let root = fs.root_dir();
            root.open_file(row.file)
                .map_err(|_| format!("This image has no {} for this panel. Choose a newer image. Nothing was written.", row.file))?;
            let put = |e: std::io::Error| format!("Putting the panel in {name}: {e}");
            let mut file = root.open_file(name).map_err(put)?;
            file.seek(SeekFrom::Start(0)).map_err(put)?;
            file.truncate().map_err(put)?;
            file.write_all(want.as_bytes()).map_err(put)?;
            file.flush().map_err(put)?;
        }
        fs.unmount().map_err(|e| format!("Finishing the boot partition: {e}"))?;
    }
    let boot = disk.into_inner();
    // Read back from the FAT just written, before it goes on the card
    let back = read_txt(&boot, name)?.unwrap_or_default();
    if back != want || picked(panels, &back) != Some(row) {
        return Err(format!("{name} didn't read back as written. Nothing was written."));
    }
    Ok(boot)
}

#[cfg(test)]
pub(crate) mod tests {
    use super::*;
    use crate::cards::{dev, Device};

    /// Each card's own boot file, as plastron's build puts it on the boot
    /// partition
    const G350_TXT: &str = include_str!("../../../../plastron/buildroot/board/g350/g350-boot.txt");
    const SP_TXT: &str = include_str!("../../../../plastron/buildroot/board/rg35xxsp/rg35xxsp-boot.txt");

    fn board(id: &str) -> std::path::PathBuf {
        Path::new(env!("CARGO_MANIFEST_DIR")).join("../../plastron/buildroot/board").join(id)
    }

    /// The handhelds whose panel is picked, each with its own file
    #[test]
    fn the_g350_and_the_sp_pick_their_panel() {
        let with: Vec<Device> = Device::all().filter(|d| d.spec().panels.is_some()).collect();
        assert_eq!(with, vec![dev("g350"), dev("rg35xxsp")]);
        assert_eq!(dev("g350").spec().panels.unwrap().boot_txt, "g350-boot.txt");
        assert_eq!(dev("rg35xxsp").spec().panels.unwrap().boot_txt, "rg35xxsp-boot.txt");
        for d in &with {
            // Never a handheld whose boards are picked, nor one another's
            // image carries: its card is that one's
            assert!(d.spec().boards.is_empty() && !d.carried(), "{d:?}");
        }
    }

    /// Each row is a value its boot script takes, with the file that value
    /// loads on the card as built; the default first, writing nothing, as
    /// the card drives with no line. Every id is unique, the R36S's boards'
    /// included, as the write is told the id alone
    #[test]
    fn each_panel_is_one_its_card_has() {
        let mut ids: std::collections::HashSet<&str> = crate::r36s::BOARDS.iter().map(|b| b.id).collect();
        for (d, p) in Device::all().filter_map(|d| d.spec().panels.map(|p| (d, p))) {
            let dir = board(d.id());
            let prelude = std::fs::read_to_string(dir.join("boot-prelude.cmd")).unwrap();
            let genimage = std::fs::read_to_string(dir.join("genimage.cfg")).unwrap();
            assert!(prelude.contains(&format!("/{}", p.boot_txt)), "{d:?}'s boot script reads {}", p.boot_txt);
            assert!(genimage.contains(p.boot_txt), "{d:?}'s card has {}", p.boot_txt);
            assert!(p.rows.len() >= 2, "{d:?}");
            assert_eq!(p.rows[0].panel, None, "{d:?}: the default first");
            assert_eq!(p.rows[0].file, "");
            for r in &p.rows[1..] {
                assert!(ids.insert(r.id), "{} twice", r.id);
                let v = r.panel.unwrap();
                assert!(genimage.contains(&format!("file {} ", r.file)), "{}: {} on the card", r.id, r.file);
                // The value loads that file: the G350's overlays/panel-N.dtbo,
                // the SP's own tree for v2
                let loads = match d.id() {
                    "g350" => r.file == format!("overlays/panel-{v}.dtbo") && prelude.contains("overlays/panel-${zy_panel}.dtbo"),
                    _ => prelude.contains(&format!("\"${{zy_panel}}\" = \"{v}\"")) && prelude.contains(r.file.trim_start_matches("a/")),
                };
                assert!(loads, "{}: zy_panel={v} loads {}", r.id, r.file);
            }
            assert!(ids.insert(p.rows[0].id), "{} twice", p.rows[0].id);
        }
        // The defaults are the boot scripts' own
        let g350 = std::fs::read_to_string(board("g350").join("boot-prelude.cmd")).unwrap();
        assert!(g350.contains("setenv zy_panel_default 0") && G350.rows[0].name.starts_with("Panel 0 "));
        let sp = std::fs::read_to_string(board("rg35xxsp").join("boot-prelude.cmd")).unwrap();
        assert!(sp.contains("setenv zy_panel_default plus") && RG35XXSP.rows[0].name.starts_with("Plus "));
    }

    /// The line goes right under the example the file's help points at,
    /// nothing else changes, and picking again replaces it
    #[test]
    fn writes_the_line_where_the_help_says() {
        for (panels, text, example) in [(&G350, G350_TXT, "#zy_panel=1"), (&RG35XXSP, SP_TXT, "#zy_panel=plus")] {
            assert_eq!(picked(panels, text), None, "the card as built picks none");
            let row = &panels.rows[1];
            let v = row.panel.unwrap();
            let out = crate::r36s::with_line(text, &[KEY], KEY, Some(v));
            assert_eq!(picked(panels, &out), Some(row));
            let lines: Vec<&str> = out.lines().collect();
            let at = lines.iter().position(|l| *l == example).unwrap();
            assert_eq!(lines[at + 1], format!("zy_panel={v}"));
            let mut without = lines.clone();
            without.remove(at + 1);
            assert_eq!(without, text.lines().collect::<Vec<_>>());
            let again = crate::r36s::with_line(&out, &[KEY], KEY, Some(v));
            assert_eq!(again, out, "never two");
        }
    }

    /// A boot partition as the card's, made here: a FAT with the boot file
    /// and the panel's file
    fn boot(name: &str, text: &str, files: &[&str]) -> Vec<u8> {
        let mut disk = Cursor::new(vec![0u8; 4 << 20]);
        fatfs::format_volume(&mut disk, fatfs::FormatVolumeOptions::new()).unwrap();
        {
            let fs = fatfs::FileSystem::new(&mut disk, fatfs::FsOptions::new()).unwrap();
            let root = fs.root_dir();
            root.create_file(name).unwrap().write_all(text.as_bytes()).unwrap();
            for f in files {
                if let Some((dir, _)) = f.split_once('/') {
                    let _ = root.create_dir(dir);
                }
                root.create_file(f).unwrap().write_all(b"a tree").unwrap();
            }
        }
        disk.into_inner()
    }

    #[test]
    fn puts_the_panel_in_the_image_and_reads_it_back() {
        for (panels, text) in [(&G350, G350_TXT), (&RG35XXSP, SP_TXT)] {
            let row = &panels.rows[1];
            let out = into_boot(boot(panels.boot_txt, text, &[row.file]), row.id).unwrap();
            let back = read_txt(&out, panels.boot_txt).unwrap().unwrap();
            assert_eq!(picked(panels, &back), Some(row));
            assert_eq!(back, crate::r36s::with_line(text, &[KEY], KEY, row.panel));
            // An image from before the panel's file, and one with no boot
            // file: refused, nothing written
            let e = into_boot(boot(panels.boot_txt, text, &[]), row.id).unwrap_err();
            assert!(e.contains(row.file) && e.contains("Nothing was written"), "{e}");
            let e = into_boot(boot("other.txt", text, &[row.file]), row.id).unwrap_err();
            assert!(e.contains(panels.boot_txt), "{e}");
            // The default writes nothing: no write is asked for it
            assert!(!writes(panels.rows[0].id) && writes(row.id));
            assert!(into_boot(boot(panels.boot_txt, text, &[]), panels.rows[0].id).is_err());
        }
        assert!(!writes("v21") && find("v21").is_none(), "an R36S board is none of these");
    }

    /// An update starts on the panel the card's own file picks, read from
    /// its mounted boot partition
    #[test]
    fn reads_the_cards_own_panel() {
        let dir = std::env::temp_dir().join(format!("zyperos-panels-{}", std::process::id()));
        std::fs::create_dir_all(&dir).unwrap();
        assert_eq!(on_card(&dir, dev("g350")), None, "no file");
        std::fs::write(dir.join("g350-boot.txt"), G350_TXT).unwrap();
        assert_eq!(on_card(&dir, dev("g350")), None, "the card as built");
        // As the old instructions had a player edit it: the # taken off
        std::fs::write(dir.join("g350-boot.txt"), G350_TXT.replace("#zy_panel=1", "zy_panel=1")).unwrap();
        assert_eq!(on_card(&dir, dev("g350")).as_deref(), Some("g350-panel1"));
        assert_eq!(on_card(&dir, dev("r36s")), None, "the R36S's board is picked otherwise");
        std::fs::write(dir.join("rg35xxsp-boot.txt"), SP_TXT.replace("#zy_panel=plus", "zy_panel=v2")).unwrap();
        assert_eq!(on_card(&dir, dev("rg35xxsp")).as_deref(), Some("rg35xxsp-v2"));
        // The default by its name, and a name the card doesn't know, are the
        // card's own panel
        std::fs::write(dir.join("rg35xxsp-boot.txt"), "zy_panel=plus\n").unwrap();
        assert_eq!(on_card(&dir, dev("rg35xxsp")), None);
        std::fs::write(dir.join("rg35xxsp-boot.txt"), "zy_panel=v3\n").unwrap();
        assert_eq!(on_card(&dir, dev("rg35xxsp")), None);
        let _ = std::fs::remove_dir_all(&dir);
    }

    /// A card with one MBR partition, its boot partition, at 1 MiB, as a
    /// file standing in for the opened device: nothing of it is mounted
    pub(crate) fn card_with(boot: &[u8]) -> Vec<u8> {
        let mut card = vec![0u8; (1 << 20) + boot.len() + (1 << 20)];
        let e = 446;
        card[e + 4] = 0x0C;
        card[e + 8..e + 12].copy_from_slice(&2048u32.to_le_bytes());
        card[e + 12..e + 16].copy_from_slice(&((boot.len() / 512) as u32).to_le_bytes());
        card[510] = 0x55;
        card[511] = 0xAA;
        card[1 << 20..(1 << 20) + boot.len()].copy_from_slice(boot);
        card
    }

    /// A raw disk: it takes only reads of whole sectors at a sector's start,
    /// as /dev/rdiskN and \\.\PhysicalDriveN do
    pub(crate) struct Raw(pub(crate) Cursor<Vec<u8>>);

    impl Read for Raw {
        fn read(&mut self, buf: &mut [u8]) -> std::io::Result<usize> {
            if !self.0.position().is_multiple_of(512) || !buf.len().is_multiple_of(512) {
                return Err(std::io::Error::other(format!("{} bytes at {}", buf.len(), self.0.position())));
            }
            self.0.read(buf)
        }
    }

    impl Seek for Raw {
        fn seek(&mut self, to: SeekFrom) -> std::io::Result<u64> {
            self.0.seek(to)
        }
    }

    /// An update keeps the panel the card's own file picks, read on the
    /// card itself in whole sectors, with its boot partition not mounted
    #[test]
    fn reads_the_panel_on_the_card_itself() {
        let set = G350_TXT.replace("#zy_panel=1", "zy_panel=1");
        let mut card = Raw(Cursor::new(card_with(&boot("g350-boot.txt", &set, &[]))));
        assert_eq!(on_device(&mut card, &G350).unwrap(), Some(&G350.rows[1]));
        let set = SP_TXT.replace("#zy_panel=plus", "zy_panel=v2");
        let mut card = Raw(Cursor::new(card_with(&boot("rg35xxsp-boot.txt", &set, &[]))));
        assert_eq!(on_device(&mut card, &RG35XXSP).unwrap(), Some(&RG35XXSP.rows[1]));
        // The card as built, a card with no file, and a boot partition that
        // is no FAT: no line, so the update writes the image's own
        let mut card = Raw(Cursor::new(card_with(&boot("g350-boot.txt", G350_TXT, &[]))));
        assert_eq!(on_device(&mut card, &G350).unwrap(), None);
        let mut card = Raw(Cursor::new(card_with(&boot("other.txt", "zy_panel=1\n", &[]))));
        assert_eq!(on_device(&mut card, &G350).unwrap(), None);
        let mut card = Raw(Cursor::new(card_with(&vec![0x5A; 4 << 20])));
        assert_eq!(on_device(&mut card, &G350).unwrap(), None);
        // No partition table at all: the card can't be read, and nothing goes on
        let mut card = Raw(Cursor::new(vec![0u8; 4 << 20]));
        assert!(on_device(&mut card, &G350).is_err());
    }

    /// A damaged or made-up card whose boot file says it is 4 GB: read as no
    /// line, without reading or keeping more than cardfile::MAX_TXT of it
    #[test]
    fn a_boot_file_claiming_a_huge_size_is_no_line() {
        let set = G350_TXT.replace("#zy_panel=1", "zy_panel=1");
        let mut fat = boot("g350-boot.txt", &set, &[]);
        // Its short entry's size, the last 4 bytes of the 32
        let short = {
            let mut disk = Cursor::new(fat.clone());
            let fs = fatfs::FileSystem::new(&mut disk, fatfs::FsOptions::new()).unwrap();
            let e = fs.root_dir().iter().map(Result::unwrap).find(|e| e.file_name() == "g350-boot.txt").unwrap();
            let name = e.short_file_name();
            let (base, ext) = name.split_once('.').unwrap();
            format!("{base:<8}{ext:<3}").into_bytes()
        };
        let at = fat.windows(11).position(|w| w == &short[..]).expect("its short entry");
        assert_eq!(u32::from_le_bytes(fat[at + 28..at + 32].try_into().unwrap()) as usize, set.len());
        fat[at + 28..at + 32].copy_from_slice(&u32::MAX.to_le_bytes());
        let mut card = Raw(Cursor::new(card_with(&fat)));
        assert_eq!(on_device(&mut card, &G350).unwrap(), None);
        // And the same on a mounted boot partition
        let dir = std::env::temp_dir().join(format!("zyperos-panels-big-{}", std::process::id()));
        std::fs::create_dir_all(&dir).unwrap();
        let big = format!("zy_panel=1\n{}", "#".repeat(crate::cardfile::MAX_TXT as usize));
        std::fs::write(dir.join("g350-boot.txt"), big).unwrap();
        assert_eq!(on_card(&dir, dev("g350")), None);
        let _ = std::fs::remove_dir_all(&dir);
    }

    /// The Android app's panels (installer-data.json) are these
    #[test]
    fn the_android_app_has_the_same_panels() {
        let data = crate::cards::installer_data();
        for d in Device::all() {
            let want = d.spec().panels.map(|p| serde_json::json!({
                "boot_txt": p.boot_txt,
                "key": KEY,
                "rows": p.rows.iter().map(|r| serde_json::json!({
                    "id": r.id, "name": r.name, "what": r.what, "panel": r.panel, "file": r.file,
                })).collect::<Vec<_>>(),
            }));
            assert_eq!(data["panels"].get(d.id()).cloned(), want, "{d:?}");
        }
    }

    /// The page's demo lists the same panels
    #[test]
    fn the_pages_demo_has_the_same_panels() {
        let js = include_str!("../../ui/app.js");
        let start = js.find("/* panels */").expect("the demo's panels") + "/* panels */".len();
        let end = js.find("/* /panels */").expect("their end");
        let demo: serde_json::Value = serde_json::from_str(&js[start..end]).unwrap();
        let want: serde_json::Map<String, serde_json::Value> = Device::all()
            .filter_map(|d| d.spec().panels.map(|p| (d.id().to_string(), serde_json::to_value(p.rows).unwrap())))
            .collect();
        assert_eq!(demo, serde_json::Value::Object(want));
    }
}
