package com.zyperos.installer.core;

import java.io.IOException;

/**
 * Why something in the image, the card or the closed files stops a write before anything goes
 * on the card. {@link #kind} says which sentence the screen shows, in the player's language;
 * {@link #detail} is what it names (a file, a host, a partition), and the message is the whole
 * thing in English, for the log and the tests.
 */
public final class CoreException extends IOException {
    public enum Kind {
        /** The image isn't one this can read (its table, its system, its boot partition) */
        IMAGE,
        /** The image is not ZyperOS for the handheld picked */
        WRONG_IMAGE,
        /** A line of the image's closed-file lists can't be trusted */
        CLOSED_LIST,
        /** A closed file couldn't be got */
        CLOSED_GET,
        /** A closed file isn't the one the image needs */
        CLOSED_WRONG,
        /** The files don't fit in the image's boot partition */
        NO_ROOM,
        /** The image has no overlay for the board picked */
        NO_OVERLAY,
        /** The image is older than the handheld picked: it has nothing for it */
        OLDER,
        /** The card's own board line holds a value this doesn't know: the board is to be picked again */
        KEPT_VALUE,
        /** The image is older than the board the card has: it has no overlay for it */
        KEPT_OLDER,
        /** The boot partition didn't read back as written */
        READ_BACK,
        /** The release has no checksum for the image, or the download isn't it */
        CHECKSUM,
    }

    public final Kind kind;
    public final String detail;

    public CoreException(Kind kind, String detail) {
        super(kind + ": " + detail);
        this.kind = kind;
        this.detail = detail;
    }

    public CoreException(Kind kind, String detail, Throwable cause) {
        super(kind + ": " + detail, cause);
        this.kind = kind;
        this.detail = detail;
    }
}
