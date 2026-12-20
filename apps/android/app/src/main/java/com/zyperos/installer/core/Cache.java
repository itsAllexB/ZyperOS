package com.zyperos.installer.core;

import java.io.File;
import java.util.ArrayList;
import java.util.List;
import java.util.Set;

/**
 * What the app may delete from its cache of images (downloads, copies of the player's files,
 * unpacked boot partitions): nothing while a write is going on, since the writer reads the image
 * the whole time it writes and reads the card back; and never the image handed to the writer,
 * which a retry reads again. Decided inside the app only, by what the writer itself says.
 */
public final class Cache {
    private Cache() {
    }

    /** The files under {@code dir} to delete: none while {@code writing}, else every one but {@code keep} */
    public static List<File> deletable(File dir, Set<File> keep, boolean writing) {
        List<File> out = new ArrayList<>();
        if (writing) return out;
        walk(dir, keep, out);
        return out;
    }

    private static void walk(File dir, Set<File> keep, List<File> out) {
        File[] files = dir.listFiles();
        if (files == null) return;
        for (File f : files) {
            if (f.isDirectory()) walk(f, keep, out);
            else if (!keep.contains(f.getAbsoluteFile())) out.add(f);
        }
    }
}
