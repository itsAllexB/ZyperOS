package com.zyperos.installer.core;

import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.Collection;
import java.util.List;

/**
 * The home's systems an erase leaves off: the Systems step's, for Erase and install only, as the
 * desktop installer's home.rs writes them. Every system goes on the card as it ships; the step
 * changes only which shelves the home shows (MENU > Display > Home Systems). A card that never
 * started has no settings yet, so the tags go in zyperos-home.txt at the top of the image's boot
 * partition, on the way to the card: its first start reads the file once. With every system on
 * there is no file, and the card is the image.
 */
public final class HomeFile {
    private HomeFile() {
    }

    /**
     * The file's text for {@code off} turned off: each tag the home has, once, in the home's order
     * ({@code tags}); null with none off. Refused for a tag the home has no system for, and for
     * every system off: a home with nothing on it.
     */
    public static String text(List<String> tags, Collection<String> off, String key) {
        for (String t : off) {
            if (!tags.contains(t)) {
                throw new IllegalArgumentException("There is no system " + t + " to leave off the home");
            }
        }
        List<String> left = new ArrayList<>();
        for (String t : tags) if (off.contains(t)) left.add(t);
        if (left.isEmpty()) return null;
        if (left.size() == tags.size()) {
            throw new IllegalArgumentException("Every system is off, so the home would have nothing on it");
        }
        return "# ZyperOS Installer: the systems this card's home leaves off, which its\n"
                + "# first start puts in MENU > Display > Home Systems. Every system is on\n"
                + "# the card; turn one on again there.\n"
                + key + String.join(",", left) + "\n";
    }

    /** The tags turned off, from the file's text: its {@code key} line, or null */
    public static String hiddenIn(String text, String key) {
        for (String l : text.split("\n")) {
            if (l.startsWith(key)) return l.substring(key.length());
        }
        return null;
    }

    /** The file into the image's boot partition, at its top */
    public static void put(BootFat fat, InstallerData.Home home, String text) throws IOException {
        fat.put("", home.file, text.getBytes(StandardCharsets.UTF_8));
    }

    /** Whether it reads back as written */
    public static void check(BootFat fat, InstallerData.Home home, String text) throws IOException {
        byte[] got = fat.read(home.file);
        if (got == null || !text.equals(new String(got, StandardCharsets.UTF_8))) {
            throw new CoreException(CoreException.Kind.READ_BACK, home.file);
        }
    }
}
