package com.zyperos.installer.core;

import java.util.Locale;

/** A release's SHA256SUMS, as sha256sum writes it */
public final class Sums {
    private Sums() {
    }

    /** The checksum SHA256SUMS gives for {@code name}, or null when it names no such file (release.rs, sum_for) */
    public static String sumFor(String sums, String name) {
        for (String line : sums.split("\n", -1)) {
            String t = line.trim();
            int sp = -1;
            for (int i = 0; i < t.length(); i++) {
                if (Character.isWhitespace(t.charAt(i))) {
                    sp = i;
                    break;
                }
            }
            if (sp < 0) continue;
            String file = t.substring(sp).trim();
            // "*name" is sha256sum's binary mode
            while (file.startsWith("*")) file = file.substring(1);
            if (file.equals(name)) {
                String sum = t.substring(0, sp).toLowerCase(Locale.ROOT);
                return sum.matches("[0-9a-f]{64}") ? sum : null;
            }
        }
        return null;
    }
}
