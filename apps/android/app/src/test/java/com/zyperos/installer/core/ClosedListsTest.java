package com.zyperos.installer.core;

import static org.junit.Assert.assertArrayEquals;
import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertThrows;
import static org.junit.Assert.assertTrue;

import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;
import org.junit.Test;

/** The desktop installer's closed.rs tests of the lists, on the same fixtures */
public class ClosedListsTest {
    private static final String SDK =
            "https://raw.githubusercontent.com/CrealityTech/sonic_pad_os/7f37a7fbf4ad59907034715e3d967b9177de1cd4/";

    /** An image whose second partition is the squashfs {@code root}, as the Brick's has it: a table, its boot partition, its system */
    static byte[] imageWith(byte[] root) {
        int bootAt = 1 << 20, bootLen = 1 << 20;
        int rootAt = bootAt + bootLen;
        int rootLen = ((root.length + 511) / 512) * 512 + (1 << 20);
        byte[] image = new byte[rootAt + rootLen + (1 << 20)];
        System.arraycopy(root, 0, image, rootAt, root.length);
        UpdatePlannerTest.mbr(image, new long[][]{{0x0C, bootAt / 512, bootLen / 512}, {0x83, rootAt / 512, rootLen / 512}});
        return image;
    }

    private static List<ClosedLists.ClosedFile> lists111() throws Exception {
        byte[] fs = Repo.squashfs("v111.sqfs");
        List<SquashFs.File> lists = SquashFs.filesIn(Repo.source(fs), 0, fs.length,
                Arrays.asList("usr", "share", "zyperos", "closed"), ".list");
        List<ClosedLists.ClosedFile> all = new ArrayList<>();
        InstallerData.Closed rules = Repo.data().closed;
        for (SquashFs.File f : lists) all.addAll(ClosedLists.parseList(new String(f.bytes, StandardCharsets.UTF_8), rules));
        return all;
    }

    @Test
    public void readsAListAs111HasIt() throws Exception {
        List<ClosedLists.ClosedFile> all = lists111();
        assertEquals(13, all.size());
        ClosedLists.ClosedFile egl = all.get(0);
        assertEquals(8984, egl.size);
        assertEquals("09aad21b26c0fefe-libEGL.so", egl.name);
        assertEquals(SDK + "package/libs/libgpu/ge8300/fbdev/glibc/lib64/libEGL.so", egl.url);
        // The Wi-Fi firmware is TrimUI's own (XR_C09.08.52.73), from Knulli's copy
        ClosedLists.ClosedFile wifi = null;
        for (ClosedLists.ClosedFile f : all) if (f.name.equals("f702cd028538830b-fw_xr829.bin")) wifi = f;
        assertEquals(175384, wifi.size);
        assertEquals("f702cd028538830b8c197c90efd76f6de278a04caec8d626d6625d32ab0669e4", wifi.sha256);
        assertEquals("https://raw.githubusercontent.com/knulli-cfw/knulli-linux/7dabcbbfaa93512530e99a130e40ab1e4166987a/board/allwinner/a133/fsoverlay/lib/firmware/fw_xr829.bin", wifi.url);
        assertEquals("raw.githubusercontent.com", wifi.host());
    }

    @Test
    public void readsAListFromBeforeSums() throws Exception {
        // 1.0.6 to 1.1.0: the size and the file's own name, which is its name on the card; the
        // sum and URL are those that image was built against
        List<ClosedLists.ClosedFile> all = ClosedLists.parseList(
                "2184 boot_xr829.bin\n174624 fw_xr829.bin\n\n118784 rgx.fw.22.102.54.38\n", Repo.data().closed);
        assertEquals(3, all.size());
        ClosedLists.ClosedFile wifi = all.get(1);
        assertEquals("fw_xr829.bin", wifi.name);
        assertEquals(174624, wifi.size);
        // The Sonic Pad SDK's own Wi-Fi firmware, not TrimUI's
        assertEquals("223d69bc853e38dfd99b5094debd73f70b5d431a6d26c7be08e7003ad86f6e2d", wifi.sha256);
        assertEquals(SDK + "package/firmware/linux-firmware/xr829/fw_xr829.bin", wifi.url);
        assertEquals(SDK + "package/libs/libgpu/ge8300/fbdev/glibc/lib64/firmware/rgx.fw.22.102.54.38", all.get(2).url);
    }

