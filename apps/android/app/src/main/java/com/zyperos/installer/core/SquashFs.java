package com.zyperos.installer.core;

import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;
import java.util.Map;
import java.util.TreeMap;

/**
 * A squashfs's files, read from a card image: its system, for the lists of the closed files it
 * checks the card against at every start. The desktop installer's squashfs.rs, the same reader:
 * a squashfs keeps its tables after its files' bytes, so a first read takes the superblock and
 * the tables, which say where each file's bytes are, and a second, only as far as the last of
 * them, takes those. Only what that needs: squashfs 4.0, its blocks LZ4 (as Buildroot makes the
 * Brick's root) or not compressed, folders and regular files by name. An image is a file from
 * anywhere, so every number in it is checked before it is used.
 */
public final class SquashFs {
    private SquashFs() {
    }

    /** "hsqs", a squashfs's first four bytes */
    private static final long MAGIC = 0x73717368L;
    private static final int LZ4 = 5;
    /** A metadata block, unpacked, is at most this */
    private static final int METADATA = 8192;
    /** A system's tables are about 150 KB on the Brick's root; more than this is not one */
    private static final long MAX_TABLES = 64L << 20;
    /** A file read whole: a list is a few KB */
    private static final long MAX_FILE = 1L << 20;
    /** All the files read from one folder */
    private static final long MAX_TOTAL = 16L << 20;
    /** A regular file with no tail in a fragment */
    private static final long NO_FRAGMENT = 0xFFFFFFFFL;
    /** A data block's or fragment's size word: stored as it is */
    private static final long STORED = 1L << 24;
    /** A metadata block's header: stored as it is */
    private static final int STORED_META = 0x8000;

    /** A file read from it: its name in its folder and its bytes */
    public static final class File {
        public final String name;
        public final byte[] bytes;

        File(String name, byte[] bytes) {
            this.name = name;
            this.bytes = bytes;
        }
    }

    /** Folder names with "/" between them, for what an error says (String.join is Android 8's) */
    private static String joined(List<String> parts) {
        StringBuilder b = new StringBuilder();
        for (String p : parts) {
            if (b.length() > 0) b.append('/');
            b.append(p);
        }
        return b.toString();
    }

    static CoreException bad(String what) {
        return new CoreException(CoreException.Kind.IMAGE,
                "The image's system isn't a squashfs this installer can read (" + what + ").");
    }

    private static int u16(byte[] b, long at) throws CoreException {
        if (at < 0 || at + 2 > b.length) throw bad("a table ends early");
        int i = (int) at;
        return (b[i] & 0xFF) | (b[i + 1] & 0xFF) << 8;
    }

    private static long u32(byte[] b, long at) throws CoreException {
        if (at < 0 || at + 4 > b.length) throw bad("a table ends early");
        int i = (int) at;
        return (b[i] & 0xFFL) | (b[i + 1] & 0xFFL) << 8 | (b[i + 2] & 0xFFL) << 16 | (b[i + 3] & 0xFFL) << 24;
    }

    /** A u64 that fits a signed long: the bigger ones are no squashfs's */
    private static long u64(byte[] b, long at) throws CoreException {
        long v = u32(b, at) | u32(b, at + 4) << 32;
        if (v < 0) throw bad("a number out of range");
        return v;
    }

    /** The superblock's numbers this reads by; positions are from the squashfs's first byte */
    static final class Super {
        long blockSize, fragments, root, bytesUsed, inodeTable, dirTable, fragmentTable;
        int compression;
    }

    /** The superblock, its first 96 bytes, of a squashfs {@code len} bytes long at most */
    static Super superblock(byte[] b, long len) throws CoreException {
        if (u32(b, 0) != MAGIC) throw bad("no squashfs at the start of its partition");
        if (u16(b, 28) != 4 || u16(b, 30) != 0) throw bad("not squashfs 4.0");
        Super s = new Super();
        s.blockSize = u32(b, 12);
        if (Long.bitCount(s.blockSize) != 1 || s.blockSize < 4096 || s.blockSize > (1 << 20)
                || u16(b, 22) != Long.numberOfTrailingZeros(s.blockSize)) {
            throw bad("its block size");
        }
        s.fragments = u32(b, 16);
        s.compression = u16(b, 20);
        s.root = u64(b, 32);
        s.bytesUsed = u64(b, 40);
        s.inodeTable = u64(b, 64);
        s.dirTable = u64(b, 72);
        s.fragmentTable = u64(b, 80);
        if (s.bytesUsed > len) throw bad("it is bigger than its partition");
        if (!(96 <= s.inodeTable && s.inodeTable < s.dirTable && s.dirTable < s.bytesUsed)) {
            throw bad("where its tables are");
        }
        if (s.bytesUsed - s.inodeTable > MAX_TABLES) throw bad("its tables are too big");
        if (s.fragments > 0) {
            long index = ((s.fragments + 511) / 512) * 8;
            if (s.fragmentTable < s.dirTable || s.fragmentTable + index > s.bytesUsed) {
                throw bad("where its fragment table is");
            }
        }
        return s;
    }

