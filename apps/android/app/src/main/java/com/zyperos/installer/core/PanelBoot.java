package com.zyperos.installer.core;

/**
 * A handheld's screen panel in its card's boot file (g350-boot.txt, rg35xxsp-boot.txt), as the
 * desktop installer's panels.rs writes it. Some units come with one of two panels and nothing on
 * the unit tells which. The card drives the first one, its default, with nothing set; the line
 * zy_panel=VALUE picks another. The line goes into the image's boot partition on its way to the
 * card ({@link BootLines#panel}), in the way the R36S's lines do ({@link R36sBoot}).
 */
public final class PanelBoot {
    private PanelBoot() {
    }

    /**
     * The boot file {@code text} picking {@code row} (one that writes): its own zy_panel= lines
     * taken out, and the new one put after the commented-out example (#zy_panel=), where its help
     * says to set it, or at its end. Everything else as it was, the file's own line ends kept.
     */
    public static String withPanel(InstallerData.Panels panels, String text, InstallerData.Panel row) {
        return R36sBoot.withLine(text, new String[]{panels.key}, panels.key, row.panel);
    }

    /** The value the boot file gives the line, as U-Boot's env import reads it: the last uncommented one, or null */
    public static String panelIn(InstallerData.Panels panels, String text) {
        return R36sBoot.valueIn(text, panels.key);
    }

    /**
     * The row the boot file picks: the one whose value its last line has; null for no line, and for
     * a value no row has (the card's own default then drives it)
     */
    public static InstallerData.Panel rowIn(InstallerData.Panels panels, String text) {
        String value = panelIn(panels, text);
        if (value == null) return null;
        for (InstallerData.Panel p : panels.rows) if (value.equals(p.panel)) return p;
        return null;
    }
}
