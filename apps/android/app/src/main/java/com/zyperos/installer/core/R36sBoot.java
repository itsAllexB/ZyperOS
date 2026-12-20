package com.zyperos.installer.core;

/**
 * The R36S's board in its card's r36s-boot.txt, as the desktop installer's r36s.rs writes it.
 * R36S units come with different panels and boards, and no firmware found tells which one a
 * unit has. The card's boot partition holds an overlay for each known panel,
 * overlays/panel-NAME.dtbo, which the line zy_panel=NAME picks, and one for each clone board,
 * overlays/clone-ID.dtbo, which zy_clone=ID picks; with neither line the card drives its own
 * default panel. A handheld the R36S's card runs beside it on the R36S's panels (the R36H) is
 * named by its own line, zy_handheld=ID. The player picks the name printed on the board, and the
 * lines for it go into the image's boot partition on its way to the card ({@link BootFat}): no
 * card is mounted.
 */
public final class R36sBoot {
    private R36sBoot() {
    }

    /** The line a value goes on: zy_clone for a clone board's, zy_panel for a panel's */
    public static String keyOf(InstallerData.R36s r, String value) {
        return r.clones.contains(value) ? "zy_clone" : "zy_panel";
    }

    /** The overlay a value needs on the card: a clone board's, or a panel's */
    public static String overlayOf(InstallerData.R36s r, String value) {
        return r.clones.contains(value) ? cloneOverlay(value) : panelOverlay(value);
    }

    /** The overlay of a panel on the boot partition */
    public static String panelOverlay(String panel) {
        return "overlays/panel-" + panel + ".dtbo";
    }

    /** The overlay of a clone board on the boot partition */
    public static String cloneOverlay(String clone) {
        return "overlays/clone-" + clone + ".dtbo";
    }

    /** Whether a line sets {@code key}: KEY= at its start, not after a # */
    static boolean sets(String line, String key) {
        String t = line.replaceFirst("^\\s+", "");
        return t.startsWith(key) && t.startsWith("=", key.length());
    }

    /** The value r36s-boot.txt gives {@code key}, as U-Boot's env import reads it: the last KEY= line not commented out, or null */
    static String valueIn(String text, String key) {
        String found = null;
        for (String line : text.split("\n", -1)) {
            String bare = line.endsWith("\r") ? line.substring(0, line.length() - 1) : line;
            if (sets(bare, key)) found = bare.replaceFirst("^\\s+", "").substring(key.length() + 1).trim();
        }
        return found;
    }

    /** The panel r36s-boot.txt picks: its last zy_panel= line, or null */
    public static String panelIn(String text) {
        return valueIn(text, "zy_panel");
    }

    /** The clone board r36s-boot.txt picks: its last zy_clone= line, or null */
    public static String cloneIn(String text) {
        return valueIn(text, "zy_clone");
    }

    /** The handheld r36s-boot.txt names: its last zy_handheld= line, or null */
    public static String handheldIn(String text) {
        return valueIn(text, "zy_handheld");
    }

    /** The board's own parts r36s-boot.txt names: its last zy_board= line, or null */
    public static String partsIn(String text) {
        return valueIn(text, "zy_board");
    }

    /** The light's colour r36s-boot.txt names: its last zy_light= line, or null */
    public static String lightIn(String text) {
        return valueIn(text, "zy_light");
    }