    /** An LZ4 block, no frame around it, as squashfs's LZ4 writes each block: at most {@code max} bytes unpacked */
    static byte[] lz4(byte[] src, int max) throws CoreException {
        byte[] out = new byte[max];
        int o = 0;
        int i = 0;
        while (true) {
            if (i >= src.length) throw bad("a block doesn't unpack");
            int token = src[i++] & 0xFF;
            int lit = token >>> 4;
            if (lit == 15) {
                while (true) {
                    if (i >= src.length) throw bad("a block doesn't unpack");
                    int b = src[i++] & 0xFF;
                    lit += b;
                    if (b != 255) break;
                }
            }
            if (lit > src.length - i || lit > max - o) throw bad("a block doesn't unpack");
            System.arraycopy(src, i, out, o, lit);
            i += lit;
            o += lit;
            // The last sequence is literals alone
            if (i == src.length) return Arrays.copyOf(out, o);
            if (i + 2 > src.length) throw bad("a block doesn't unpack");
            int back = (src[i] & 0xFF) | (src[i + 1] & 0xFF) << 8;
            i += 2;
            if (back == 0 || back > o) throw bad("a block doesn't unpack");
            int len = token & 15;
            if (len == 15) {
                while (true) {
                    if (i >= src.length) throw bad("a block doesn't unpack");
                    int b = src[i++] & 0xFF;
                    len += b;
                    if (b != 255) break;
                }
            }
            len += 4;
            if (len > max - o) throw bad("a block doesn't unpack");
            // Byte by byte: a match may overlap what it copies
            int from = o - back;
            for (int k = 0; k < len; k++) out[o++] = out[from + k];
        }
    }

    /** The tables, from the inode table to the end, and the superblock */
    static final class Tables {
        final Super s;
        final byte[] bytes;

        Tables(Super s, byte[] bytes) {
            this.s = s;
            this.bytes = bytes;
        }

        byte[] unpack(byte[] raw, int max) throws CoreException {
            if (s.compression != LZ4) {
                String[] names = {"unknown", "gzip", "lzma", "lzo", "xz", "lz4", "zstd"};
                String name = s.compression < names.length ? names[s.compression] : "unknown";
                throw bad(name + ", not LZ4");
            }
            return lz4(raw, max);
        }

        /** {@code len} bytes of the metadata that starts in the block at {@code at}, from {@code offset} in it unpacked, across the blocks after it as needed */
        byte[] meta(long at, int offset, int len) throws CoreException {
            long p = at - s.inodeTable;
            if (at < s.inodeTable || p >= bytes.length) throw bad("a reference outside its tables");
            int pos = (int) p;
            ByteArrayOutputStream out = new ByteArrayOutputStream();
            while (out.size() < offset + len) {
                int head = u16(bytes, pos);
                int size = head & ~STORED_META;
                if (size == 0 || size > METADATA || pos + 2 + size > bytes.length) throw bad("a table's block");
                byte[] raw = Arrays.copyOfRange(bytes, pos + 2, pos + 2 + size);
                byte[] got = (head & STORED_META) != 0 ? raw : unpack(raw, METADATA);
                out.write(got, 0, got.length);
                pos += 2 + size;
            }
            return Arrays.copyOfRange(out.toByteArray(), offset, offset + len);
        }

