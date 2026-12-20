package com.zyperos.installer.core;

import java.util.Collection;
import java.util.Locale;

/**
 * Whether a release carries a newer app than this one, by the desktop installer's rules
 * (release.rs, newer_installer): a published release of this repository (tagged v and a number,
 * no draft, no pre-release, no hyphen), newer than this app's version, with the app for Android
 * among its files.
 */
public final class AppUpdate {
    private AppUpdate() {
    }

    /** The app's file in a release of {@code version}, as release.yml names it */
    public static String apkName(String version) {
        return "ZyperOS-Installer-" + version + "-Android.apk";
    }

    /**
     * The version this release offers to an app at {@code current}, or null when it offers none.
     * {@code page} is the release's own address (html_url): GitHub answers a renamed repository's
     * old name too, so only a release whose page is in {@code repo} counts. Names ignore case.
     */
    public static String offer(
            String repo, String current, String tag, boolean draft, boolean prerelease, String page,
            Collection<String> files) {
        if (tag == null || page == null || draft || prerelease) return null;
        if (!tag.startsWith("v") || tag.length() < 2 || !Character.isDigit(tag.charAt(1)) || tag.contains("-")) return null;
        String mine = "https://github.com/" + repo.toLowerCase(Locale.ROOT) + "/";
        if (!page.toLowerCase(Locale.ROOT).startsWith(mine)) return null;
        String theirs = tag.substring(1);
        if (!newer(theirs, current)) return null;
        return files.contains(apkName(theirs)) ? theirs : null;
    }

    /**
     * Whether version {@code a} is after {@code b}: numbers compared part by part, so 1.10 is
     * after 1.9. A release candidate or a test kit (1.1.2-rc.3, 1.0.6-kit.2) comes after the
     * release before it and before its own (release.rs, newer).
     */
    public static boolean newer(String a, String b) {
        long[] x = numbers(a);
        long[] y = numbers(b);
        for (int i = 0; i < Math.max(x.length, y.length); i++) {
            long p = i < x.length ? x[i] : 0;
            long q = i < y.length ? y[i] : 0;
            if (p != q) return p > q;
        }
        return b.contains("-") && !a.contains("-");
    }

    private static long[] numbers(String v) {
        int dash = v.indexOf('-');
        String[] parts = (dash < 0 ? v : v.substring(0, dash)).split("\\.", -1);
        long[] out = new long[parts.length];
        for (int i = 0; i < parts.length; i++) {
            try {
                out[i] = Long.parseLong(parts[i]);
            } catch (NumberFormatException e) {
                out[i] = 0;
            }
        }
        return out;
    }
}
