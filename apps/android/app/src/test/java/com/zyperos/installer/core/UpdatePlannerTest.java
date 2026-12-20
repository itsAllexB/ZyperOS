package com.zyperos.installer.core;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertNull;
import static org.junit.Assert.assertThrows;
import static org.junit.Assert.assertTrue;

import java.nio.charset.StandardCharsets;
import org.junit.Test;

/**
 * The update's plan, held to the desktop installer's writer.rs tests: the same cards, the same
 * images, the same answers, in the Pixel 2's MBR shape and the Brick's GPT one, and in their
 * real layouts.
 */
public class UpdatePlannerTest {
    /** {kind, start, sectors}, or null for an empty slot */
    static byte[] table(long[]... parts) {
        byte[] s = new byte[512];
        mbr(s, parts);
        return s;
    }

    /** An MBR with these partitions over the first sector of {@code image} */
    static void mbr(byte[] image, long[][] parts) {
        java.util.Arrays.fill(image, 446, 510, (byte) 0);
        for (int i = 0; i < parts.length; i++) {
            if (parts[i] == null) continue;
            int e = 446 + 16 * i;
            image[e + 4] = (byte) parts[i][0];
            le(image, e + 8, parts[i][1], 4);
            le(image, e + 12, parts[i][2], 4);
        }
        image[510] = 0x55;
        image[511] = (byte) 0xAA;
    }

    static void le(byte[] b, int at, long v, int n) {
        for (int i = 0; i < n; i++) b[at + i] = (byte) (v >>> (8 * i));
    }

    /** A GPT's first sectors as genimage writes them, for an image {@code imageSectors} long */
    static byte[] gpt(long imageSectors, long[]... parts) {
        byte[] h = new byte[34 * 512];
        mbr(h, new long[][]{{0xEE, 1, 0xFFFFFFFFL}});
        System.arraycopy("EFI PART".getBytes(StandardCharsets.US_ASCII), 0, h, 512, 8);
        le(h, 512 + 8, 0x00010000, 4);
        le(h, 512 + 12, 92, 4);
        le(h, 512 + 24, 1, 8);
        le(h, 512 + 32, imageSectors - 1, 8);
        le(h, 512 + 40, 64, 8);
        le(h, 512 + 48, imageSectors - 34, 8);
        le(h, 512 + 72, 2, 8);
        le(h, 512 + 80, 128, 4);
        le(h, 512 + 84, 128, 4);
        for (int i = 0; i < parts.length; i++) {
            if (parts[i] == null) continue;
            int e = 1024 + 128 * i;
            java.util.Arrays.fill(h, e, e + 16, (byte) 0x11);
            java.util.Arrays.fill(h, e + 16, e + 32, (byte) (i + 1));
            le(h, e + 32, parts[i][1], 8);
            le(h, e + 40, parts[i][1] + parts[i][2] - 1, 8);
        }
        return h;
    }

    // A small card in the Pixel's shape, in sectors: the table, a gap, the bootloader from 4 KB,
    // boot and root, then the games partition
    private static final long SKIP = 4096;
    private static final long[] BOOT = {0x0C, 16, 32};
    private static final long[] ROOT = {0x83, 48, 80};
    private static final long[] GAMES = {0x07, 128, 128};
    private static final long SYSTEM_END = 128 * 512;

    private static UpdatePlanner.Span plan(byte[] image, long len, byte[] card, long skip) throws Exception {
        return UpdatePlanner.plan(image, len, card, skip, 2);
    }

    private static String refused(byte[] image, long len, byte[] card, long skip) {
        return assertThrows(UpdatePlanner.PlanException.class, () -> plan(image, len, card, skip)).getMessage();
    }

    @Test
    public void anUpdateWritesTheSystemAndNothingElse() throws Exception {
        UpdatePlanner.Span s = plan(table(BOOT, ROOT), SYSTEM_END, table(BOOT, ROOT, GAMES), SKIP);
        assertEquals(SKIP, s.from);
        assertEquals(SYSTEM_END, s.to);
        // A card never booted, with no games partition yet
        assertEquals(SYSTEM_END, plan(table(BOOT, ROOT), SYSTEM_END, table(BOOT, ROOT), SKIP).to);
    }

