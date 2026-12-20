package com.zyperos.installer.core;

import java.io.IOException;
import java.io.RandomAccessFile;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.HashSet;
import java.util.List;
import java.util.Locale;
import java.util.Set;

/**
 * A card image's boot partition, edited where it lies in the image's first bytes, before they go
 * on the card: the closed files into closed/, and the R36S's board line into r36s-boot.txt. The
 * desktop installer does the same with the fatfs crate (closed.rs, r36s.rs); no card is mounted.
 *
 * Reads FAT16 and FAT32 (not FAT12), and writes FAT16, which is what genimage makes every
 * ZyperOS boot partition (64 MB and under). A file is made or written over (its old clusters
 * freed), long names included; a folder is made when it isn't there. Each change lands in this
 * file at once and the FAT copies at {@link #flush()}; the caller reads back what it wrote
 * before anything goes on the card. Dates are the FAT's first day, 1980-01-01, as fatfs writes
 * them with no clock, so the same edit makes the same bytes.
 */
public final class BootFat {
    /** What this reads and writes through: a file in the image's head, or (read only) a card's bytes */
    private interface Io {
        void seek(long at) throws IOException;

        void readFully(byte[] b) throws IOException;

        void readFully(byte[] b, int off, int len) throws IOException;

        void write(byte[] b) throws IOException;
    }

    private static Io over(RandomAccessFile raf) {
        return new Io() {
            public void seek(long at) throws IOException {
                raf.seek(at);
            }

            public void readFully(byte[] b) throws IOException {
                raf.readFully(b);
            }

            public void readFully(byte[] b, int off, int len) throws IOException {
                raf.readFully(b, off, len);
            }

            public void write(byte[] b) throws IOException {
                raf.write(b);
            }
        };
    }

    /** A card's bytes, read only: a write is refused */
    private static Io over(CardProbe.Disk disk) {
        return new Io() {
            private long at;

            public void seek(long to) {
                at = to;
            }

            public void readFully(byte[] b) throws IOException {
                readFully(b, 0, b.length);
            }

            public void readFully(byte[] b, int off, int len) throws IOException {
                if (len == 0) return;
                if (at + len > disk.size()) throw new java.io.EOFException("The card ended early.");
                byte[] got = disk.read(at, len);
                System.arraycopy(got, 0, b, off, len);
                at += len;
            }

            public void write(byte[] b) throws IOException {
                throw new IOException("A card is only read here.");
            }
        };
    }

    private final Io f;
    private final long partStart;
    private int bps, spc, clusterBytes, rootEntries, nfats;
    private long fatStart, fatSectors, rootStart, dataStart, clusterCount, rootCluster;
    private boolean fat32;
    private byte[] fat;
    private boolean dirty;

    private BootFat(Io f, long partStart) {
        this.f = f;
        this.partStart = partStart;
    }

    private static CoreException bad(String what) {
        return new CoreException(CoreException.Kind.IMAGE, "the image's boot partition " + what);
    }

    /** The FAT volume that starts at byte {@code partStart} of {@code f} */
    public static BootFat open(RandomAccessFile file, long partStart) throws IOException {
        return open(over(file), partStart);
    }

    /**
     * The FAT volume that starts at byte {@code partStart} of a card, to read files from (the boot
     * file a card's panel is read from): {@link #put} and {@link #flush} refuse
     */
    public static BootFat open(CardProbe.Disk disk, long partStart) throws IOException {
        return open(over(disk), partStart, disk.size() - partStart);
    }

    private static BootFat open(Io f, long partStart) throws IOException {
        return open(f, partStart, Long.MAX_VALUE);
    }

