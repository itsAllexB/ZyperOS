package com.zyperos.installer.core;

import static org.junit.Assert.assertArrayEquals;
import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertNull;
import static org.junit.Assert.assertSame;
import static org.junit.Assert.assertThrows;

import java.io.File;
import java.io.RandomAccessFile;
import java.nio.charset.StandardCharsets;
import org.junit.Test;

/** A handheld's screen panel in its boot file, into a boot partition and read back, as panels.rs */
public class PanelBootTest {
    private static final String G350 = "# Pick the panel\n#zy_panel=1\n# more help\nother=1\n";

    private static InstallerData.Panels g350() throws Exception {
        return Repo.data().panels("g350");
    }

    private static String read(BootFat fat, String path) throws Exception {
        byte[] b = fat.read(path);
        return b == null ? null : new String(b, StandardCharsets.UTF_8);
    }

    /** A boot partition with handheld {@code id}'s real boot file (null for none), and the files in {@code files} (of any content) */
    private static File boot(String label, String id, String... files) throws Exception {
        File img = BootFatTest.imageHead(BootFatTest.fat16(32768, label));
        try (RandomAccessFile f = new RandomAccessFile(img, "rw")) {
            BootFat fat = BootFat.open(f, BootFatTest.PART_AT);
            if (id != null) {
                String name = Repo.data().panels(id).bootTxt;
                fat.put("", name, Repo.bytes("plastron/buildroot/board/" + id + "/" + name));
            }
            for (String path : files) {
                int slash = path.lastIndexOf('/');
                fat.put(slash < 0 ? "" : path.substring(0, slash), path.substring(slash + 1), new byte[]{1});
            }
            fat.flush();
        }
        return img;
    }

    @Test
    public void theLineGoesUnderTheExampleAndNothingElseChanges() throws Exception {
        InstallerData.Panels p = g350();
        assertEquals("# Pick the panel\n#zy_panel=1\nzy_panel=1\n# more help\nother=1\n", PanelBoot.withPanel(p, G350, p.rows.get(1)));
    }

    @Test
    public void anExistingLineIsReplacedNotDuplicated() throws Exception {
        InstallerData.Panels p = g350();
        String had = "zy_panel=2\n#zy_panel=1\nother=1\n  zy_panel=3\n";
        String out = PanelBoot.withPanel(p, had, p.rows.get(1));
        assertEquals("#zy_panel=1\nzy_panel=1\nother=1\n", out);
        // Twice is the same as once
        assertEquals(out, PanelBoot.withPanel(p, out, p.rows.get(1)));
    }

    @Test
    public void noExampleMeansTheEndAndTheFilesLineEndsStay() throws Exception {
        InstallerData.Panels p = g350();
        assertEquals("a=1\nzy_panel=1\n", PanelBoot.withPanel(p, "a=1", p.rows.get(1)));
        assertEquals("a=1\r\n#zy_panel=1\r\nzy_panel=1\r\nb=2\r\n", PanelBoot.withPanel(p, "a=1\r\n#zy_panel=1\r\nb=2\r\n", p.rows.get(1)));
    }

    @Test
    public void readsTheRowTheFilePicks() throws Exception {
        InstallerData.Panels p = g350();
        assertNull(PanelBoot.rowIn(p, G350));
        assertNull(PanelBoot.rowIn(p, "zy_panel=nine\n"));
        assertSame(p.rows.get(1), PanelBoot.rowIn(p, "zy_panel=1\n"));
        // The last uncommented line wins, as U-Boot's import reads it
        assertSame(p.rows.get(1), PanelBoot.rowIn(p, "zy_panel=nine\n#zy_panel=2\nzy_panel=1\r\n"));
        assertNull(PanelBoot.rowIn(p, "zy_panel=1\nzy_panel=\n"));
        InstallerData.Panels sp = Repo.data().panels("rg35xxsp");
        assertSame(sp.rows.get(1), PanelBoot.rowIn(sp, "zy_panel=v2\n"));
    }