    @Test
    public void refusesALineItCannotTrust() throws Exception {
        InstallerData.Closed rules = Repo.data().closed;
        String sum = "09aad21b26c0fefe35cc010739a46822e1722fc31091cd87a51cd7ef3c688ca3";
        ClosedLists.parseList("8984 09aad21b26c0fefe-libEGL.so " + sum + " https://example.org/libEGL.so", rules);
        for (String line : new String[]{
                "8984 ../libEGL.so " + sum + " https://example.org/x",
                "8984 a/libEGL.so " + sum + " https://example.org/x",
                "8984 .hidden " + sum + " https://example.org/x",
                "8984 libEGL.so " + sum.substring(0, 63) + " https://example.org/x",
                "8984 libEGL.so " + sum.toUpperCase() + " https://example.org/x",
                "8984 libEGL.so " + sum + " http://example.org/x",
                "0 libEGL.so " + sum + " https://example.org/x",
                "+8984 libEGL.so " + sum + " https://example.org/x",
                (rules.maxBytes + 1) + " libEGL.so " + sum + " https://example.org/x",
                "8984 libEGL.so " + sum,
                "8984",
                // A file an image from before sums names, which none did
                "8984 libGL.so",
        }) {
            CoreException e = assertThrows(line, CoreException.class, () -> ClosedLists.parseList(line, rules));
            assertEquals(line, CoreException.Kind.CLOSED_LIST, e.kind);
        }
    }

    @Test
    public void theImageSaysWhatItNeeds() throws Exception {
        InstallerData data = Repo.data();
        List<ClosedLists.ClosedFile> now = ClosedLists.ofImage(Repo.source(imageWith(Repo.squashfs("v111.sqfs"))), data);
        assertEquals(13, now.size());
        for (ClosedLists.ClosedFile f : now) assertEquals(f.name.substring(0, 16), f.sha256.substring(0, 16));
        List<ClosedLists.ClosedFile> old = ClosedLists.ofImage(Repo.source(imageWith(Repo.squashfs("v110.sqfs"))), data);
        assertEquals(13, old.size());
        boolean sdkWifi = false;
        for (ClosedLists.ClosedFile f : old) sdkWifi |= f.name.equals("fw_xr829.bin") && f.size == 174624;
        assertTrue(sdkWifi);
        // From before the lists: the image carries its own copies
        assertEquals(0, ClosedLists.ofImage(Repo.source(imageWith(Repo.squashfs("v105.sqfs"))), data).size());
        // An image whose files are other than any release's so far: its own, by its own names
        List<ClosedLists.ClosedFile> future = ClosedLists.ofImage(Repo.source(imageWith(Repo.squashfs("future.sqfs"))), data);
        String[][] want = {{"libEGL.so", "egl, a later build"}, {"rgx.fw.22.102.54.38", "gpu firmware, a later one"},
                {"fw_xr829.bin", "wifi firmware, a later one"}};
        assertEquals(want.length, future.size());
        for (int i = 0; i < want.length; i++) {
            byte[] bytes = want[i][1].getBytes(StandardCharsets.UTF_8);
            String sum = ClosedLists.sha256(bytes);
            ClosedLists.ClosedFile f = future.get(i);
            assertEquals(sum.substring(0, 16) + "-" + want[i][0], f.name);
            assertEquals(bytes.length, f.size);
            assertEquals(sum, f.sha256);
            assertEquals("https://example.invalid/closed/" + want[i][0], f.url);
            assertArrayEquals(bytes, ClosedLists.check(f, bytes));
        }
        // No system partition
        byte[] one = imageWith(new byte[0]);
        UpdatePlannerTest.mbr(one, new long[][]{{0x0C, 2048, 16384}});
        CoreException e = assertThrows(CoreException.class, () -> ClosedLists.ofImage(Repo.source(one), data));
        assertTrue(e.getMessage(), e.getMessage().contains("no system partition"));
    }

    @Test
    public void aFileThatIsNotTheListsIsRefused() throws Exception {
        ClosedLists.ClosedFile egl = lists111().get(0);
        CoreException e = assertThrows(CoreException.class, () -> ClosedLists.check(egl, new byte[(int) egl.size]));
        assertEquals(CoreException.Kind.CLOSED_WRONG, e.kind);
        assertTrue(e.getMessage(), e.getMessage().contains("raw.githubusercontent.com"));
    }

    @Test
    public void twoFilesByOneNameAreRefused() throws Exception {
        String sum = "09aad21b26c0fefe35cc010739a46822e1722fc31091cd87a51cd7ef3c688ca3";
        SquashFs.File a = new SquashFs.File("a.list", ("8984 x.so " + sum + " https://example.org/a\n").getBytes());
        SquashFs.File b = new SquashFs.File("b.list", ("8984 x.so " + sum + " https://example.org/b\n").getBytes());
        assertEquals(1, ClosedLists.merge(Arrays.asList(a, a), Repo.data().closed).size());
        assertThrows(CoreException.class, () -> ClosedLists.merge(Arrays.asList(a, b), Repo.data().closed));
    }
}