    /** As above, its volume no longer than {@code room} bytes: what is left of the card after its start */
    private static BootFat open(Io f, long partStart, long room) throws IOException {
        BootFat t = new BootFat(f, partStart);
        byte[] b = new byte[512];
        f.seek(partStart);
        f.readFully(b);
        if ((b[510] & 0xFF) != 0x55 || (b[511] & 0xFF) != 0xAA) throw bad("has no FAT boot sector");
        t.bps = u16(b, 11);
        t.spc = b[13] & 0xFF;
        int reserved = u16(b, 14);
        t.nfats = b[16] & 0xFF;
        t.rootEntries = u16(b, 17);
        long total = u16(b, 19) != 0 ? u16(b, 19) : u32(b, 32);
        t.fatSectors = u16(b, 22) != 0 ? u16(b, 22) : u32(b, 36);
        if (t.bps < 512 || t.bps > 4096 || Integer.bitCount(t.bps) != 1 || t.spc == 0 || Integer.bitCount(t.spc) != 1
                || t.nfats == 0 || t.fatSectors == 0 || reserved == 0) {
            throw bad("is a FAT this can't read");
        }
        t.clusterBytes = t.bps * t.spc;
        t.fat32 = t.rootEntries == 0;
        long rootSectors = ((long) t.rootEntries * 32 + t.bps - 1) / t.bps;
        long firstData = reserved + t.nfats * t.fatSectors + rootSectors;
        if (total <= firstData) throw bad("is a FAT this can't read");
        if (total * t.bps > room) throw bad("says it is bigger than the card");
        t.clusterCount = (total - firstData) / t.spc;
        if (t.clusterCount < 4085) throw bad("is FAT12, which this can't read");
        t.fatStart = partStart + (long) reserved * t.bps;
        t.rootStart = partStart + (reserved + t.nfats * t.fatSectors) * t.bps;
        t.dataStart = partStart + firstData * t.bps;
        t.rootCluster = t.fat32 ? u32(b, 44) : 0;
        long fatBytes = t.fatSectors * t.bps;
        long need = (t.clusterCount + 2) * (t.fat32 ? 4 : 2);
        if (fatBytes < need || fatBytes > (64L << 20)) throw bad("has a FAT of the wrong size");
        t.fat = new byte[(int) fatBytes];
        f.seek(t.fatStart);
        f.readFully(t.fat);
        return t;
    }

    // ---- the FAT --------------------------------------------------------------------------

    private long next(long cl) {
        return fat32 ? u32(fat, (int) cl * 4) & 0x0FFFFFFFL : u16(fat, (int) cl * 2);
    }

    private void set(long cl, long v) {
        if (fat32) {
            int at = (int) cl * 4;
            long keep = u32(fat, at) & 0xF0000000L;
            put32(fat, at, keep | (v & 0x0FFFFFFFL));
        } else {
            put16(fat, (int) cl * 2, (int) v);
        }
        dirty = true;
    }

    private boolean isEnd(long v) {
        return fat32 ? v >= 0x0FFFFFF8L : v >= 0xFFF8;
    }

    private List<Long> chain(long first) throws CoreException {
        return chain(first, clusterCount);
    }

    /**
     * The clusters of the chain from {@code first}, refused past {@code most} of them: a broken or
     * made-up chain never grows a list bigger than what is read through it
     */
    private List<Long> chain(long first, long most) throws CoreException {
        List<Long> out = new ArrayList<>();
        long cl = first;
        while (true) {
            if (cl < 2 || cl >= clusterCount + 2 || out.size() >= Math.min(most, clusterCount)) throw bad("has a broken cluster chain");
            out.add(cl);
            long n = next(cl);
            if (isEnd(n)) return out;
            cl = n;
        }
    }

    private long offsetOf(long cl) {
        return dataStart + (cl - 2) * clusterBytes;
    }

    private long free() {
        long n = 0;
        for (long cl = 2; cl < clusterCount + 2; cl++) if (next(cl) == 0) n++;
        return n;
    }

    /** {@code n} free clusters, chained in order, the last one the end */
    private long[] alloc(int n) throws CoreException {
        long[] got = new long[n];
        int found = 0;
        for (long cl = 2; cl < clusterCount + 2 && found < n; cl++) if (next(cl) == 0) got[found++] = cl;
        if (found < n) throw new CoreException(CoreException.Kind.NO_ROOM, "the image's boot partition is full");
        for (int i = 0; i < n; i++) set(got[i], i + 1 < n ? got[i + 1] : 0xFFFF);
        return got;
    }

