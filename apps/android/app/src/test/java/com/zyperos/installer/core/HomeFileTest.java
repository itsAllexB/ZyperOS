package com.zyperos.installer.core;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertNull;
import static org.junit.Assert.assertThrows;
import static org.junit.Assert.assertTrue;

import java.io.File;
import java.io.RandomAccessFile;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;
import org.junit.Test;

/** The home's systems an erase leaves off, as home.rs writes them, into a boot partition and read back */
public class HomeFileTest {
    private static List<String> tags() throws Exception {
        List<String> out = new ArrayList<>();
        for (InstallerData.HomeSystem s : Repo.data().systems) out.add(s.tag);
        return out;
    }

    @Test
    public void namesTheTagsOffOnceInTheHomesOrder() throws Exception {
        String key = Repo.data().home.key;
        assertNull("all on: no file", HomeFile.text(tags(), List.of(), key));
        String t = HomeFile.text(tags(), Arrays.asList("PRT", "N64", "DC", "N64"), key);
        assertEquals("N64,DC,PRT", HomeFile.hiddenIn(t, key));
        for (String l : t.split("\n")) assertTrue(l, l.startsWith("#") || l.startsWith(key));
        assertTrue(t.endsWith("\n"));
    }

    @Test
    public void refusesATagItDoesntKnowAndAHomeWithNothingOn() throws Exception {
        String key = Repo.data().home.key;
        assertThrows(IllegalArgumentException.class, () -> HomeFile.text(tags(), List.of("N64,DC"), key));
        assertThrows(IllegalArgumentException.class, () -> HomeFile.text(tags(), List.of("n64"), key));
        assertThrows(IllegalArgumentException.class, () -> HomeFile.text(tags(), tags(), key));
        // One on is a home
        assertTrue(HomeFile.text(tags(), tags().subList(1, tags().size()), key) != null);
    }

    @Test
    public void intoTheBootPartitionsTopAndReadBack() throws Exception {
        InstallerData d = Repo.data();
        File img = BootFatTest.imageHead(BootFatTest.fat16(32768, "PX2BOOT"));
        String t = HomeFile.text(tags(), List.of("PSP", "NDS"), d.home.key);
        try (RandomAccessFile f = new RandomAccessFile(img, "rw")) {
            BootFat fat = BootFat.open(f, BootFatTest.PART_AT);
            HomeFile.put(fat, d.home, t);
            fat.flush();
        }
        try (RandomAccessFile f = new RandomAccessFile(img, "r")) {
            BootFat fat = BootFat.open(f, BootFatTest.PART_AT);
            HomeFile.check(fat, d.home, t);
            assertEquals("NDS,PSP", HomeFile.hiddenIn(new String(fat.read("zyperos-home.txt"), "UTF-8"), d.home.key));
            CoreException e = assertThrows(CoreException.class,
                    () -> HomeFile.check(fat, d.home, HomeFile.text(tags(), List.of("GB"), d.home.key)));
            assertEquals(CoreException.Kind.READ_BACK, e.kind);
        }
    }
}