    @Test
    public void whatIsNotThisLayoutIsRefused() {
        assertTrue(refused(table(BOOT, new long[]{0x83, 48, 96}), 144 * 512, table(BOOT, ROOT, GAMES), SKIP).contains("partition 2"));
        assertTrue(refused(table(BOOT, ROOT), SYSTEM_END, table(BOOT, ROOT, new long[]{0x07, 100, 128}), SKIP).contains("inside the system"));
        assertTrue(refused(table(BOOT, ROOT), SYSTEM_END, table(new long[]{0x0C, 2048, 4096}), SKIP).contains("partition 1"));
        assertTrue(refused(table(BOOT, ROOT), SYSTEM_END, new byte[512], SKIP).contains("no partition table"));
        // An update starting inside the table, or past the first partition
        assertTrue(refused(table(BOOT, ROOT), SYSTEM_END, table(BOOT, ROOT), 256).contains("can't start"));
        assertTrue(refused(table(BOOT, ROOT), SYSTEM_END, table(BOOT, ROOT), 32 * 512).contains("can't start"));
    }

    /** The Pixel's layout as older cards have it: the bootloader at 32 KB, boot at 16 MiB for 64 MiB, root after it */
    @Test
    public void thePixelsRealLayout() throws Exception {
        long[] boot = {0x0C, 32768, 131072};
        long[] root = {0x83, 163840, 524288};
        long[] games = {0x07, 688128, 120_000_000};
        assertEquals(352_321_536L, plan(table(boot, root), 352_321_536L, table(boot, root, games), 32 * 1024).to);
    }

    /** Two system slots: root B in the fourth entry, the games partition after it, and cards from before the slots */
    @Test
    public void anImageWithTwoSlotsUpdatesEitherCard() throws Exception {
        long[] boot = {0x0C, 32768, 131072};
        long[] root = {0x83, 163840, 524288};
        long[] rootB = {0x83, 688128, 524288};
        byte[] image = table(boot, root, null, rootB);
        long len = 620_756_992L;
        assertEquals(352_321_536L, plan(image, len, table(boot, root, new long[]{0x07, 688128, 120_000_000}), 32 * 1024).to);
        long[] games = {0x07, 1_212_416, 120_000_000};
        assertEquals(352_321_536L, plan(image, len, table(boot, root, games, rootB), 32 * 1024).to);
        assertTrue(refused(image, len, table(boot, root, games, new long[]{0x83, 700_000, 524288}), 32 * 1024).contains("partition 4"));
        assertTrue(refused(image, len, table(boot, root, new long[]{0x07, 700_000, 120_000_000}, rootB), 32 * 1024).contains("inside the system"));
    }

    /** The slots at 512 MB: a card laid out with 256 MB ones is told a fresh install is what works */
    @Test
    public void slotsOf512MbUpdateOnlyTheirOwnLayout() throws Exception {
        long[] boot = {0x0C, 32768, 131072};
        long[] root = {0x83, 163840, 1_048_576};
        long[] rootB = {0x83, 1_212_416, 1_048_576};
        byte[] image = table(boot, root, null, rootB);
        long len = 1_157_627_904L;
        long[] games = {0x07, 2_260_992, 60_000_000};
        assertEquals(620_756_992L, plan(image, len, table(boot, root, games, rootB), 32 * 1024).to);
        long[] root256 = {0x83, 163840, 524_288};
        String e = refused(image, len, table(boot, root256, new long[]{0x07, 1_212_416, 60_000_000}, new long[]{0x83, 688_128, 524_288}), 32 * 1024);
        assertTrue(e, e.contains("partition 2") && e.contains("fresh install"));
    }

