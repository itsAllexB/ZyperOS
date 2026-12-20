package com.zyperos.installer.core;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertNull;
import static org.junit.Assert.assertTrue;

import java.nio.charset.StandardCharsets;
import org.junit.Test;

public class InquiryTest {
    @Test
    public void asksAsBulkOnlyTransportSays() {
        byte[] cbw = Inquiry.commandBlock(0x01020304, 0);
        assertEquals(31, cbw.length);
        assertEquals("USBC", new String(cbw, 0, 4, StandardCharsets.US_ASCII));
        assertEquals(0x04, cbw[4]);
        assertEquals(36, cbw[8]);
        assertEquals((byte) 0x80, cbw[12]);
        assertEquals(6, cbw[14]);
        assertEquals(0x12, cbw[15]);
        assertEquals(36, cbw[19]);
    }

    @Test
    public void knowsAHandheldsFlashDriveByItsVendor() throws Exception {
        InstallerData data = Repo.data();
        // What the handheld answers: plastron's package/usbdrive inquiry.h, its vendor padded to 8
        String inquiry = Repo.text("plastron/buildroot/package/usbdrive/src/inquiry.h");
        java.util.regex.Matcher m = java.util.regex.Pattern.compile("#define INQUIRY \"([^\"]+)\"").matcher(inquiry);
        assertTrue(m.find());
        byte[] answer = new byte[36];
        byte[] s = String.format("%-28s", m.group(1)).getBytes(StandardCharsets.US_ASCII);
        System.arraycopy(s, 0, answer, 8, 28);
        assertEquals("ZyperOS", Inquiry.vendor(answer, 36));
        assertTrue(Inquiry.isFlashDrive(Inquiry.vendor(answer, 36), data));
        // A card reader
        System.arraycopy("Generic STORAGE DEVICE  0817".getBytes(StandardCharsets.US_ASCII), 0, answer, 8, 28);
        assertFalse(Inquiry.isFlashDrive(Inquiry.vendor(answer, 36), data));
        assertNull(Inquiry.vendor(answer, 12));
    }

    @Test
    public void readsTheStatus() {
        byte[] csw = new byte[13];
        System.arraycopy("USBS".getBytes(StandardCharsets.US_ASCII), 0, csw, 0, 4);
        csw[4] = 7;
        assertTrue(Inquiry.passed(csw, 13, 7));
        assertFalse(Inquiry.passed(csw, 13, 8));
        assertFalse(Inquiry.passed(csw, 12, 7));
        csw[12] = 1;
        assertFalse(Inquiry.passed(csw, 13, 7));
    }
}
