package com.zyperos.installer.core;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertNull;

import org.junit.Test;

public class SumsTest {
    private static final String A = "a".repeat(64);
    private static final String B = "B".repeat(64);

    @Test
    public void findsTheImagesSum() {
        String sums = A + "  ZyperOS-v1.1.1-pixel2.img.xz\n" + B + " *ZyperOS-v1.1.1-r36s.img.xz\n";
        assertEquals(A, Sums.sumFor(sums, "ZyperOS-v1.1.1-pixel2.img.xz"));
        assertEquals(B.toLowerCase(), Sums.sumFor(sums, "ZyperOS-v1.1.1-r36s.img.xz"));
        assertNull(Sums.sumFor(sums, "ZyperOS-v1.1.1-brick.img.xz"));
        assertNull(Sums.sumFor("abc  x.img\n", "x.img"));
    }
}
