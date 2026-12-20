// The home's systems an erase leaves off: the page's Systems step (ui/app.js's
// SYSTEMS), for Erase and install only.
//
// Every system goes on the card as it ships; the step changes only which
// shelves the home shows, MENU > Display > Home Systems (src/homesys.h), whose
// setting is the device database's home.hidden, the tags that are off with
// commas. A card that never started has no database yet, so the tags go in
// zyperos-home.txt at the top of the image's boot partition, in memory on the
// way to the card as the R36S's panel goes (r36s.rs): its first start copies
// the file (sd/zyperos/launch.sh) and the launcher sets home.hidden from it,
// once. With every system on there is no file, and the card is the image.

use std::io::{self, Cursor, Read, Write};

/// The file the card's first start reads, at the boot partition's top
pub const FILE: &str = "zyperos-home.txt";

/// The home's systems by tag, in the home's order: config/systems.cfg's sys
/// lines (a test holds the two the same, and app.js's SYSTEMS). The only
/// tags the file ever names
pub const TAGS: [&str; 46] = [
    "A2600", "GW", "COLECO", "A5200", "VECTREX", "SG1000", "NES", "MSX2", "A7800", "SMS", "GB", "MD", "PCE", "LYNX",
    "GG", "NEOGEO", "SFC", "SEGACD", "3DO", "DOOM", "32X", "SATURN", "VB", "PS1", "NEOCD", "N64", "NGP", "GBC", "WS",
    "NGPC", "DC", "WSC", "J2ME", "GBA", "SCUMMVM", "PKMINI", "OPENBOR", "NDS", "PSP", "PICO8", "TIC80", "ARCADE",
    "MAME", "NAOMI", "AW", "PRT",
];

/// The line the launcher reads: `hidden=` and the tags, as home.hidden has them
const KEY: &str = "hidden=";

/// The file's text for these tags turned off: each one a system the home
/// has, once, in the home's order. None with none off: no file. Refused for
/// a tag the home has no system for, and for every system off, as the page
/// refuses it: a home with nothing on it.
pub fn text(off: &[String]) -> Result<Option<String>, String> {
    if let Some(t) = off.iter().find(|t| !TAGS.contains(&t.as_str())) {
        return Err(format!("There is no system {t} to leave off the home. Nothing was written."));
    }
    let tags: Vec<&str> = TAGS.into_iter().filter(|t| off.iter().any(|o| o == t)).collect();
    if tags.is_empty() {
        return Ok(None);
    }
    if tags.len() == TAGS.len() {
        return Err("Every system is off, so the home would have nothing on it. Nothing was written.".into());
    }
    Ok(Some(format!(
        "# ZyperOS Installer: the systems this card's home leaves off, which its\n\
         # first start puts in MENU > Display > Home Systems. Every system is on\n\
         # the card; turn one on again there.\n\
         {KEY}{}\n",
        tags.join(",")
    )))
}

/// The tags turned off, from the file's text: its `hidden=` line
#[cfg_attr(not(test), allow(dead_code))]
pub fn hidden_in(text: &str) -> Option<&str> {
    text.lines().find_map(|l| l.strip_prefix(KEY))
}

fn fat(e: impl std::fmt::Display) -> String {
    format!("Reading the image's boot partition: {e}")
}

/// zyperos-home.txt from a boot partition's FAT (its whole bytes; fatfs
/// opens only what it may write, so a copy), if it has one
pub fn file_in(boot: &[u8]) -> Result<Option<String>, String> {
    let mut disk = Cursor::new(boot.to_vec());
    let fs = fatfs::FileSystem::new(&mut disk, fatfs::FsOptions::new()).map_err(fat)?;
    let Ok(mut file) = fs.root_dir().open_file(FILE) else {
        return Ok(None);
    };
    let mut text = String::new();
    file.read_to_string(&mut text).map_err(fat)?;
    Ok(Some(text))
}

/// A boot partition's FAT (its whole bytes) with zyperos-home.txt holding
/// `text` (text()), then read back from the FAT written: refused, with
/// nothing written, when it doesn't fit or doesn't read back as written.
pub fn into_boot(boot: Vec<u8>, text: &str) -> Result<Vec<u8>, String> {
    let mut disk = Cursor::new(boot);
    {
        let fs = fatfs::FileSystem::new(&mut disk, fatfs::FsOptions::new()).map_err(fat)?;
        {
            let put = |e: io::Error| format!("Putting the home's systems in {FILE}: {e}. Nothing was written.");
            let mut file = fs.root_dir().create_file(FILE).map_err(put)?;
            file.truncate().map_err(put)?;
            file.write_all(text.as_bytes()).map_err(put)?;
            file.flush().map_err(put)?;
        }
        fs.unmount().map_err(|e| format!("Finishing the boot partition: {e}"))?;
    }
    let boot = disk.into_inner();
    // Read back from the FAT just written, before it goes on the card
    if file_in(&boot)?.as_deref() != Some(text) {
        return Err(format!("{FILE} didn't read back as written. Nothing was written."));
    }
    Ok(boot)
}

#[cfg(test)]
mod tests {
    use super::*;

