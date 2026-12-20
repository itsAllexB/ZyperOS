package com.zyperos.installer.core;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertNull;
import static org.junit.Assert.assertTrue;

import java.nio.charset.StandardCharsets;
import java.util.List;
import org.junit.Test;

/** What a card has, from its own bytes: its system, whether it has started, its name */
public class CardProbeTest {
    private static final int SECTOR = 512;

    private static CardProbe.Disk disk(byte[] b) {
        return new CardProbe.Disk() {
            @Override
            public byte[] read(long offset, int length) {
                return java.util.Arrays.copyOfRange(b, (int) offset, (int) offset + length);
            }

            @Override
            public long size() {
                return b.length;
            }
        };
    }

    /** An exFAT volume's first sector and its root directory's first cluster, with a label entry */
    private static void exfat(byte[] card, int at, String label) {
        card[at] = (byte) 0xEB;
        card[at + 1] = 0x76;
        card[at + 2] = (byte) 0x90;
        System.arraycopy("EXFAT   ".getBytes(StandardCharsets.US_ASCII), 0, card, at + 3, 8);
        UpdatePlannerTest.le(card, at + 88, 8, 4);   // cluster heap at sector 8
        UpdatePlannerTest.le(card, at + 96, 4, 4);   // root directory: cluster 4
        card[at + 108] = 9;                          // 512-byte sectors
        card[at + 109] = 0;                          // one sector a cluster
        card[at + 510] = 0x55;
        card[at + 511] = (byte) 0xAA;
        int root = at + (8 + 2) * SECTOR;
        card[root] = (byte) 0x81;                    // the allocation bitmap's entry first
        int e = root + 32;
        card[e] = (byte) 0x83;
        card[e + 1] = (byte) label.length();
        byte[] name = label.getBytes(StandardCharsets.UTF_16LE);
        System.arraycopy(name, 0, card, e + 2, name.length);
    }

    /** A Pixel 2 card: its boot partition, its root, and the games partition its first start makes */
    private static byte[] card(boolean started, String bootLabel) {
        int boot = 2048, bootSectors = 32768, rootAt = boot + bootSectors, rootSectors = 4096;
        int games = rootAt + rootSectors, gamesSectors = 64;
        byte[] c = new byte[(games + gamesSectors) * SECTOR];
        long[][] parts = started
                ? new long[][]{{0x0C, boot, bootSectors}, {0x83, rootAt, rootSectors}, {0x07, games, gamesSectors}}
                : new long[][]{{0x0C, boot, bootSectors}, {0x83, rootAt, rootSectors}};
        UpdatePlannerTest.mbr(c, parts);
        byte[] fat = BootFatTest.fat16(bootSectors, bootLabel);
        System.arraycopy(fat, 0, c, boot * SECTOR, SECTOR);
        if (started) exfat(c, games * SECTOR, "ZYPEROS");
        return c;
    }

    @Test
    public void aStartedZyperosCard() throws Exception {
        CardProbe.Card c = CardProbe.read(disk(card(true, "PX2BOOT")), List.of("PX2BOOT", "R36SBOOT"));
        assertEquals("PX2BOOT", c.system);
        assertTrue(c.started);
        assertEquals("ZYPEROS", c.label);
    }

    @Test
    public void aNewCardHasNoGamesPartitionYet() throws Exception {
        CardProbe.Card c = CardProbe.read(disk(card(false, "R36SBOOT")), List.of("PX2BOOT", "R36SBOOT"));
        assertEquals("R36SBOOT", c.system);
        assertFalse(c.started);
        assertNull(c.label);
    }

    @Test
    public void aCardWithNoZyperosIsNamedByItsLargestVolume() throws Exception {
        CardProbe.Card c = CardProbe.read(disk(card(true, "NOTOURS")), List.of("PX2BOOT"));
        assertNull(c.system);
        assertTrue(c.started);
        // The boot-sized FAT is the largest here
        assertEquals("NOTOURS", c.label);
        // No table at all: the card is one exFAT volume
        byte[] whole = new byte[16 * SECTOR];
        exfat(whole, 0, "GAMES");
        c = CardProbe.read(disk(whole), List.of("PX2BOOT"));
        assertNull(c.system);
        assertEquals("GAMES", c.label);
    }

    @Test
    public void anEmptyCardHasNothingToSay() throws Exception {
        CardProbe.Card c = CardProbe.read(disk(new byte[64 * SECTOR]), List.of("PX2BOOT"));
        assertNull(c.system);
        assertNull(c.label);
    }
}
