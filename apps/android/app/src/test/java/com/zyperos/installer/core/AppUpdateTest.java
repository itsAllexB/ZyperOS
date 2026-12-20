package com.zyperos.installer.core;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertNull;
import static org.junit.Assert.assertTrue;

import java.util.List;

import org.junit.Test;

public class AppUpdateTest {
    private static final String REPO = "tarikbc/ZyperOS";
    private static final String PAGE = "https://github.com/tarikbc/ZyperOS/releases/tag/v1.1.3";

    private static List<String> files(String version) {
        return List.of("ZyperOS-v" + version + "-pixel2.img.xz", "SHA256SUMS", AppUpdate.apkName(version));
    }

    @Test
    public void namesTheAppAsTheReleaseDoes() {
        assertEquals("ZyperOS-Installer-1.1.3-Android.apk", AppUpdate.apkName("1.1.3"));
    }

    @Test
    public void ordersVersionsAsTheDesktopInstallerDoes() {
        assertTrue(AppUpdate.newer("1.1.3", "1.1.2"));
        assertTrue(AppUpdate.newer("1.10.0", "1.9.9"));
        assertTrue(AppUpdate.newer("2.0.0", "1.99.99"));
        assertFalse(AppUpdate.newer("1.1.2", "1.1.2"));
        assertFalse(AppUpdate.newer("1.1.1", "1.1.2"));
        // A release candidate or a test kit comes after the release before it and before its own
        assertTrue(AppUpdate.newer("1.1.2", "1.1.2-rc.3"));
        assertTrue(AppUpdate.newer("1.1.2-rc.3", "1.1.1"));
        assertFalse(AppUpdate.newer("1.1.2-rc.3", "1.1.2"));
        assertFalse(AppUpdate.newer("1.1.2-rc.4", "1.1.2-rc.3"));
    }

    @Test
    public void offersANewerReleasesApp() {
        assertEquals("1.1.3", AppUpdate.offer(REPO, "1.1.2", "v1.1.3", false, false, PAGE, files("1.1.3")));
        // A release candidate's app is offered its release
        assertEquals("1.1.3", AppUpdate.offer(REPO, "1.1.3-rc.2", "v1.1.3", false, false, PAGE, files("1.1.3")));
        // The repository's name in any case
        assertEquals("1.1.3", AppUpdate.offer("TarikBC/zyperos", "1.1.2", "v1.1.3", false, false, PAGE, files("1.1.3")));
    }

    @Test
    public void offersNothingElse() {
        // This one, or an older one
        assertNull(AppUpdate.offer(REPO, "1.1.3", "v1.1.3", false, false, PAGE, files("1.1.3")));
        assertNull(AppUpdate.offer(REPO, "1.1.4", "v1.1.3", false, false, PAGE, files("1.1.3")));
        // A draft, a pre-release, a version with a hyphen, a tag that isn't v and a number
        assertNull(AppUpdate.offer(REPO, "1.1.2", "v1.1.3", true, false, PAGE, files("1.1.3")));
        assertNull(AppUpdate.offer(REPO, "1.1.2", "v1.1.3", false, true, PAGE, files("1.1.3")));
        assertNull(AppUpdate.offer(REPO, "1.1.2", "v1.1.3-rc.1", false, false, PAGE, files("1.1.3-rc.1")));
        assertNull(AppUpdate.offer(REPO, "1.1.2", "1.1.3", false, false, PAGE, files("1.1.3")));
        assertNull(AppUpdate.offer(REPO, "1.1.2", "vnext", false, false, PAGE, files("next")));
        // Another repository's release (a renamed one's old name answers too)
        assertNull(AppUpdate.offer(REPO, "1.1.2", "v1.1.3", false, false,
                "https://github.com/someone/ZyperOS/releases/tag/v1.1.3", files("1.1.3")));
        assertNull(AppUpdate.offer(REPO, "1.1.2", "v1.1.3", false, false,
                "https://github.com/tarikbc/ZyperOS-fork/releases/tag/v1.1.3", files("1.1.3")));
        // A release without the app
        assertNull(AppUpdate.offer(REPO, "1.1.2", "v1.1.3", false, false, PAGE,
                List.of("ZyperOS-v1.1.3-pixel2.img.xz", "SHA256SUMS")));
        assertNull(AppUpdate.offer(REPO, "1.1.2", "v1.1.3", false, false, PAGE, files("1.1.4")));
    }
}
