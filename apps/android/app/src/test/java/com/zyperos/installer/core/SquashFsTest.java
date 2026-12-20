package com.zyperos.installer.core;

import static org.junit.Assert.assertArrayEquals;
import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertNull;
import static org.junit.Assert.assertThrows;
import static org.junit.Assert.assertTrue;
import static org.junit.Assert.fail;

import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.util.Arrays;
import java.util.List;
import org.junit.Test;

/** The desktop installer's squashfs.rs tests, on the same fixtures */
public class SquashFsTest {
    private static final List<String> LISTS = Arrays.asList("usr", "share", "zyperos", "closed");

    /** At an offset in a bigger image, as a partition is */
    private static List<SquashFs.File> read(byte[] fs, List<String> path, String suffix) throws IOException {
        byte[] image = new byte[(3 << 20) + fs.length + (1 << 20)];
        Arrays.fill(image, 0, 3 << 20, (byte) 0x5A);
        System.arraycopy(fs, 0, image, 3 << 20, fs.length);
        return SquashFs.filesIn(Repo.source(image), 3 << 20, fs.length + (1 << 20), path, suffix);
    }

    private static String text(SquashFs.File f) {
        return new String(f.bytes, StandardCharsets.UTF_8);
    }

    @Test
    public void readsTheListsAsTheImageHasThem() throws Exception {
        for (String f : new String[]{"v111.sqfs", "v111-nofrag.sqfs", "v111-plain.sqfs"}) {
            List<SquashFs.File> lists = read(Repo.squashfs(f), LISTS, ".list");
            assertEquals(f, 2, lists.size());
            assertEquals(f, "pvr-ge8300.list", lists.get(0).name);
            assertEquals(f, "xr829-firmware.list", lists.get(1).name);
            assertEquals(f, 2387, lists.get(0).bytes.length);
            assertEquals(f, 1027, lists.get(1).bytes.length);
            assertTrue(f, text(lists.get(0)).startsWith("8984 09aad21b26c0fefe-libEGL.so 09aad21b26c0fefe35cc"));
            assertTrue(f, text(lists.get(1)).endsWith("/board/allwinner/a133/fsoverlay/lib/firmware/fw_xr829.bin\n"));
        }
        List<SquashFs.File> old = read(Repo.squashfs("v110.sqfs"), LISTS, ".list");
        assertEquals("xr829-firmware.list", old.get(1).name);
        assertEquals("2184 boot_xr829.bin\n174624 fw_xr829.bin\n744 sdd_xr829.bin\n312944 fw_xr829_bt.bin\n", text(old.get(1)));
    }

    @Test
    public void aFileOverSeveralBlocksAndABigFolder() throws Exception {
        StringBuilder want = new StringBuilder();
        for (int i = 0; i < 400; i++) want.append(String.format("line %04d of a file over several blocks\n", i));
        for (String f : new String[]{"v111.sqfs", "v111-nofrag.sqfs", "v111-plain.sqfs"}) {
            List<SquashFs.File> got = read(Repo.squashfs(f), Arrays.asList("usr", "bin"), ".txt");
            assertEquals(f, 1, got.size());
            assertEquals(f, "big.txt", got.get(0).name);
            assertEquals(f, want.toString(), text(got.get(0)));
            List<SquashFs.File> filler = read(Repo.squashfs(f), Arrays.asList("usr", "lib", "filler"), "");
            assertEquals(f, 700, filler.size());
            assertEquals(f, "f699", filler.get(699).name);
            assertEquals(f, "filler 699\n", text(filler.get(699)));
        }
    }

    @Test
    public void noFolderIsNull() throws Exception {
        assertNull(read(Repo.squashfs("v105.sqfs"), LISTS, ".list"));
        assertNull(read(Repo.squashfs("v111.sqfs"), Arrays.asList("usr", "nothing"), ""));
        CoreException e = assertThrows(CoreException.class,
                () -> read(Repo.squashfs("v111.sqfs"), Arrays.asList("etc", "zyperos", "system", "x"), ""));
        assertTrue(e.getMessage(), e.getMessage().contains("isn't a folder"));
    }

    @Test
    public void saysWhatItCannotRead() throws Exception {
        CoreException e = assertThrows(CoreException.class, () -> read(Repo.squashfs("v111-gzip.sqfs"), LISTS, ".list"));
        assertTrue(e.getMessage(), e.getMessage().contains("gzip, not LZ4"));
        e = assertThrows(CoreException.class, () -> read(new byte[4096], LISTS, ".list"));
        assertTrue(e.getMessage(), e.getMessage().contains("no squashfs"));
        byte[] fs = Repo.squashfs("v111.sqfs");
        // Bigger than its partition, as an image cut short would be
        e = assertThrows(CoreException.class, () -> SquashFs.filesIn(Repo.source(fs), 0, fs.length - 1, LISTS, ".list"));
        assertTrue(e.getMessage(), e.getMessage().contains("bigger than its partition"));
        // An image that ends inside it
        byte[] cut = Arrays.copyOf(fs, fs.length - 100);
        IOException io = assertThrows(IOException.class, () -> SquashFs.filesIn(Repo.source(cut), 0, fs.length, LISTS, ".list"));
        assertTrue(io.getMessage(), io.getMessage().contains("ended early"));
    }

    @Test
    public void anyDamageIsAnErrorNeverACrash() throws Exception {
        // Every byte of the superblock, and every 5th of the tables, changed in turn: some still
        // read (a time, a name's case), none throws anything but an IOException
        byte[] fs = Repo.squashfs("v111.sqfs");
        long tables = SquashFs.superblock(Arrays.copyOf(fs, 96), fs.length).inodeTable;
        for (int at = 0; at < fs.length; at = at < 96 ? at + 1 : (at < tables ? (int) tables : at + 5)) {
            for (int x : new int[]{0x01, 0xFF}) {
                byte[] damaged = fs.clone();
                damaged[at] ^= (byte) x;
                try {
                    SquashFs.filesIn(Repo.source(damaged), 0, fs.length, LISTS, ".list");
                } catch (IOException expected) {
                    // an error the screen can say
                } catch (RuntimeException | OutOfMemoryError e) {
                    fail("byte " + at + " ^ " + x + ": " + e);
                }
            }
        }
    }

    @Test
    public void lz4Blocks() throws Exception {
        // Literals alone
        assertArrayEquals("abc".getBytes(), SquashFs.lz4(new byte[]{0x30, 'a', 'b', 'c'}, 16));
        // "ab" then a match 2 back for 6: it overlaps what it copies
        assertArrayEquals("abababab".getBytes(), SquashFs.lz4(new byte[]{0x22, 'a', 'b', 2, 0, 0x00}, 16));
        // Long lengths: 15 + 255 + 3 literals
        byte[] src = new byte[3 + 273];
        src[0] = (byte) 0xF0;
        src[1] = (byte) 255;
        src[2] = 3;
        Arrays.fill(src, 3, src.length, (byte) 'x');
        byte[] want = new byte[273];
        Arrays.fill(want, (byte) 'x');
        assertArrayEquals(want, SquashFs.lz4(src, 300));
        // Back before the start, back 0, more than allowed, cut short
        for (byte[] bad : new byte[][]{{0x12, 'a', 2, 0, 0x00}, {0x12, 'a', 0, 0, 0x00}, {0x50, 'a'}, {}}) {
            assertThrows(CoreException.class, () -> SquashFs.lz4(bad, 16));
        }
        assertThrows(CoreException.class, () -> SquashFs.lz4(new byte[]{0x30, 'a', 'b', 'c'}, 2));
    }
}