    // A small card in the Brick's shape: the GPT's 34 sectors, the bootloader from 32 KB, boot,
    // root and state, then the games partition the first boot adds
    private static final long G_SKIP = 64 * 512;
    private static final long[] G_BOOT = {0, 128, 32};
    private static final long[] G_ROOT = {0, 160, 80};
    private static final long[] G_STATE = {0, 240, 16};
    private static final long[] G_GAMES = {0, 296, 200};
    private static final long G_IMAGE = 289;

    @Test
    public void readsAGpt() {
        java.util.List<UpdatePlanner.Partition> t = UpdatePlanner.table(gpt(G_IMAGE, G_BOOT, G_ROOT, null, G_GAMES));
        assertEquals(4, t.size());
        assertEquals(128, t.get(0).start);
        assertEquals(80, t.get(1).sectors);
        assertNull(t.get(2));
        assertEquals(296, t.get(3).start);
        assertNull(UpdatePlanner.table(new byte[34 * 512]));
    }

    @Test
    public void aBrickUpdateWritesThroughTheRootAndNothingElse() throws Exception {
        byte[] image = gpt(G_IMAGE, G_BOOT, G_ROOT, G_STATE);
        UpdatePlanner.Span s = plan(image, G_IMAGE * 512, gpt(G_IMAGE, G_BOOT, G_ROOT, G_STATE, G_GAMES), G_SKIP);
        assertEquals(G_SKIP, s.from);
        assertEquals(240 * 512, s.to);
        assertEquals(240 * 512, plan(image, G_IMAGE * 512, image, G_SKIP).to);
        // A moved state partition, a card with another kind of table, the Pixel's image on the Brick's card
        assertTrue(refused(image, G_IMAGE * 512, gpt(G_IMAGE, G_BOOT, G_ROOT, new long[]{0, 248, 16}, G_GAMES), G_SKIP).contains("partition 3"));
        assertTrue(refused(image, G_IMAGE * 512, table(new long[]{0x0C, 64, 400}), G_SKIP).contains("another kind"));
        assertTrue(refused(table(BOOT, ROOT), SYSTEM_END, gpt(G_IMAGE, G_BOOT, G_ROOT, G_STATE, G_GAMES), SKIP).contains("another kind"));
    }

    @Test
    public void theBricksRealLayout() throws Exception {
        long[] boot = {0, 8192, 131072};
        long[] root = {0, 139264, 524288};
        long[] state = {0, 663552, 32768};
        long[] games = {0, 696320, 120_000_000};
        long sectors = 356_536_320L / 512;
        assertEquals(663552L * 512, plan(gpt(sectors, boot, root, state), 356_536_320L, gpt(sectors, boot, root, state, games), 128 * 1024).to);
    }

    @Test
    public void readsABootPartitionsLabel() {
        byte[] fat16 = new byte[512];
        fat16[0x26] = 0x29;
        System.arraycopy("R36SBOOT   ".getBytes(StandardCharsets.US_ASCII), 0, fat16, 0x2B, 11);
        fat16[510] = 0x55;
        fat16[511] = (byte) 0xAA;
        assertEquals("R36SBOOT", UpdatePlanner.fatLabel(fat16));
        byte[] fat32 = new byte[512];
        fat32[0x42] = 0x29;
        System.arraycopy("BRICKBOOT  ".getBytes(StandardCharsets.US_ASCII), 0, fat32, 0x47, 11);
        System.arraycopy("FAT32   ".getBytes(StandardCharsets.US_ASCII), 0, fat32, 0x52, 8);
        fat32[510] = 0x55;
        fat32[511] = (byte) 0xAA;
        assertEquals("BRICKBOOT", UpdatePlanner.fatLabel(fat32));
        assertNull(UpdatePlanner.fatLabel(new byte[512]));
        byte[] noSignature = fat16.clone();
        noSignature[0x26] = 0;
        assertNull(UpdatePlanner.fatLabel(noSignature));
        assertThrows(UpdatePlanner.PlanException.class, () -> UpdatePlanner.checkLabel(fat16, "PX2BOOT"));
    }
}