    private void freeChain(long first) throws CoreException {
        if (first == 0) return;
        for (long cl : chain(first)) set(cl, 0);
    }

    // ---- folders ----------------------------------------------------------------------------

    /** The most entries a folder has, as FAT allows them */
    private static final int MAX_ENTRIES = 65536;

    /** A folder: FAT16's root (its fixed area) or a chain of clusters */
    private final class Dir {
        final boolean fixed;
        final long first;
        final List<Long> clusters = new ArrayList<>();

        Dir(boolean fixed, long first) throws CoreException {
            this.fixed = fixed;
            this.first = first;
            // A folder holds at most 65536 entries (FAT's own limit), 2 MB
            if (!fixed) clusters.addAll(chain(first, (MAX_ENTRIES * 32L + clusterBytes - 1) / clusterBytes));
        }

        int capacity() {
            return fixed ? rootEntries : clusters.size() * (clusterBytes / 32);
        }

        long offset(int index) {
            if (fixed) return rootStart + (long) index * 32;
            int per = clusterBytes / 32;
            return offsetOf(clusters.get(index / per)) + (long) (index % per) * 32;
        }

        byte[] read() throws IOException {
            byte[] d = new byte[capacity() * 32];
            if (fixed) {
                f.seek(rootStart);
                f.readFully(d);
            } else {
                for (int i = 0; i < clusters.size(); i++) {
                    f.seek(offsetOf(clusters.get(i)));
                    f.readFully(d, i * clusterBytes, clusterBytes);
                }
            }
            return d;
        }

        /** One more cluster for it: never FAT16's root */
        void extend() throws IOException {
            if (fixed) throw new CoreException(CoreException.Kind.NO_ROOM, "the boot partition's top folder is full");
            long cl = alloc(1)[0];
            zero(cl);
            set(clusters.get(clusters.size() - 1), cl);
            clusters.add(cl);
        }
    }

    private Dir root() throws CoreException {
        return fat32 ? new Dir(false, rootCluster) : new Dir(true, 0);
    }

    /** An entry found in a folder */
    private static final class Entry {
        int index;
        int attr;
        long firstCluster;
        long size;
        String name;
        String shortName;
    }

    private List<Entry> entries(Dir dir, Set<String> shorts) throws IOException {
        byte[] d = dir.read();
        List<Entry> out = new ArrayList<>();
        StringBuilder lfn = new StringBuilder();
        for (int i = 0; i * 32 < d.length; i++) {
            int o = i * 32;
            int b0 = d[o] & 0xFF;
            if (b0 == 0) break;
            if (b0 == 0xE5) {
                lfn.setLength(0);
                continue;
            }
            int attr = d[o + 11] & 0xFF;
            if (attr == 0x0F) {
                byte[] ch = new byte[26];
                System.arraycopy(d, o + 1, ch, 0, 10);
                System.arraycopy(d, o + 14, ch, 10, 12);
                System.arraycopy(d, o + 28, ch, 22, 4);
                String part = new String(ch, StandardCharsets.UTF_16LE);
                int z = part.indexOf('\0');
                if (z >= 0) part = part.substring(0, z);
                lfn.insert(0, part);
                continue;
            }
            if (shorts != null) shorts.add(new String(d, o, 11, StandardCharsets.US_ASCII));
            Entry e = new Entry();
            e.index = i;
            e.attr = attr;
            e.firstCluster = u16(d, o + 26) | (fat32 ? (long) u16(d, o + 20) << 16 : 0L);
            e.size = u32(d, o + 28);
            e.shortName = shortName(d, o);
            e.name = lfn.length() > 0 ? lfn.toString() : e.shortName;
            lfn.setLength(0);
            out.add(e);
        }
        return out;
    }

    private Entry find(Dir dir, String name) throws IOException {
        for (Entry e : entries(dir, null)) {
            if ((e.attr & 0x08) != 0) continue; // the volume label
            if (e.name.equalsIgnoreCase(name) || e.shortName.equalsIgnoreCase(name)) return e;
        }
        return null;
    }

