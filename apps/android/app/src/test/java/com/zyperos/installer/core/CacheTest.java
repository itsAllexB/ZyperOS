package com.zyperos.installer.core;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertTrue;

import java.io.File;
import java.nio.file.Files;
import java.util.Arrays;
import java.util.HashSet;
import java.util.List;
import org.junit.Test;

/** The image a write reads, and every image while a write goes on, is never deleted */
public class CacheTest {
    @Test
    public void keepsWhatTheWriterReads() throws Exception {
        File dir = Files.createTempDirectory("zyperos-cache").toFile();
        File images = new File(dir, "images");
        assertTrue(images.mkdirs());
        File served = new File(images, "ZyperOS-v1.1.1-brick.img.xz");
        File head = new File(dir, "head-1.img");
        File old = new File(dir, "head-0.img");
        File copy = new File(images, "picked.img.xz");
        for (File f : new File[]{served, head, old, copy}) Files.write(f.toPath(), new byte[]{1});
        HashSet<File> keep = new HashSet<>(Arrays.asList(served.getAbsoluteFile(), head.getAbsoluteFile()));

        // A write going on: nothing, whatever is kept
        assertEquals(0, Cache.deletable(dir, keep, true).size());
        assertEquals(0, Cache.deletable(dir, new HashSet<>(), true).size());
        // No write: every image but the one handed to the writer
        List<File> gone = Cache.deletable(dir, keep, false);
        assertEquals(new HashSet<>(Arrays.asList(old, copy)), new HashSet<>(gone));
        // Nothing handed to the writer any more (a card written and read back): all of them
        assertEquals(4, Cache.deletable(dir, new HashSet<>(), false).size());
    }
}