    @Test
    public void writesTheG350sPanelOneAndReadsItBack() throws Exception {
        InstallerData.Panels p = g350();
        InstallerData.Panel row = p.rows.get(1);
        File img = boot("G350BOOT", "g350", "overlays/panel-1.dtbo");
        try (RandomAccessFile f = new RandomAccessFile(img, "rw")) {
            BootFat fat = BootFat.open(f, BootFatTest.PART_AT);
            String before = read(fat, "g350-boot.txt");
            BootLines.panel(fat, p, row);
            fat.flush();
            BootLines.checkPanel(fat, p, row);
            String after = read(fat, "g350-boot.txt");
            assertEquals(PanelBoot.withPanel(p, before, row), after);
            assertEquals("1", PanelBoot.panelIn(p, after));
            // Again over it: still one line
            BootLines.panel(fat, p, row);
            assertEquals(after, read(fat, "g350-boot.txt"));
            // The default row doesn't read back as the second
            assertThrows(CoreException.class, () -> BootLines.checkPanel(fat, p, p.rows.get(0)));
        }
    }

    @Test
    public void writesTheSpsV2PanelAndReadsItBack() throws Exception {
        InstallerData.Panels p = Repo.data().panels("rg35xxsp");
        File img = boot("SPBOOT", "rg35xxsp", "a/rg35xxsp-v2panel.dtb");
        try (RandomAccessFile f = new RandomAccessFile(img, "rw")) {
            BootFat fat = BootFat.open(f, BootFatTest.PART_AT);
            BootLines.panel(fat, p, p.rows.get(1));
            fat.flush();
            BootLines.checkPanel(fat, p, p.rows.get(1));
            assertEquals("v2", PanelBoot.panelIn(p, read(fat, "rg35xxsp-boot.txt")));
        }
    }

    @Test
    public void anImageWithoutTheFileOrTheBootFileIsRefusedWithNothingWritten() throws Exception {
        InstallerData.Panels p = g350();
        File noOverlay = boot("G350BOOT", "g350");
        try (RandomAccessFile f = new RandomAccessFile(noOverlay, "rw")) {
            BootFat fat = BootFat.open(f, BootFatTest.PART_AT);
            byte[] before = fat.read("g350-boot.txt");
            CoreException e = assertThrows(CoreException.class, () -> BootLines.panel(fat, p, p.rows.get(1)));
            assertEquals(CoreException.Kind.NO_OVERLAY, e.kind);
            assertArrayEquals(before, fat.read("g350-boot.txt"));
        }
        File noBootTxt = boot("G350BOOT", null, "overlays/panel-1.dtbo");
        try (RandomAccessFile f = new RandomAccessFile(noBootTxt, "rw")) {
            BootFat fat = BootFat.open(f, BootFatTest.PART_AT);
            CoreException e = assertThrows(CoreException.class, () -> BootLines.panel(fat, p, p.rows.get(1)));
            assertEquals(CoreException.Kind.IMAGE, e.kind);
            assertNull(fat.read("g350-boot.txt"));
            // The default row writes nothing, so it is no row to write
            assertThrows(CoreException.class, () -> BootLines.panel(fat, p, p.rows.get(0)));
        }
    }