    /** The folder at {@code path} ("" the top), or null when it isn't there */
    private Dir dir(String path) throws IOException {
        Dir d = root();
        if (path.isEmpty()) return d;
        for (String part : path.split("/")) {
            Entry e = find(d, part);
            if (e == null || (e.attr & 0x10) == 0) return null;
            d = e.firstCluster == 0 ? root() : new Dir(false, e.firstCluster);
        }
        return d;
    }

    // ---- reading ----------------------------------------------------------------------------

    /** The bytes of the file at {@code path} ("overlays/panel-4.dtbo"), or null when there is no such file */
    public byte[] read(String path) throws IOException {
        return read(path, Integer.MAX_VALUE - 8);
    }

    /**
     * The bytes of the file at {@code path}, or null when there is no such file; refused when its
     * entry says more than {@code most} bytes, or more than its own cluster chain holds, before
     * anything that size is made: a card's own entry can say anything
     */
    public byte[] read(String path, long most) throws IOException {
        int slash = path.lastIndexOf('/');
        Dir d = dir(slash < 0 ? "" : path.substring(0, slash));
        if (d == null) return null;
        Entry e = find(d, path.substring(slash + 1));
        if (e == null || (e.attr & 0x10) != 0) return null;
        if (e.size > Math.min(most, Integer.MAX_VALUE - 8)) throw bad("has a file too big to read");
        if (e.size == 0) return new byte[0];
        long clusters = (e.size + clusterBytes - 1) / clusterBytes;
        if (clusters > clusterCount) throw bad("has a file bigger than itself");
        // Only the clusters its size needs, and its chain must have them all
        List<Long> chain = new ArrayList<>();
        for (long cl = e.firstCluster; chain.size() < clusters; ) {
            if (cl < 2 || cl >= clusterCount + 2) throw bad("has a file shorter than its size");
            chain.add(cl);
            if (chain.size() == clusters) break;
            long n = next(cl);
            if (isEnd(n)) throw bad("has a file shorter than its size");
            cl = n;
        }
        byte[] out = new byte[(int) e.size];
        int pos = 0;
        for (long cl : chain) {
            int n = Math.min(clusterBytes, out.length - pos);
            f.seek(offsetOf(cl));
            f.readFully(out, pos, n);
            pos += n;
        }
        return out;
    }

    // ---- writing (FAT16) ----------------------------------------------------------------------

    private void writable() throws CoreException {
        if (fat32) throw bad("is FAT32, which this doesn't write");
    }

    private void zero(long cl) throws IOException {
        f.seek(offsetOf(cl));
        f.write(new byte[clusterBytes]);
    }

    private int clustersFor(long bytes) {
        return (int) ((bytes + clusterBytes - 1) / clusterBytes);
    }

    /** The data in new clusters: the first of them, or 0 for none */
    private long writeData(byte[] data) throws IOException {
        int n = clustersFor(data.length);
        if (n == 0) return 0;
        long[] cls = alloc(n);
        for (int i = 0; i < n; i++) {
            byte[] block = new byte[clusterBytes];
            System.arraycopy(data, i * clusterBytes, block, 0, Math.min(clusterBytes, data.length - i * clusterBytes));
            f.seek(offsetOf(cls[i]));
            f.write(block);
        }
        return cls[0];
    }

    /**
     * How many clusters putting these files in {@code folder} takes, less what the files there by
     * those names take now (written over), with the folder's own when it isn't there yet
     */
    public long clustersNeeded(String folder, List<String> names, List<byte[]> data) throws IOException {
        long need = 0;
        for (byte[] b : data) need += clustersFor(b.length);
        Dir d = dir(folder);
        if (d == null) {
            need += clustersFor((names.size() * 4L + 2) * 32) + 1;
        } else {
            for (String n : names) {
                Entry e = find(d, n);
                if (e != null && (e.attr & 0x10) == 0) need -= clustersFor(e.size);
            }
        }
        return Math.max(0, need);
    }

    /** The free space, in clusters */
    public long freeClusters() {
        return free();
    }

