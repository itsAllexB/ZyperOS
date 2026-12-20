package com.zyperos.installer.core;

import java.io.IOException;
import java.io.InputStream;
import java.nio.charset.CharacterCodingException;
import java.nio.charset.CodingErrorAction;
import java.nio.charset.StandardCharsets;
import java.security.MessageDigest;
import java.security.NoSuchAlgorithmException;
import java.util.ArrayList;
import java.util.List;
import java.util.Locale;

/**
 * The closed files a card needs, read from the image it gets: the Brick's and the Smart Pro's
 * GPU libraries and firmware, and their Wi-Fi and Bluetooth firmware, which ZyperOS's images
 * carry none of. Each image's system has its own lists of them (installer-data.json's closed:
 * /usr/share/zyperos/closed/*.list in its root), which its start checks the card against: a
 * file's name on the card and its size, and from 1.1.1 on its SHA-256 and where it is published.
 * This reads those lists from the image, as the desktop installer's closed.rs does, so any image
 * gets its own files whichever release the app came with. Images 1.0.6 to 1.1.0 name their files
 * by their own names and sizes only: their sums and the Sonic Pad SDK, where they are, come from
 * the data's before_sums. Before 1.0.6 an image has no lists: it carries its own copies.
 */
public final class ClosedLists {
    private ClosedLists() {
    }

    /** A closed file an image needs: its name on the card (in closed/), its size, its sum, and where it is published */
    public static final class ClosedFile {
        public final String name;
        public final long size;
        public final String sha256;
        public final String url;

        ClosedFile(String name, long size, String sha256, String url) {
            this.name = name;
            this.size = size;
            this.sha256 = sha256;
            this.url = url;
        }

        @Override
        public boolean equals(Object o) {
            if (!(o instanceof ClosedFile)) return false;
            ClosedFile f = (ClosedFile) o;
            return name.equals(f.name) && size == f.size && sha256.equals(f.sha256) && url.equals(f.url);
        }

        @Override
        public int hashCode() {
            return name.hashCode();
        }

        /** The host it is published on, for what an error says */
        public String host() {
            String rest = url.startsWith("https://") ? url.substring(8) : url;
            int slash = rest.indexOf('/');
            return slash < 0 ? rest : rest.substring(0, slash);
        }
    }

    private static CoreException line(String why, String line) {
        return new CoreException(CoreException.Kind.CLOSED_LIST,
                "a line of the image's list is not right (" + why + "): " + line);
    }

    /**
     * A list line's file, each field checked: a name that is a file's own in closed/, a size the
     * start can check, a SHA-256, an https URL
     */
    static ClosedFile file(String size, String name, String sha256, String url, InstallerData.Closed rules, String line)
            throws CoreException {
        long n;
        try {
            n = Long.parseLong(size);
        } catch (NumberFormatException e) {
            throw line("its size", line);
        }
        if (n < 1 || n > rules.maxBytes || !size.matches("[0-9]+")) throw line("its size", line);
        if (name.length() < 1 || name.length() > 120 || name.startsWith(".") || !name.matches("[A-Za-z0-9._+-]+")) {
            throw line("its name", line);
        }
        if (!sha256.matches("[0-9a-f]{64}")) throw line("its SHA-256", line);
        if (!url.startsWith("https://") || url.length() > 500 || !url.matches("[\\x21-\\x7E]+")) {
            throw line("its URL", line);
        }
        return new ClosedFile(name, n, sha256, url);
    }

    /**
     * One of an image's lists: a file a line, its size and name on the card, then from 1.1.1 on
     * its SHA-256 and URL; a list from before has the size and name only (before_sums)
     */
    public static List<ClosedFile> parseList(String text, InstallerData.Closed rules) throws CoreException {
        List<ClosedFile> out = new ArrayList<>();
        for (String line : text.split("\n", -1)) {
            String trimmed = line.trim();
            if (trimmed.isEmpty()) continue;
            String[] f = trimmed.split("\\s+");
            if (f.length == 4) {
                out.add(file(f[0], f[1], f[2], f[3], rules, line));
            } else if (f.length == 2) {
                InstallerData.BeforeSum known = null;
                for (InstallerData.BeforeSum b : rules.beforeSums) {
                    if (b.name.equals(f[1])) known = b;
                }
                if (known == null) {
                    throw new CoreException(CoreException.Kind.CLOSED_LIST, "the image needs " + f[1]
                            + ", and its list doesn't say where it is published");
                }
                out.add(file(f[0], f[1], known.sha256, rules.sdk + known.path, rules, line));
            } else {
                throw line("not a list line", line);
            }
        }
        return out;
    }