    /**
     * {@code text} with its lines setting any of {@code outKeys} taken out, and, with a value,
     * {@code key}=value put after the commented-out example of its line (#key=), where its help
     * says to set it, or at its end. Everything else as it was, the file's own line ends kept.
     */
    static String withLine(String text, String[] outKeys, String key, String value) {
        String example = "#" + key + "=";
        StringBuilder out = new StringBuilder(text.length() + 32);
        boolean placed = value == null;
        int at = 0;
        while (at < text.length()) {
            int nl = text.indexOf('\n', at);
            String line = nl < 0 ? text.substring(at) : text.substring(at, nl + 1);
            at = nl < 0 ? text.length() : nl + 1;
            String bare = line;
            if (bare.endsWith("\n")) bare = bare.substring(0, bare.length() - 1);
            if (bare.endsWith("\r")) bare = bare.substring(0, bare.length() - 1);
            boolean drop = false;
            for (String k : outKeys) drop |= sets(bare, k);
            if (drop) continue;
            out.append(line);
            if (!placed && bare.replaceFirst("^\\s+", "").startsWith(example)) {
                if (!line.endsWith("\n")) out.append('\n');
                String end = line.endsWith("\r\n") ? "\r\n" : "\n";
                out.append(key).append('=').append(value).append(end);
                placed = true;
            }
        }
        if (!placed) {
            if (out.length() > 0 && out.charAt(out.length() - 1) != '\n') out.append('\n');
            out.append(key).append('=').append(value).append('\n');
        }
        return out.toString();
    }

    /**
     * r36s-boot.txt picking {@code value}, a panel or a clone board: its own zy_panel= and
     * zy_clone= lines taken out (a board is one or the other), and one with {@code value} put
     * after the commented-out example of its line (#zy_panel= or #zy_clone=), where its help says
     * to set it, or at its end. Everything else as it was, the file's own line ends kept.
     */
    public static String withBoard(InstallerData.R36s r, String text, String value) {
        return withLine(text, new String[]{"zy_panel", "zy_clone"}, keyOf(r, value), value);
    }

    /**
     * r36s-boot.txt naming {@code handheld}, or none: its own zy_handheld= lines taken out, so a
     * card made again for another board names no handheld, and with one, its line put after the
     * commented-out example (#zy_handheld=), or at its end
     */
    public static String withHandheld(String text, String handheld) {
        return withLine(text, new String[]{"zy_handheld"}, "zy_handheld", handheld);
    }

    /**
     * r36s-boot.txt naming the board's own {@code parts}, or none: its own zy_board= lines taken
     * out, so a card made again for another board names none, and with some, its line put after
     * the commented-out example (#zy_board=), or at its end
     */
    public static String withParts(String text, String parts) {
        return withLine(text, new String[]{"zy_board"}, "zy_board", parts);
    }

    /**
     * r36s-boot.txt naming the light's colour {@code light}, or none: its own zy_light= lines taken
     * out, so a card made again for another board names none, and with one, its line put after the
     * commented-out example (#zy_light=), or at its end
     */
    public static String withLight(String text, String light) {
        return withLine(text, new String[]{"zy_light"}, "zy_light", light);
    }

    /** The overlay of a light's colour on the boot partition */
    public static String lightOverlay(String light) {
        return "overlays/light-" + light + ".dtbo";
    }

    /** The overlay of a board's own parts on the boot partition */
    public static String partsOverlay(String parts) {
        return "overlays/board-" + parts + ".dtbo";
    }

    /** The overlays a board's lines need on the boot partition: its panel's or clone board's, and its parts' */
    public static java.util.List<String> overlaysOf(InstallerData.R36s r, InstallerData.Board board) {
        java.util.List<String> out = new java.util.ArrayList<>();
        if (board.value() != null) out.add(overlayOf(r, board.value()));
        if (board.parts != null) out.add(partsOverlay(board.parts));
        return out;
    }

    /**
     * The whole file for {@code board}: its panel's or clone board's line (none for Not sure, which
     * keeps the card's own), the handheld it names or none, and its own parts or none, a motor its
     * owner added included
     */
    public static String forBoard(InstallerData.R36s r, String text, InstallerData.Board board) {
        return forBoard(r, text, board, null);
    }

    /**
     * The same, and the light's colour {@code light} or none: the board's own where the image has
     * its overlay ({@link BootLines#board}), none on an image from before it
     */
    public static String forBoard(InstallerData.R36s r, String text, InstallerData.Board board, String light) {
        String picked = board.value() == null ? text : withBoard(r, text, board.value());
        return withLight(withParts(withHandheld(picked, board.handheld), board.parts), light);
    }

    /** The board's id r36s-boot.txt names (a newer desktop installer writes it for a bug report): its last zy_board_id= line, or null */
    public static String boardIdIn(String text) {
        return valueIn(text, "zy_board_id");
    }

