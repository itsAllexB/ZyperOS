package com.zyperos.installer.core;

import java.nio.charset.StandardCharsets;

/**
 * A USB drive's SCSI INQUIRY, over USB mass storage's bulk-only transport: what the drive says it
 * is. A ZyperOS handheld's Flash Drive gives the vendor "ZyperOS" (plastron's package/usbdrive
 * inquiry.h, installer-data.json's flash_drive_vendor) and is no card: only the ZYPEROS partition
 * of the card in the handheld, with no partition table and no system around it. A card image
 * written there lands inside ZYPEROS, and the card no longer starts. The desktop installer knows
 * it by the same vendor (cards.rs) and never writes it; neither does this app.
 *
 * The bytes only: the app sends the command block and reads the answer and the status over the
 * drive's bulk endpoints.
 */
public final class Inquiry {
    private Inquiry() {
    }

    /** What INQUIRY asks for: the standard answer's first 36 bytes, its vendor at 8 to 15 */
    public static final int LENGTH = 36;
    public static final int CBW_LENGTH = 31;
    public static final int CSW_LENGTH = 13;

    /** The command block wrapper: "USBC", {@code tag}, 36 bytes in, the LUN, INQUIRY's six bytes */
    public static byte[] commandBlock(int tag, int lun) {
        byte[] b = new byte[CBW_LENGTH];
        put32(b, 0, 0x43425355); // "USBC"
        put32(b, 4, tag);
        put32(b, 8, LENGTH);
        b[12] = (byte) 0x80; // data in
        b[13] = (byte) lun;
        b[14] = 6;
        b[15] = 0x12; // INQUIRY
        b[19] = LENGTH;
        return b;
    }

    /** Whether {@code csw} is the status for {@code tag}, and says the command passed */
    public static boolean passed(byte[] csw, int length, int tag) {
        return length == CSW_LENGTH && u32(csw, 0) == 0x53425355L && u32(csw, 4) == (tag & 0xFFFFFFFFL) && csw[12] == 0;
    }

    /** The vendor in an INQUIRY answer of {@code length} bytes, its padding taken off; null when it is too short */
    public static String vendor(byte[] answer, int length) {
        if (length < 16) return null;
        return new String(answer, 8, 8, StandardCharsets.ISO_8859_1).trim();
    }

    /** Whether a drive that gives {@code vendor} is a handheld's Flash Drive */
    public static boolean isFlashDrive(String vendor, InstallerData data) {
        return vendor != null && vendor.equals(data.flashDriveVendor);
    }

    private static void put32(byte[] b, int o, int v) {
        b[o] = (byte) v;
        b[o + 1] = (byte) (v >>> 8);
        b[o + 2] = (byte) (v >>> 16);
        b[o + 3] = (byte) (v >>> 24);
    }

    private static long u32(byte[] b, int o) {
        return (b[o] & 0xFFL) | (b[o + 1] & 0xFFL) << 8 | (b[o + 2] & 0xFFL) << 16 | (b[o + 3] & 0xFFL) << 24;
    }
}
