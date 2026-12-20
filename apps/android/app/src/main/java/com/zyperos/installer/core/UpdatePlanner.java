package com.zyperos.installer.core;

import java.util.ArrayList;
import java.util.List;

/**
 * Port of plan_update() from ZyperOS Installer (apps/installer/src-tauri/src/writer.rs).
 *
 * An "Update card" writes the image from {@code skip} (the bootloader: each handheld's update_skip in
 * installer-data.json, 32 KB on the RK3326 handhelds, 128 KB on the Brick's card layout) to the end of the
 * root partition (update_through, partition 2) and nothing past it. That is only safe while the card's
 * partitions are where the image's are, so the card's own table is checked first and nothing is written
 * when they differ. The partition table itself is never written. Plain Java, no Android: the unit tests
 * hold it to writer.rs's rules.
 */
public final class UpdatePlanner {
    public static final int SECTOR = 512;
    /** A GPT's own sectors at the start of the disk: protective MBR, header, 128 entries of 128 bytes. */
    public static final int GPT_SECTORS = 34;
    public static final int HEAD = GPT_SECTORS * SECTOR;

    public static final class Partition {
        public final int kind;
        public final long start;
        public final long sectors;

        public Partition(int kind, long start, long sectors) {
            this.kind = kind;
            this.start = start;
            this.sectors = sectors;
        }

        public long end() {
            return start + sectors;
        }

        boolean same(Partition o) {
            return kind == o.kind && start == o.start && sectors == o.sectors;
        }
    }

    public static final class Span {
        public final long from;
        public final long to;

        Span(long from, long to) {
            this.from = from;
            this.to = to;
        }
    }

    public static final class PlanException extends Exception {
        public PlanException(String message) {
            super(message);
        }
    }

    private UpdatePlanner() {
    }

    private static long u32(byte[] b, int o) {
        return (b[o] & 0xFFL) | (b[o + 1] & 0xFFL) << 8 | (b[o + 2] & 0xFFL) << 16 | (b[o + 3] & 0xFFL) << 24;
    }

    private static long u64(byte[] b, int o) {
        return u32(b, o) | u32(b, o + 4) << 32;
    }

    /** An MBR's four primary entries, null where one is empty; null if sector 0 isn't an MBR. */
    static List<Partition> mbr(byte[] sector0) {
        if (sector0 == null || sector0.length < 512 || sector0[510] != (byte) 0x55 || sector0[511] != (byte) 0xAA) {
            return null;
        }
        List<Partition> out = new ArrayList<>();
        for (int i = 0; i < 4; i++) {
            int e = 446 + 16 * i;
            int kind = sector0[e + 4] & 0xFF;
            long start = u32(sector0, e + 8);
            long sectors = u32(sector0, e + 12);
            out.add(kind != 0 && sectors != 0 ? new Partition(kind, start, sectors) : null);
        }
        return out;
    }

    /** Whether sector 0 is a GPT's protective MBR: one entry of type 0xEE. */
    static boolean isGpt(byte[] sector0) {
        List<Partition> p = mbr(sector0);
        if (p == null) return false;
        for (Partition e : p) {
            if (e != null && e.kind == 0xEE) return true;
        }
        return false;
    }

    /** A GPT's partitions in their slots (null where empty); null if there is no GPT header. */
    static List<Partition> gpt(byte[] head) {
        if (head == null || head.length < 604) return null;
        String sig = new String(head, 512, 8, java.nio.charset.StandardCharsets.US_ASCII);
        if (!sig.equals("EFI PART")) return null;
        long lba = u64(head, 512 + 72);
        long count = u32(head, 512 + 80);
        long size = u32(head, 512 + 84);
        if (size < 128 || count > 128) return null;
        List<Partition> out = new ArrayList<>();
        for (int i = 0; i < count; i++) {
            long at = lba * SECTOR + (long) i * size;
            if (at + 128 > head.length) return null;
            int a = (int) at;
            long first = u64(head, a + 32);
            long last = u64(head, a + 40);
            boolean used = false;
            for (int k = 0; k < 16; k++) {
                if (head[a + k] != 0) {
                    used = true;
                    break;
                }
            }
            out.add(used && last >= first ? new Partition(0, first, last - first + 1) : null);
        }
        while (!out.isEmpty() && out.get(out.size() - 1) == null) {
            out.remove(out.size() - 1);
        }
        return out;
    }

    /** A disk's partitions from its first {@link #HEAD} bytes, whichever kind of table; null for none. */
    public static List<Partition> table(byte[] head) {
        return isGpt(head) ? gpt(head) : mbr(head);
    }

    private static PlanException layoutDiffers(String why) {
        return new PlanException("This card's partitions aren't where this version puts them (" + why
                + "), so it can't be updated in place. A fresh install will work, but it erases the card.");
    }

    private static Partition slot(List<Partition> t, int i) {
        return i >= 0 && i < t.size() ? t.get(i) : null;
    }

