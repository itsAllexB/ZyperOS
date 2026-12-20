package com.zyperos.installer.core;

import java.io.File;
import java.io.IOException;
import java.io.InputStream;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;

/** The repository's own files, which the tests read as the desktop installer's tests do */
final class Repo {
    private Repo() {
    }

    /** The repository's top: the first folder up from where the tests run that has config/handhelds */
    static File root() {
        File d = new File(System.getProperty("user.dir")).getAbsoluteFile();
        while (d != null && !new File(d, "config/handhelds").isFile()) d = d.getParentFile();
        if (d == null) throw new IllegalStateException("not inside the ZyperOS repository");
        return d;
    }

    static byte[] bytes(String path) throws IOException {
        return Files.readAllBytes(new File(root(), path).toPath());
    }

    static String text(String path) throws IOException {
        return new String(bytes(path), StandardCharsets.UTF_8);
    }

    /** The app's own data, as it reads it from its assets */
    static InstallerData data() throws IOException {
        return InstallerData.parse(text("apps/android/app/src/main/assets/installer-data.json"));
    }

    /** A squashfs from the desktop installer's testdata/squashfs (its make.sh says how each was made) */
    static byte[] squashfs(String name) throws IOException {
        return bytes("apps/installer/src-tauri/testdata/squashfs/" + name);
    }

    /** An image in memory, read from any byte */
    static ImageSource source(byte[] image) {
        return new ImageSource() {
            @Override
            public InputStream openAt(long offset) {
                java.io.ByteArrayInputStream in = new java.io.ByteArrayInputStream(image);
                in.skip(offset);
                return in;
            }

            @Override
            public long size() {
                return image.length;
            }
        };
    }
}
