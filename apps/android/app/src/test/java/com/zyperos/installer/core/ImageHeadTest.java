package com.zyperos.installer.core;

import static org.junit.Assert.assertArrayEquals;
import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertNull;
import static org.junit.Assert.assertThrows;

import org.junit.Test;

public class ImageHeadTest {
    @Test
    public void saysWhichHandheldAnImageIsFor() throws Exception {
        InstallerData data = Repo.data();
        for (InstallerData.Handheld h : data.handhelds) {
            byte[] volume = BootFatTest.fat16(32768, h.bootLabel);
            byte[] image = new byte[BootFatTest.PART_AT + volume.length + (1 << 20)];
            UpdatePlannerTest.mbr(image, new long[][]{{0x0C, BootFatTest.PART_AT / 512, volume.length / 512},
                    {0x83, (BootFatTest.PART_AT + volume.length) / 512, 2048}});
            System.arraycopy(volume, 0, image, BootFatTest.PART_AT, volume.length);
            // A handheld another's image carries shares its label: the image is that one's
            assertEquals(h.id, data.imageOf(h), ImageHead.deviceOf(Repo.source(image), data));
            assertArrayEquals(new long[]{BootFatTest.PART_AT, BootFatTest.PART_AT + volume.length},
                    ImageHead.bootSpan(ImageHead.head(Repo.source(image))));
        }
        byte[] other = BootFatTest.fat16(32768, "NO NAME");
        byte[] image = new byte[BootFatTest.PART_AT + other.length];
        UpdatePlannerTest.mbr(image, new long[][]{{0x0C, BootFatTest.PART_AT / 512, other.length / 512}});
        System.arraycopy(other, 0, image, BootFatTest.PART_AT, other.length);
        assertNull(ImageHead.deviceOf(Repo.source(image), data));
        assertNull(ImageHead.deviceOf(Repo.source(new byte[1 << 20]), data));
        assertThrows(CoreException.class, () -> ImageHead.bootSpan(new byte[UpdatePlanner.HEAD]));
    }
}
