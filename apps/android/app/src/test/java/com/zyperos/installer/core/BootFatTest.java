package com.zyperos.installer.core;

import static org.junit.Assert.assertArrayEquals;
import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertNull;
import static org.junit.Assert.assertThrows;
import static org.junit.Assert.assertTrue;

import java.io.File;
import java.io.RandomAccessFile;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.Arrays;
import java.util.Collections;
import java.util.List;
import org.junit.Test;

/** The boot partition's edits: files in, written over, a folder made, read back, and what doesn't fit refused */
public class BootFatTest {
    static final int PART_AT = 2048 * 512;

    /** A FAT16 volume as mkdosfs makes a small one: 2 KB clusters, two FATs, a 512-entry top folder, and its label */
    static byte[] fat16(int sectors, String label) {
        int reserved = 4, spc = 4, rootEntries = 512;
        int clusters = sectors / spc;
        int fatSectors = ((clusters + 2) * 2 + 511) / 512;
        byte[] v = new byte[sectors * 512];
        v[0] = (byte) 0xEB;
        v[1] = 0x3C;
        v[2] = (byte) 0x90;
        System.arraycopy("mkfs.fat".getBytes(StandardCharsets.US_ASCII), 0, v, 3, 8);
        UpdatePlannerTest.le(v, 11, 512, 2);
        v[13] = (byte) spc;
        UpdatePlannerTest.le(v, 14, reserved, 2);
        v[16] = 2;
        UpdatePlannerTest.le(v, 17, rootEntries, 2);
        UpdatePlannerTest.le(v, 19, sectors, 2);
        v[21] = (byte) 0xF8;
        UpdatePlannerTest.le(v, 22, fatSectors, 2);
        v[36] = (byte) 0x80;
        v[38] = 0x29;
        byte[] name = String.format("%-11s", label).getBytes(StandardCharsets.US_ASCII);
        System.arraycopy(name, 0, v, 43, 11);
        System.arraycopy("FAT16   ".getBytes(StandardCharsets.US_ASCII), 0, v, 54, 8);
        v[510] = 0x55;
        v[511] = (byte) 0xAA;
        for (int i = 0; i < 2; i++) {
            int fat = (reserved + i * fatSectors) * 512;
            UpdatePlannerTest.le(v, fat, 0xFFF8, 2);
            UpdatePlannerTest.le(v, fat + 2, 0xFFFF, 2);
        }
        int root = (reserved + 2 * fatSectors) * 512;
        System.arraycopy(name, 0, v, root, 11);
        v[root + 11] = 0x08;
        return v;
    }

    /** An image's first bytes: an MBR, then this volume as its first partition */
    static File imageHead(byte[] volume) throws Exception {
        byte[] head = new byte[PART_AT + volume.length];
        UpdatePlannerTest.mbr(head, new long[][]{{0x0C, PART_AT / 512, volume.length / 512}});
        System.arraycopy(volume, 0, head, PART_AT, volume.length);
        File f = File.createTempFile("bootfat", ".img");
        f.deleteOnExit();
        Files.write(f.toPath(), head);
        return f;
    }

    private static byte[] bytes(int n, int seed) {
        byte[] b = new byte[n];
        for (int i = 0; i < n; i++) b[i] = (byte) (i * 31 + seed);
        return b;
    }

    @Test
    public void putsFilesInAFolderItMakesAndReadsThemBack() throws Exception {
        File img = imageHead(fat16(32768, "BRICKBOOT"));
        String[] names = {"09aad21b26c0fefe-libEGL.so", "f702cd028538830b-fw_xr829.bin", "short.txt",
                "a-name-of-exactly-26-chars"};
        byte[][] data = {bytes(8984, 1), bytes(175384, 2), "hello\n".getBytes(StandardCharsets.UTF_8), new byte[0]};
        try (RandomAccessFile f = new RandomAccessFile(img, "rw")) {
            BootFat fat = BootFat.open(f, PART_AT);
            long free = fat.freeClusters();
            List<byte[]> all = Arrays.asList(data);
            long need = fat.clustersNeeded("closed", Arrays.asList(names), all);
            for (int i = 0; i < names.length; i++) fat.put("closed", names[i], data[i]);
            fat.flush();
            // 5 + 86 + 1 + 0 clusters of 2 KB, and the folder's own; the estimate is never less
            long used = free - fat.freeClusters();
            assertEquals(5 + 86 + 1 + 1, used);
            assertTrue(need >= used);
        }
        try (RandomAccessFile f = new RandomAccessFile(img, "r")) {
            BootFat fat = BootFat.open(f, PART_AT);
            for (int i = 0; i < names.length; i++) assertArrayEquals(names[i], data[i], fat.read("closed/" + names[i]));
            // Any case, as FAT names are
            assertArrayEquals(data[2], fat.read("CLOSED/SHORT.TXT"));
            assertNull(fat.read("closed/none"));
            assertNull(fat.read("nothing/short.txt"));
            assertNull(fat.read("closed"));
        }
    }