    /**
     * The six values a card's own r36s-boot.txt gives (each one's last line not commented out, null for
     * none): what an update of a card keeps when its board isn't picked again. Immutable.
     */
    public static final class CardLines {
        public final String panel;
        public final String clone;
        public final String handheld;
        public final String parts;
        public final String light;
        public final String boardId;

        public CardLines(String panel, String clone, String handheld, String parts, String light, String boardId) {
            this.panel = panel;
            this.clone = clone;
            this.handheld = handheld;
            this.parts = parts;
            this.light = light;
            this.boardId = boardId;
        }

        @Override
        public boolean equals(Object o) {
            if (!(o instanceof CardLines)) return false;
            CardLines c = (CardLines) o;
            return java.util.Objects.equals(panel, c.panel) && java.util.Objects.equals(clone, c.clone)
                    && java.util.Objects.equals(handheld, c.handheld) && java.util.Objects.equals(parts, c.parts)
                    && java.util.Objects.equals(light, c.light) && java.util.Objects.equals(boardId, c.boardId);
        }

        @Override
        public int hashCode() {
            return java.util.Objects.hash(panel, clone, handheld, parts, light, boardId);
        }

        @Override
        public String toString() {
            return "CardLines[" + panel + ", " + clone + ", " + handheld + ", " + parts + ", " + light + ", " + boardId + "]";
        }
    }

    private static String set(String v) {
        return v == null || v.isEmpty() ? null : v;
    }

    /** The six values {@code text} gives, or null when it sets none of them (a line with no value sets none) */
    public static CardLines cardLines(String text) {
        CardLines c = new CardLines(set(panelIn(text)), set(cloneIn(text)), set(handheldIn(text)), set(partsIn(text)),
                set(lightIn(text)), set(boardIdIn(text)));
        return c.panel == null && c.clone == null && c.handheld == null && c.parts == null && c.light == null
                && c.boardId == null ? null : c;
    }

    /** The first line of {@code lines} whose value is not in its list ("zy_panel=nine"), or null when every one is */
    public static String unknownIn(InstallerData.R36s r, CardLines lines) {
        if (lines.panel != null && !r.panels.contains(lines.panel)) return "zy_panel=" + lines.panel;
        if (lines.clone != null && !r.clones.contains(lines.clone)) return "zy_clone=" + lines.clone;
        if (lines.handheld != null && !r.handhelds.contains(lines.handheld)) return "zy_handheld=" + lines.handheld;
        if (lines.parts != null && !r.boardParts.contains(lines.parts)) return "zy_board=" + lines.parts;
        if (lines.light != null && !r.lights.contains(lines.light)) return "zy_light=" + lines.light;
        return null;
    }

    /** The overlays the card's own lines need on the image: its panel's, its clone board's and its parts' (the light's is optional) */
    public static java.util.List<String> overlaysOf(InstallerData.R36s r, CardLines lines) {
        java.util.List<String> out = new java.util.ArrayList<>();
        if (lines.panel != null) out.add(panelOverlay(lines.panel));
        if (lines.clone != null) out.add(cloneOverlay(lines.clone));
        if (lines.parts != null) out.add(partsOverlay(lines.parts));
        return out;
    }

    /**
     * {@code text} with each of the card's {@code lines} put in as {@link #withLine} puts one: its own
     * lines of that key taken out, the new one under its commented-out example, else at the end. A
     * key the card has no line for is left as the image has it.
     */
    public static String keep(String text, CardLines lines) {
        String out = text;
        if (lines.panel != null) out = withLine(out, new String[]{"zy_panel"}, "zy_panel", lines.panel);
        if (lines.clone != null) out = withLine(out, new String[]{"zy_clone"}, "zy_clone", lines.clone);
        if (lines.handheld != null) out = withHandheld(out, lines.handheld);
        if (lines.parts != null) out = withParts(out, lines.parts);
        if (lines.light != null) out = withLight(out, lines.light);
        if (lines.boardId != null) out = withLine(out, new String[]{"zy_board_id"}, "zy_board_id", lines.boardId);
        return out;
    }
}