    fn off(tags: &[&str]) -> Vec<String> {
        tags.iter().map(|t| t.to_string()).collect()
    }

    #[test]
    fn the_homes_systems_are_config_systems_cfg_and_the_pages() {
        let cfg: Vec<&str> = include_str!("../../../../config/systems.cfg")
            .lines()
            .filter(|l| l.starts_with("sys|"))
            .map(|l| l.split('|').nth(4).expect("a sys line's tag"))
            .collect();
        assert_eq!(cfg, TAGS, "home.rs's TAGS is not config/systems.cfg's sys lines");
        let js = include_str!("../../ui/app.js");
        let start = js.find("/* systems */").expect("app.js's SYSTEMS") + "/* systems */".len();
        let end = js.find("/* /systems */").expect("its end");
        let page: Vec<serde_json::Value> = serde_json::from_str(&js[start..end]).unwrap();
        let tags: Vec<&str> = page.iter().map(|s| s["tag"].as_str().unwrap()).collect();
        assert_eq!(tags, TAGS, "app.js's SYSTEMS is not config/systems.cfg's sys lines");
        // Each with the name the home gives it
        let names: Vec<&str> = include_str!("../../../../config/systems.cfg")
            .lines()
            .filter(|l| l.starts_with("sys|"))
            .map(|l| l.split('|').nth(1).unwrap())
            .collect();
        let page_names: Vec<&str> = page.iter().map(|s| s["name"].as_str().unwrap()).collect();
        assert_eq!(page_names, names);
        // A tag fits in system_cfg's tag[8], and home.hidden's comma list
        assert!(TAGS.iter().all(|t| t.len() <= 7 && t.bytes().all(|b| b.is_ascii_uppercase() || b.is_ascii_digit())));
    }

    #[test]
    fn names_the_tags_off_once_in_the_homes_order() {
        assert_eq!(text(&[]).unwrap(), None, "all on: no file");
        let t = text(&off(&["PRT", "N64", "DC", "N64"])).unwrap().unwrap();
        assert_eq!(hidden_in(&t), Some("N64,DC,PRT"));
        assert_eq!(t.lines().filter(|l| l.starts_with(KEY)).count(), 1);
        assert!(t.lines().all(|l| l.starts_with('#') || l.starts_with(KEY)), "{t}");
        assert!(t.ends_with('\n'));
    }

    #[test]
    fn refuses_a_tag_it_doesnt_know_and_a_home_with_nothing_on() {
        let e = text(&off(&["N64", "N64,DC"])).unwrap_err();
        assert!(e.contains("N64,DC") && e.contains("Nothing was written"), "{e}");
        assert!(text(&off(&["n64"])).is_err());
        assert!(text(&off(&[""])).is_err());
        let all: Vec<String> = TAGS.iter().map(|t| t.to_string()).collect();
        assert!(text(&all).unwrap_err().contains("nothing on it"));
        // One on is a home
        assert!(text(&all[1..]).unwrap().is_some());
    }

    #[test]
    fn into_the_boot_partitions_top_and_nothing_else() {
        let boot = crate::closed::tests::boot_fat();
        assert_eq!(file_in(&boot).unwrap(), None);
        let t = text(&off(&["PSP", "NDS"])).unwrap().unwrap();
        let out = into_boot(boot.clone(), &t).unwrap();
        assert_eq!(out.len(), boot.len());
        assert_eq!(file_in(&out).unwrap().as_deref(), Some(t.as_str()));
        // The rest of the partition as it was
        assert_eq!(crate::closed::tests::read_in(&out, "a/Image.lz4").as_deref(), Some(&b"kernel"[..]));
        assert_eq!(crate::closed::tests::read_in(&out, "bootstate.txt").as_deref(), Some(&b"slot=a\n"[..]));
        // Written again: the new text, never the old one's tail
        let short = text(&off(&["GB"])).unwrap().unwrap();
        let again = into_boot(out, &short).unwrap();
        assert_eq!(file_in(&again).unwrap().as_deref(), Some(short.as_str()));
    }

    #[test]
    fn with_the_bricks_files_in_one_write() {
        use crate::closed::tests::{boot_fat, read_in};
        // As write_here puts them: the closed files, then the home's systems
        let closed = vec![("fw_xr829.bin".to_string(), b"wifi".to_vec())];
        let boot = crate::closed::into_boot(boot_fat(), &[(crate::closed::FOLDER, &closed)]).unwrap();
        let t = text(&off(&["PRT"])).unwrap().unwrap();
        let boot = into_boot(boot, &t).unwrap();
        assert_eq!(read_in(&boot, "closed/fw_xr829.bin").unwrap(), b"wifi");
        assert_eq!(read_in(&boot, FILE).unwrap(), t.as_bytes());
        assert_eq!(read_in(&boot, "a/Image.lz4").unwrap(), b"kernel");
    }

    #[test]
    fn refuses_what_isnt_a_fat() {
        let e = into_boot(vec![0u8; 1 << 20], "hidden=GB\n").unwrap_err();
        assert!(e.starts_with("Reading the image's boot partition"), "{e}");
    }
}