        /** An inode, as much of it as this reads: a folder's place, a file's, or null for any other */
        Object inode(long reference) throws CoreException {
            long at = s.inodeTable + (reference >>> 16);
            int off = (int) (reference & 0xFFFF);
            if (off >= METADATA || at >= s.dirTable) throw bad("an inode outside the inode table");
            int kind = u16(meta(at, off, 16), 0);
            if (kind == 1) {
                byte[] d = meta(at, off, 32);
                return new Dir(u32(d, 16), u16(d, 26), u16(d, 24));
            }
            if (kind == 8) {
                byte[] d = meta(at, off, 40);
                return new Dir(u32(d, 24), u16(d, 34), u32(d, 20));
            }
            if (kind == 2 || kind == 9) {
                int head = kind == 2 ? 32 : 56;
                byte[] d = meta(at, off, head);
                long start, fragment, fragOffset, size;
                if (kind == 2) {
                    start = u32(d, 16);
                    fragment = u32(d, 20);
                    fragOffset = u32(d, 24);
                    size = u32(d, 28);
                } else {
                    start = u64(d, 16);
                    size = u64(d, 24);
                    fragment = u32(d, 44);
                    fragOffset = u32(d, 48);
                }
                if (size > MAX_FILE) return null;
                long bs = s.blockSize;
                int count = (int) (fragment == NO_FRAGMENT ? (size + bs - 1) / bs : size / bs);
                byte[] words = meta(at, off + head, count * 4);
                long[] blocks = new long[count];
                for (int k = 0; k < count; k++) blocks[k] = u32(words, k * 4L);
                return new Place(size, start, blocks, fragment == NO_FRAGMENT ? -1 : fragment, fragOffset);
            }
            return null;
        }

        /** A folder's names, each with its inode's reference */
        List<Entry> entries(Dir dir) throws CoreException {
            if (dir.size < 3 || dir.size - 3 > MAX_TABLES) throw bad("a folder's size");
            int len = (int) (dir.size - 3);
            List<Entry> out = new ArrayList<>();
            if (len == 0) return out;
            if (dir.offset >= METADATA) throw bad("a folder's listing");
            byte[] data = meta(s.dirTable + dir.block, dir.offset, len);
            int p = 0;
            // Runs of names whose inodes share a metadata block: a header, then each name's
            // offset in that block, its type and its name
            while (p < data.length) {
                long count = u32(data, p) + 1;
                long start = u32(data, p + 4);
                p += 12;
                if (count > 256) throw bad("a folder's listing");
                for (int k = 0; k < count; k++) {
                    int offset = u16(data, p);
                    int nameLen = u16(data, p + 6) + 1;
                    if (p + 8 + nameLen > data.length) throw bad("a folder's listing");
                    out.add(new Entry(Arrays.copyOfRange(data, p + 8, p + 8 + nameLen), (start << 16) | offset));
                    p += 8 + nameLen;
                }
            }
            return out;
        }

        /** The folder at {@code path} from the root: its entries, or null when a name on the way isn't there */
        List<Entry> folder(List<String> path) throws CoreException {
            long reference = s.root;
            for (int i = 0; i < path.size(); i++) {
                Object node = inode(reference);
                if (!(node instanceof Dir)) throw bad("/" + joined(path.subList(0, i)) + " isn't a folder");
                byte[] want = path.get(i).getBytes(StandardCharsets.UTF_8);
                Entry found = null;
                for (Entry e : entries((Dir) node)) {
                    if (Arrays.equals(e.name, want)) {
                        found = e;
                        break;
                    }
                }
                if (found == null) return null;
                reference = found.reference;
            }
            Object node = inode(reference);
            if (!(node instanceof Dir)) throw bad("/" + joined(path) + " isn't a folder");
            return entries((Dir) node);
        }

        /** The fragment {@code index}: where it starts, and its size word */
        long[] fragment(long index) throws CoreException {
            if (index >= s.fragments) throw bad("a fragment that isn't in its table");
            long at = (s.fragmentTable - s.inodeTable) + (index / 512) * 8;
            long block = u64(bytes, at);
            byte[] e = meta(block, (int) (index % 512) * 16, 16);
            return new long[]{u64(e, 0), u32(e, 8)};
        }
    }

    static final class Dir {
        final long block;
        final int offset;
        final long size;

        Dir(long block, int offset, long size) {
            this.block = block;
            this.offset = offset;
            this.size = size;
        }
    }

    /** Where a regular file's bytes are: its blocks one after the other from start, each its size word, then its tail in a fragment */
    static final class Place {
        final long size, start, fragment, fragOffset;
        final long[] blocks;

        Place(long size, long start, long[] blocks, long fragment, long fragOffset) {
            this.size = size;
            this.start = start;
            this.blocks = blocks;
            this.fragment = fragment;
            this.fragOffset = fragOffset;
        }
    }

    static final class Entry {
        final byte[] name;
        final long reference;

        Entry(byte[] name, long reference) {
            this.name = name;
            this.reference = reference;
        }
    }

