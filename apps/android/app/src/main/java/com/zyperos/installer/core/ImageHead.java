package com.zyperos.installer.core;

import java.io.IOException;
import java.io.InputStream;
import java.util.ArrayList;
import java.util.Collections;
import java.util.List;

/** What a card image's first bytes say: which handheld it is for, and where its boot partition is. */
public final class ImageHead {
    private ImageHead() {
    }

    /** Past the first 512 MB is not where a boot partition is */
    private static final long BOOT_WITHIN = 512L << 20;

    /** The image's first {@link UpdatePlanner#HEAD} bytes: its partition table */
    public static byte[] head(ImageSource image) throws IOException {
        try (InputStream in = image.openAt(0)) {
            return ImageSource.readFully(in, UpdatePlanner.HEAD);
        }
    }

    /**
     * The handheld a card image is for, from its boot partition's label (each handheld's
     * boot_label), or null for an image with none of them, which is not ZyperOS's. Reads only as
     * far as that partition's first sector, as the desktop installer's image.rs device_of does.
     */
    public static InstallerData.Handheld deviceOf(ImageSource image, InstallerData data) throws IOException {
        List<UpdatePlanner.Partition> table = UpdatePlanner.table(head(image));
        if (table == null) return null;
        List<Long> starts = new ArrayList<>();
        for (UpdatePlanner.Partition p : table) if (p != null) starts.add(p.start * UpdatePlanner.SECTOR);
        Collections.sort(starts);
        for (long start : starts) {
            if (start < UpdatePlanner.HEAD || start > BOOT_WITHIN) continue;
            byte[] sector;
            try (InputStream in = image.openAt(start)) {
                sector = ImageSource.readFully(in, 512);
            }
            String label = UpdatePlanner.fatLabel(sector);
            InstallerData.Handheld h = label == null ? null : data.byBootLabel(label);
            if (h != null) return h;
        }
        return null;
    }

    /** The image's boot partition, its first: where it starts and where it ends, in bytes */
    public static long[] bootSpan(byte[] head) throws CoreException {
        List<UpdatePlanner.Partition> table = UpdatePlanner.table(head);
        if (table == null) throw new CoreException(CoreException.Kind.IMAGE, "the image has no partition table");
        UpdatePlanner.Partition boot = table.isEmpty() ? null : table.get(0);
        if (boot == null) throw new CoreException(CoreException.Kind.IMAGE, "the image has no boot partition");
        long start = boot.start * UpdatePlanner.SECTOR;
        long end = boot.end() * UpdatePlanner.SECTOR;
        if (start < UpdatePlanner.HEAD || end > BOOT_WITHIN) {
            throw new CoreException(CoreException.Kind.IMAGE, "the image's boot partition isn't where a boot partition is");
        }
        return new long[]{start, end};
    }
}