    public int clusterBytes() {
        return clusterBytes;
    }

    /**
     * {@code data} as the file {@code name} in {@code folder} ("" the top folder; one level
     * below it at most, made when it isn't there): a file there by that name is written over.
     */
    public void put(String folder, String name, byte[] data) throws IOException {
        writable();
        checkName(name);
        Dir d = folder.isEmpty() ? root() : dir(folder);
        if (d == null) {
            if (folder.contains("/")) throw bad("has no folder " + folder);
            checkName(folder);
            d = makeDir(folder);
        }
        Entry old = find(d, name);
        if (old != null && (old.attr & 0x10) != 0) throw bad("has a folder named " + name);
        if (old != null) freeChain(old.firstCluster);
        long first = writeData(data);
        if (old != null) {
            byte[] e = new byte[32];
            long at = d.offset(old.index);
            f.seek(at);
            f.readFully(e);
            put16(e, 26, (int) first);
            put16(e, 20, 0);
            put32(e, 28, data.length);
            stamp(e);
            f.seek(at);
            f.write(e);
            return;
        }
        Set<String> shorts = new HashSet<>();
        entries(d, shorts);
        byte[] short11 = shortFor(shorts, name, false);
        List<byte[]> es = entriesFor(name, short11, 0x20, first, data.length);
        int at = slots(d, es.size());
        for (int i = 0; i < es.size(); i++) {
            f.seek(d.offset(at + i));
            f.write(es.get(i));
        }
    }

    private Dir makeDir(String name) throws IOException {
        Dir top = root();
        long cl = alloc(1)[0];
        zero(cl);
        f.seek(offsetOf(cl));
        f.write(shortEntry(dotName("."), 0x10, cl, 0));
        f.write(shortEntry(dotName(".."), 0x10, 0, 0));
        Set<String> shorts = new HashSet<>();
        entries(top, shorts);
        List<byte[]> es = entriesFor(name, shortFor(shorts, name, true), 0x10, cl, 0);
        int at = slots(top, es.size());
        for (int i = 0; i < es.size(); i++) {
            f.seek(top.offset(at + i));
            f.write(es.get(i));
        }
        return new Dir(false, cl);
    }

    /** Where {@code count} free entries in a row are in a folder, made longer when it has to be */
    private int slots(Dir dir, int count) throws IOException {
        while (true) {
            byte[] d = dir.read();
            int end = dir.capacity();
            for (int i = 0; i < dir.capacity(); i++) {
                if ((d[i * 32] & 0xFF) == 0) {
                    end = i;
                    break;
                }
            }
            int run = 0;
            for (int i = 0; i < end; i++) {
                if ((d[i * 32] & 0xFF) == 0xE5) {
                    if (++run == count) return i - count + 1;
                } else {
                    run = 0;
                }
            }
            // After the end mark everything is free; keep one entry free behind them for the mark
            if (dir.capacity() - end > count) return end;
            dir.extend();
        }
    }

    /** Writes the FATs out, every copy, when they changed */
    public void flush() throws IOException {
        if (!dirty) return;
        for (int i = 0; i < nfats; i++) {
            f.seek(fatStart + (long) i * fatSectors * bps);
            f.write(fat);
        }
        dirty = false;
    }

    // ---- entries ----------------------------------------------------------------------------

    private static void checkName(String name) throws CoreException {
        if (name.isEmpty() || name.length() > 255 || name.endsWith(".") || name.endsWith(" ")) {
            throw bad("can't hold a file named " + name);
        }
        for (char c : name.toCharArray()) {
            if (c < 0x20 || "\"*/:<>?\\|".indexOf(c) >= 0) throw bad("can't hold a file named " + name);
        }
    }

    private static byte[] dotName(String dots) {
        byte[] n = new byte[11];
        Arrays.fill(n, (byte) ' ');
        for (int i = 0; i < dots.length(); i++) n[i] = '.';
        return n;
    }