    /**
     * What an update of this card from this image would write, or why it can't.
     *
     * @param imageHead the image's first {@link #HEAD} bytes
     * @param imageLen  the image's size in bytes
     * @param cardHead  the card's first {@link #HEAD} bytes
     * @param skip      where the update starts (32 KB or 128 KB)
     * @param through   the partition the update ends with, counted from 1 (the root: 2)
     */
    public static Span plan(byte[] imageHead, long imageLen, byte[] cardHead, long skip, int through)
            throws PlanException {
        boolean gpt = isGpt(imageHead);
        List<Partition> image = table(imageHead);
        if (image == null) throw new PlanException("The image has no partition table");
        if (gpt != isGpt(cardHead)) throw layoutDiffers("the card's partition table is another kind");
        List<Partition> card = table(cardHead);
        if (card == null) throw layoutDiffers("the card has no partition table");

        long first = Long.MAX_VALUE;
        boolean any = false;
        for (Partition p : image) {
            if (p != null) {
                any = true;
                first = Math.min(first, p.start * SECTOR);
            }
        }
        if (!any) throw new PlanException("The image has no partitions");

        Partition last = slot(image, through - 1);
        if (last == null) throw new PlanException("The image has no partition " + through);
        long to = last.end() * SECTOR;

        long tableBytes = gpt ? (long) GPT_SECTORS * SECTOR : SECTOR;
        if (skip < tableBytes || skip % SECTOR != 0 || skip > first) {
            throw new PlanException("An update can't start at byte " + skip + " of this image");
        }
        if (imageLen < to) {
            throw new PlanException("The image (" + imageLen + " bytes) is shorter than its partitions (" + to + ")");
        }

        // The image's partitions exactly where the card has them, the ones the update leaves too.
        // Except a partition wholly past what the update writes, which a card from before it may not have.
        for (int i = 0; i < image.size(); i++) {
            Partition p = image.get(i);
            if (p == null) continue;
            Partition c = slot(card, i);
            if (c == null && p.start * SECTOR >= to) continue;
            if (c != null && c.same(p)) continue;
            if (c != null) {
                throw layoutDiffers("partition " + (i + 1) + ": sector " + c.start + " for " + c.sectors
                        + " on the card, " + p.start + " for " + p.sectors + " in the image");
            }
            throw layoutDiffers("the card has no partition " + (i + 1));
        }

        // ...and the card's others, the games partition, wholly past them.
        long end = to;
        for (int i = 0; i < image.size(); i++) {
            Partition p = image.get(i);
            if (p != null && slot(card, i) != null) end = Math.max(end, p.end() * SECTOR);
        }
        for (int i = 0; i < card.size(); i++) {
            Partition c = card.get(i);
            if (c != null && slot(image, i) == null && c.start * SECTOR < end) {
                throw layoutDiffers("the card's partition " + (i + 1) + " starts at sector " + c.start
                        + ", inside the system");
            }
        }
        return new Span(skip, to);
    }

    /** Where the card's first partition (the boot partition) starts, in bytes, or -1. */
    public static long bootPartitionOffset(byte[] cardHead) {
        List<Partition> t = table(cardHead);
        if (t == null) return -1;
        for (Partition p : t) {
            if (p != null) return p.start * SECTOR;   // first existing slot = boot partition
        }
        return -1;
    }

    /**
     * A FAT boot sector's volume label, FAT32's or FAT12/16's, as mkdosfs -n wrote it; null for a
     * sector that isn't one. The extended boot signature 0x29 says a label follows: at 0x47 on
     * FAT32, at 0x2B on FAT12/16 (the desktop installer's image.rs, fat_label).
     */
    public static String fatLabel(byte[] sector) {
        if (sector == null || sector.length < 512 || sector[510] != (byte) 0x55 || sector[511] != (byte) 0xAA) {
            return null;
        }
        int at;
        if (sector[0x42] == 0x29 && new String(sector, 0x52, 8, java.nio.charset.StandardCharsets.US_ASCII).equals("FAT32   ")) {
            at = 0x47;
        } else if (sector[0x26] == 0x29) {
            at = 0x2B;
        } else {
            return null;
        }
        String label = new String(sector, at, 11, java.nio.charset.StandardCharsets.ISO_8859_1);
        int end = label.length();
        while (end > 0 && label.charAt(end - 1) == ' ') end--;
        return label.substring(0, end);
    }

    /**
     * Each handheld's cards have a boot partition of its own name (installer-data.json's boot_label: PX2BOOT,
     * R36SBOOT...). Handhelds on one partition layout share it, so the layout check alone can't tell their cards
     * apart: the label can.
     */
    public static void checkLabel(byte[] cardBootSector, String expectedLabel) throws PlanException {
        String got = fatLabel(cardBootSector);
        if (got == null) {
            throw new PlanException("The card has no ZyperOS boot partition (its first partition is not a FAT volume).");
        }
        if (!got.equals(expectedLabel)) {
            throw new PlanException("This card's boot partition is named \"" + got + "\", not \"" + expectedLabel
                    + "\": it is not a ZyperOS card for this handheld.");
        }
    }
}