    /** Every file of every list, each once */
    public static List<ClosedFile> merge(List<SquashFs.File> lists, InstallerData.Closed rules) throws CoreException {
        List<ClosedFile> all = new ArrayList<>();
        for (SquashFs.File list : lists) {
            String text;
            try {
                text = StandardCharsets.UTF_8.newDecoder()
                        .onMalformedInput(CodingErrorAction.REPORT)
                        .onUnmappableCharacter(CodingErrorAction.REPORT)
                        .decode(java.nio.ByteBuffer.wrap(list.bytes)).toString();
            } catch (CharacterCodingException e) {
                throw new CoreException(CoreException.Kind.CLOSED_LIST, "the image's " + list.name + " isn't text");
            }
            for (ClosedFile f : parseList(text, rules)) {
                ClosedFile same = null;
                for (ClosedFile g : all) if (g.name.equals(f.name)) same = g;
                if (same == null) {
                    all.add(f);
                } else if (!same.equals(f)) {
                    throw new CoreException(CoreException.Kind.CLOSED_LIST,
                            "the image's lists name " + f.name + " twice, as two files");
                }
            }
        }
        return all;
    }

    /**
     * The closed files the image's own system needs, from its lists: every file of every list,
     * each once. Empty for an image whose system has no lists (before 1.0.6, which carries its
     * own copies). Read only for a handheld whose images list them (InstallerData's closed).
     */
    public static List<ClosedFile> ofImage(ImageSource image, InstallerData data) throws IOException {
        byte[] head;
        try (InputStream in = image.openAt(0)) {
            head = ImageSource.readFully(in, UpdatePlanner.HEAD);
        }
        List<UpdatePlanner.Partition> table = UpdatePlanner.table(head);
        if (table == null) throw new CoreException(CoreException.Kind.IMAGE, "the image has no partition table");
        int index = data.closed.rootPartition - 1;
        UpdatePlanner.Partition root = index < table.size() ? table.get(index) : null;
        if (root == null) throw new CoreException(CoreException.Kind.IMAGE, "the image has no system partition");
        List<SquashFs.File> lists = SquashFs.filesIn(image, root.start * UpdatePlanner.SECTOR,
                root.sectors * UpdatePlanner.SECTOR, data.closed.lists, data.closed.suffix);
        return lists == null ? new ArrayList<>() : merge(lists, data.closed);
    }

    public static String sha256(byte[] bytes) {
        try {
            byte[] d = MessageDigest.getInstance("SHA-256").digest(bytes);
            StringBuilder b = new StringBuilder();
            for (byte x : d) b.append(String.format(Locale.ROOT, "%02x", x));
            return b.toString();
        } catch (NoSuchAlgorithmException e) {
            throw new IllegalStateException("SHA-256 is in every Java", e);
        }
    }

    /**
     * Bytes got from a file's URL, checked: its sum the list's, then its size the list's (the
     * start checks each file's size, so a list whose size and sum don't agree is a card that
     * can't start). An error names the file and its host; then nothing is to be written.
     */
    public static byte[] check(ClosedFile f, byte[] got) throws CoreException {
        if (!sha256(got).equals(f.sha256)) {
            throw new CoreException(CoreException.Kind.CLOSED_WRONG, f.name + " from " + f.host()
                    + " isn't the one the image needs (its checksum differs)");
        }
        if (got.length != f.size) {
            throw new CoreException(CoreException.Kind.CLOSED_WRONG, "the image's list says " + f.name + " is "
                    + f.size + " bytes, and the one with its checksum is " + got.length);
        }
        return got;
    }
}