    @Test
    public void aFileThereIsWrittenOverAndItsClustersFreed() throws Exception {
        File img = imageHead(fat16(32768, "R36SBOOT"));
        try (RandomAccessFile f = new RandomAccessFile(img, "rw")) {
            BootFat fat = BootFat.open(f, PART_AT);
            long free = fat.freeClusters();
            fat.put("", "r36s-boot.txt", bytes(5000, 3));
            fat.put("overlays", "panel-4.dtbo", bytes(100, 4));
            fat.flush();
            long used = free - fat.freeClusters();
            assertEquals(3 + 1 + 1, used);
            // Bigger, then smaller: the file's clusters follow it, and nothing else changes
            fat.put("", "r36s-boot.txt", bytes(9000, 5));
            assertEquals(free - (5 + 1 + 1), fat.freeClusters());
            // The same file by its name in capitals, as FAT names are
            fat.put("", "R36S-BOOT.TXT", bytes(10, 6));
            fat.flush();
            assertEquals(free - (1 + 1 + 1), fat.freeClusters());
            assertArrayEquals(bytes(10, 6), fat.read("r36s-boot.txt"));
            assertArrayEquals(bytes(100, 4), fat.read("overlays/panel-4.dtbo"));
        }
        // Both FAT copies were written
        byte[] head = Files.readAllBytes(img.toPath());
        int fatSectors = BootFat.u16(head, PART_AT + 22);
        int first = PART_AT + 4 * 512;
        assertArrayEquals(Arrays.copyOfRange(head, first, first + fatSectors * 512),
                Arrays.copyOfRange(head, first + fatSectors * 512, first + 2 * fatSectors * 512));
    }

    @Test
    public void whatDoesNotFitIsRefused() throws Exception {
        File img = imageHead(fat16(16600, "BRICKBOOT"));
        try (RandomAccessFile f = new RandomAccessFile(img, "rw")) {
            BootFat fat = BootFat.open(f, PART_AT);
            long room = fat.freeClusters() * fat.clusterBytes();
            CoreException e = assertThrows(CoreException.class, () -> fat.put("closed", "big.bin", new byte[(int) room + 1]));
            assertEquals(CoreException.Kind.NO_ROOM, e.kind);
            assertTrue(fat.clustersNeeded("closed", Collections.singletonList("big.bin"),
                    Collections.singletonList(new byte[(int) room + 1])) > fat.freeClusters());
        }
    }

    @Test
    public void refusesNamesAFatCantHold() throws Exception {
        File img = imageHead(fat16(32768, "BRICKBOOT"));
        try (RandomAccessFile f = new RandomAccessFile(img, "rw")) {
            BootFat fat = BootFat.open(f, PART_AT);
            for (String bad : new String[]{"a/b", "x:y", "trailing.", "", "q?"}) {
                assertThrows(bad, CoreException.class, () -> fat.put("closed", bad, new byte[1]));
            }
        }
    }

    @Test
    public void notAFatIsSaid() throws Exception {
        File img = imageHead(new byte[1 << 20]);
        try (RandomAccessFile f = new RandomAccessFile(img, "r")) {
            CoreException e = assertThrows(CoreException.class, () -> BootFat.open(f, PART_AT));
            assertEquals(CoreException.Kind.IMAGE, e.kind);
        }
    }
}