    /**
     * The files in the folder at {@code path} whose names end with {@code suffix}, each with its
     * bytes, in the folder's order; null when there is no such folder. The squashfs is at byte
     * {@code at} of the image, and {@code len} bytes at most (its partition's).
     */
    public static List<File> filesIn(ImageSource image, long at, long len, List<String> path, String suffix)
            throws IOException {
        // The first read: the superblock, then the tables at the end
        Tables t;
        try (InputStream in = image.openAt(at)) {
            Super s = superblock(ImageSource.readFully(in, 96), len);
            ImageSource.skipFully(in, s.inodeTable - 96);
            t = new Tables(s, ImageSource.readFully(in, (int) (s.bytesUsed - s.inodeTable)));
        }

        List<Entry> entries = t.folder(path);
        if (entries == null) return null;
        List<String> names = new ArrayList<>();
        List<Place> places = new ArrayList<>();
        long total = 0;
        byte[] want = suffix.getBytes(StandardCharsets.UTF_8);
        for (Entry e : entries) {
            if (e.name.length < want.length
                    || !Arrays.equals(Arrays.copyOfRange(e.name, e.name.length - want.length, e.name.length), want)) {
                continue;
            }
            String name = new String(e.name, StandardCharsets.UTF_8);
            Object node = t.inode(e.reference);
            if (!(node instanceof Place)) throw bad("/" + joined(path) + "/" + name + " isn't a file this installer can read");
            Place p = (Place) node;
            total += p.size;
            if (total > MAX_TOTAL) throw bad("its files are too big");
            names.add(name);
            places.add(p);
        }

        // Where each one's bytes are: its blocks, and its fragment's block
        TreeMap<Long, Long> wanted = new TreeMap<>();
        List<long[]> fragments = new ArrayList<>();
        for (Place p : places) {
            long start = p.start;
            for (long word : p.blocks) {
                long size = word & (STORED - 1);
                if (size > 0) wanted.put(start, size);
                start += size;
                if (start < 0) throw bad("a block outside its data");
            }
            long[] f = null;
            if (p.fragment >= 0) {
                f = t.fragment(p.fragment);
                wanted.put(f[0], f[1] & (STORED - 1));
            }
            fragments.add(f);
        }
        for (Map.Entry<Long, Long> w : wanted.entrySet()) {
            long start = w.getKey(), size = w.getValue();
            if (size == 0 || size > t.s.blockSize || start < 96 || start + size > t.s.inodeTable) {
                throw bad("a block outside its data");
            }
        }

        // The second read, as far as the last of them
        TreeMap<Long, byte[]> raw = new TreeMap<>();
        if (!wanted.isEmpty()) {
            long first = wanted.firstKey();
            try (InputStream in = image.openAt(at + first)) {
                long pos = first;
                for (Map.Entry<Long, Long> w : wanted.entrySet()) {
                    long start = w.getKey();
                    // Two blocks never overlap
                    if (start < pos) throw bad("blocks that overlap");
                    ImageSource.skipFully(in, start - pos);
                    raw.put(start, ImageSource.readFully(in, (int) (long) w.getValue()));
                    pos = start + w.getValue();
                }
            }
        }

        // Each file's bytes: its blocks unpacked, then its tail from its fragment
        List<File> out = new ArrayList<>();
        for (int i = 0; i < places.size(); i++) {
            Place p = places.get(i);
            String name = names.get(i);
            ByteArrayOutputStream bytes = new ByteArrayOutputStream();
            long start = p.start;
            for (long word : p.blocks) {
                long want2 = Math.min(p.size - bytes.size(), t.s.blockSize);
                byte[] block = blockOf(t, raw, start, word, want2);
                if (block.length != want2) throw bad(name + "'s blocks");
                bytes.write(block, 0, block.length);
                start += word & (STORED - 1);
            }
            long[] f = fragments.get(i);
            if (f != null) {
                long tail = p.size - bytes.size();
                byte[] block = blockOf(t, raw, f[0], f[1], 0);
                if (p.fragOffset + tail > block.length) throw bad(name + "'s fragment");
                bytes.write(block, (int) p.fragOffset, (int) tail);
            }
            if (bytes.size() != p.size) throw bad(name + "'s size");
            out.add(new File(name, bytes.toByteArray()));
        }
        return out;
    }

    private static byte[] blockOf(Tables t, Map<Long, byte[]> raw, long start, long word, long want) throws CoreException {
        long size = word & (STORED - 1);
        if (size == 0) return new byte[(int) want];
        byte[] stored = raw.get(start);
        if (stored == null) throw bad("a block outside its data");
        return (word & STORED) != 0 ? stored : t.unpack(stored, (int) t.s.blockSize);
    }
}
