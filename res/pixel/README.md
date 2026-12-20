# Pixel art

Every sprite ZyperOS draws on cells lives here, once, so the launcher, the
website, the Board and the blog all draw the same bug, the same bone and the
same laptop. The rules for how pixel art looks are DESIGN.md 10.1: whole
cells, Zyper's palette, and one cell of outline round a thing.

## The format

A sprite is a text file of rows, one letter a cell. The letters are
[palette.txt](palette.txt)'s, and the colors named there in capitals are
Zyper's own, from `tools/zyperdef.py`, so the things beside him match him.
`.` is empty. A line that starts with `#` is a note.

```
..X.....X..
...X...X...
....XXX....
```

- **One-color art** uses `X`, and `x` for a shaded edge. It has no color of
  its own: it takes the color of the text around it, so it reads in both
  themes, as a glyph in a sentence does.
- **Colored art** uses the palette's letters. Leave the outline out: the
  tools add the one cell of `k` round it, as Zyper has.

## The folders

| Folder | What | Drawn as |
|---|---|---|
| `glyphs/` | small icons in the text's color: bug, idea, bell, find, term, check... | the Board's `px()` |
| `toys/` | the pack's toys and marks: bone, ball, frisbee, lock... | the Board's pack page |
| `things/` | colored things: a laptop, the five steps of a Board item | `tools/board-art.py` scenes |

Zyper himself is not here. His head is a shape that the launcher poses (the
tilt, the tongue, a blink), so `tools/zyperdef.py` stays his definition, and
`tools/genzyper.py` draws him for every place (`res/web/zyper*.svg`,
`src/zypermark.h`). The tools here read his head from `res/web/zyper.svg`.

## Who reads it

- **The Board**: `web/portal/tools/gen-header.mjs` makes `glyphs/` and `toys/`
  into `web/portal/src/gen/pixel.js` on every build and test.
- **The site and the blog**: `tools/board-art.py` draws scenes and icons from
  `things/` (`web/portal/public/board/dev-art.svg`, `res/readme/board-step-*.png`).
  `--check` fails when they are stale.
- **The launcher**: `tools/pixelart.py c NAMES...` writes a C header of the
  sprites and the palette, `PIXEL_<FOLDER>_<NAME>` with its `_W` and `_H`:

  ```bash
  python3 tools/pixelart.py c glyphs/bug toys/bone > src/pixelart.h
  ```

  Commit the header with the code that first draws from it.

`tools/pixelart.py` is the one reader: it loads a sprite, adds the outline,
and writes SVG, PNG or C.

## Adding a sprite

1. Draw it as a `.txt` in the folder it belongs to, with the palette's
   letters.
2. Use it: `px("name")` on the Board, a scene in `tools/board-art.py`, or a
   header for the launcher.
3. Run the tool that draws it, and commit what it writes.