    /** A card whose boot partition holds the file: the panel its file picks, read from the card's own bytes */
    @Test
    public void aCardsOwnBootFileSaysWhichPanelItHas() throws Exception {
        InstallerData d = Repo.data();
        InstallerData.Panels p = d.panels("g350");
        String label = d.handheld("g350").bootLabel;
        File img = boot(label, "g350", "overlays/panel-1.dtbo");
        try (RandomAccessFile f = new RandomAccessFile(img, "rw")) {
            BootLines.panel(BootFat.open(f, BootFatTest.PART_AT), p, p.rows.get(1));
            BootFat.open(f, BootFatTest.PART_AT).flush();
        }
        byte[] bytes = java.nio.file.Files.readAllBytes(img.toPath());
        CardProbe.Disk disk = new CardProbe.Disk() {
            public byte[] read(long offset, int length) {
                return java.util.Arrays.copyOfRange(bytes, (int) offset, (int) offset + length);
            }

            public long size() {
                return bytes.length;
            }
        };
        CardProbe.Card card = CardProbe.read(disk, java.util.Collections.singletonList(label));
        assertEquals(label, card.system);
        assertEquals("g350-panel1", CardProbe.panelOf(disk, card, p));
        // A card with no line picks none: the default drives it
        File plain = boot(label, "g350");
        byte[] bare = java.nio.file.Files.readAllBytes(plain.toPath());
        CardProbe.Disk bareDisk = new CardProbe.Disk() {
            public byte[] read(long offset, int length) {
                return java.util.Arrays.copyOfRange(bare, (int) offset, (int) offset + length);
            }

            public long size() {
                return bare.length;
            }
        };
        assertNull(CardProbe.panelOf(bareDisk, CardProbe.read(bareDisk, java.util.Collections.singletonList(label)), p));
        // No panels for the handheld, or no system on the card: nothing, and no error
        assertNull(CardProbe.panelOf(disk, card, null));
        assertNull(CardProbe.panelOf(disk, CardProbe.read(disk, java.util.Collections.emptyList()), p));
    }

    /** A card's bytes as a Disk */
    private static CardProbe.Disk disk(byte[] bytes) {
        return new CardProbe.Disk() {
            public byte[] read(long offset, int length) {
                return java.util.Arrays.copyOfRange(bytes, (int) offset, (int) offset + length);
            }

            public long size() {
                return bytes.length;
            }
        };
    }

    /**
     * A damaged or made-up card whose boot file's entry says it is 4 GB, or longer than its own
     * clusters: no line, and nothing that size is made (no OutOfMemoryError)
     */
    @Test
    public void aBootFileClaimingAHugeSizeIsNoLine() throws Exception {
        InstallerData d = Repo.data();
        InstallerData.Panels p = d.panels("g350");
        String label = d.handheld("g350").bootLabel;
        File img = boot(label, "g350", "overlays/panel-1.dtbo");
        try (RandomAccessFile f = new RandomAccessFile(img, "rw")) {
            BootLines.panel(BootFat.open(f, BootFatTest.PART_AT), p, p.rows.get(1));
            BootFat.open(f, BootFatTest.PART_AT).flush();
        }
        byte[] bytes = java.nio.file.Files.readAllBytes(img.toPath());
        CardProbe.Card card = CardProbe.read(disk(bytes), java.util.Collections.singletonList(label));
        assertEquals("g350-panel1", CardProbe.panelOf(disk(bytes), card, p));
        // Its short entry: G350-B~1 TXT, on a 32-byte boundary
        int at = -1;
        for (int i = 0; i + 32 <= bytes.length; i += 32) {
            if (new String(bytes, i, 4, StandardCharsets.US_ASCII).equals("G350")
                    && new String(bytes, i + 8, 3, StandardCharsets.US_ASCII).equals("TXT")) {
                at = i;
                break;
            }
        }
        if (at < 0) throw new AssertionError("no short entry for g350-boot.txt");
        for (long size : new long[]{0xFFFFFFFFL, CardProbe.MAX_BOOT_TXT + 1, CardProbe.MAX_BOOT_TXT - 1}) {
            byte[] bad = bytes.clone();
            for (int k = 0; k < 4; k++) bad[at + 28 + k] = (byte) (size >>> (8 * k));
            assertNull("size " + size, CardProbe.panelOf(disk(bad), card, p));
            assertThrows(CoreException.class,
                    () -> BootFat.open(disk(bad), card.bootStart).read(p.bootTxt, CardProbe.MAX_BOOT_TXT));
        }
    }
}