    /** An 8.3 name for a long one, NAME~N.EXT, none of the folder's others */
    private static byte[] shortFor(Set<String> taken, String longName, boolean isDir) {
        String up = longName.toUpperCase(Locale.ROOT);
        String base = up, ext = "";
        int dot = up.lastIndexOf('.');
        if (!isDir && dot > 0) {
            base = up.substring(0, dot);
            ext = up.substring(dot + 1);
        }
        base = base.replaceAll("[^A-Z0-9]", "");
        ext = ext.replaceAll("[^A-Z0-9]", "");
        if (ext.length() > 3) ext = ext.substring(0, 3);
        if (base.isEmpty()) base = "FILE";
        for (int n = 1; ; n++) {
            String tail = "~" + n;
            String b = base.substring(0, Math.min(base.length(), 8 - tail.length())) + tail;
            byte[] cand = new byte[11];
            Arrays.fill(cand, (byte) ' ');
            for (int i = 0; i < b.length(); i++) cand[i] = (byte) b.charAt(i);
            for (int i = 0; i < ext.length(); i++) cand[8 + i] = (byte) ext.charAt(i);
            if (taken.add(new String(cand, StandardCharsets.US_ASCII))) return cand;
        }
    }

    private static byte checksum(byte[] n) {
        int sum = 0;
        for (int i = 0; i < 11; i++) sum = (((sum & 1) << 7) + (sum >> 1) + (n[i] & 0xFF)) & 0xFF;
        return (byte) sum;
    }

    /** 1980-01-01 00:00, the FAT's first day */
    private static void stamp(byte[] e) {
        put16(e, 14, 0);
        put16(e, 16, 0x21);
        put16(e, 18, 0x21);
        put16(e, 22, 0);
        put16(e, 24, 0x21);
    }

    private static byte[] shortEntry(byte[] name11, int attr, long first, long size) {
        byte[] e = new byte[32];
        System.arraycopy(name11, 0, e, 0, 11);
        e[11] = (byte) attr;
        stamp(e);
        put16(e, 26, (int) first);
        put32(e, 28, size);
        return e;
    }

    /** The long name's entries, last part first, then its short one */
    private static List<byte[]> entriesFor(String longName, byte[] short11, int attr, long first, long size) {
        List<byte[]> out = new ArrayList<>();
        byte sum = checksum(short11);
        char[] chars = longName.toCharArray();
        int parts = (chars.length + 12) / 13;
        int[] offs = {1, 3, 5, 7, 9, 14, 16, 18, 20, 22, 24, 28, 30};
        for (int p = parts; p >= 1; p--) {
            byte[] e = new byte[32];
            e[0] = (byte) (p == parts ? (p | 0x40) : p);
            e[11] = 0x0F;
            e[13] = sum;
            for (int k = 0; k < 13; k++) {
                int idx = (p - 1) * 13 + k;
                int v = idx < chars.length ? chars[idx] : (idx == chars.length ? 0x0000 : 0xFFFF);
                put16(e, offs[k], v);
            }
            out.add(e);
        }
        out.add(shortEntry(short11, attr, first, size));
        return out;
    }

    private static String shortName(byte[] d, int i) {
        String base = new String(d, i, 8, StandardCharsets.US_ASCII).trim();
        String ext = new String(d, i + 8, 3, StandardCharsets.US_ASCII).trim();
        return ext.isEmpty() ? base : base + "." + ext;
    }

    static int u16(byte[] b, int o) {
        return (b[o] & 0xFF) | (b[o + 1] & 0xFF) << 8;
    }

    static long u32(byte[] b, int o) {
        return (b[o] & 0xFFL) | (b[o + 1] & 0xFFL) << 8 | (b[o + 2] & 0xFFL) << 16 | (b[o + 3] & 0xFFL) << 24;
    }

    private static void put16(byte[] b, int o, int v) {
        b[o] = (byte) v;
        b[o + 1] = (byte) (v >>> 8);
    }

    private static void put32(byte[] b, int o, long v) {
        b[o] = (byte) v;
        b[o + 1] = (byte) (v >>> 8);
        b[o + 2] = (byte) (v >>> 16);
        b[o + 3] = (byte) (v >>> 24);
    }
}
