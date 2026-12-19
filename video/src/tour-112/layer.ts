/**
 * The full-frame layer over the room ("lineup", timeline.ts's `layer`), the
 * r/SBCGaming video's (src/r112/layer.ts) laid out for 16:9: the
 * room's wall again, with two pixel shelves, and the nine handhelds ZyperOS
 * runs on in pixel art (./hand.ts, one art pixel a millimetre, all to one
 * scale), each screen showing the launcher's own home for that handheld
 * (Reddit112.tsx lays the pictures from `layerPics` over the screens). The
 * back canvas is drawn under the pictures, the front one over them.
 */
import { Hand } from "../kit/hands";
import { centred as centredKit, put as putKit, rowSlots, screenOf, shelf as shelfKit, wall as wallKit, WALL } from "../kit/shelves";
import { C, clamp, Ctx } from "../r112/pixel";
import { SceneR, SCENES_R, T112 } from "./timeline";
import { drawBand, H, Now, PANEL, PIX, stepped, UI as UIF, unjoin, W } from "./world";

export type Pic = { src: string; x: number; y: number; w: number; h: number };

/* ---------- the nine on their shelves, two video pixels an art pixel ---------- */
const S = 2;
const ROWS: { ids: string[]; foot: number }[] = [
  { ids: ["pixel2", "r36s", "rgb20s", "g350", "brick", "brickpro"], foot: 548 },
  { ids: ["rg35xxsp", "smartpro", "smartpros"], foot: 966 },
];
/** The lockup (img/lockup.png, 1405 x 400, for a dark ground) at the top left */
const LOCKUP = { x: 52, y: 26, w: 562, h: 160 };
/** The poster: they stand from frame 0, and
 * each hops on its shelf half a beat after the one before, its name lit while it does */
const ORDER = ["pixel2", "r36s", "rgb20s", "g350", "brick", "brickpro", "rg35xxsp", "smartpro", "smartpros"];
const hopAt = (id: string) => 0.05 + ORDER.indexOf(id) * 0.4;
const fall = (id: string, sc: SceneR, b: number) => {
  if (sc.id !== "open") return { show: true, dy: 0, lit: false };
  const k = (b - hopAt(id)) / 0.4;
  if (k < 0 || k >= 1) return { show: true, dy: 0, lit: k >= 1 };
  return { show: true, dy: [0, -16, -26, -16, -6, 0][Math.floor(k * 6)], lit: true };
};
type Slot = { hand: Hand; x: number; y: number; cx: number; foot: number; show: boolean; s: number; lit?: boolean };
function lineup(sc: SceneR, b: number): Slot[] {
  return ROWS.flatMap((row) => rowSlots(row.ids, row.foot, S, W, (id) => fall(id, sc, b).dy)
    .map((sl) => ({ ...sl, show: fall(sl.hand.id, sc, b).show, lit: fall(sl.hand.id, sc, b).lit })));
}

/** The pictures over the handhelds' screens: each one's own home */
export function layerPics(n: Now): Pic[] {
  const { sc, b } = n;
  const slots = sc.layer === "lineup" ? lineup(sc, b) : sc.layer === "kin" ? kinSlots(b) : [];
  const pics: Pic[] = slots.filter((s) => s.show).map((s) => ({
    src: `img/hh/home-${s.hand.id}.png`, ...screenOf(s),
  }));
  if (sc.layer === "lineup") pics.push({ src: "img/lockup.png", ...LOCKUP });
  return pics;
}


/* ---------- the R36S card's kin ("kin"): three handhelds on one shelf, then the clone boards ---------- */
const KS = 2, KIN = ["r36splus", "r36h", "r46h"], KIN_FOOT = 470;
function kinSlots(b: number): Slot[] {
  const drop = (i: number) => {
    const at = 0.1 + i * 0.3, k = stepped(clamp((b - at) / 0.3, 0, 1), 6);
    return { show: b >= at, dy: b < at ? 0 : [-90, -60, -30, 0, -8, 0, 0][Math.round(k * 6)] };
  };
  return rowSlots(KIN, KIN_FOOT, KS, PANEL, (id) => drop(KIN.indexOf(id)).dy).map((sl, i) => ({ ...sl, show: drop(i).show }));
}
/** The clone boards the R36S card has rows for (the 1.1.2 notes), a pill each, half a beat apart from beat 4 */
const CLONES = ["R36XX", "K36", "R36 Ultra", "Soy Sauce (Y3506)", "G80C and G80CA", "R36S-V12 clones"];
const UI = '"ZyMenu", Lexend, sans-serif';

/* ---------- the back: the wall, the shelves, the handhelds ---------- */
const wall = (c: Ctx) => wallKit(c, W, H);
const shelf = (c: Ctx, y: number) => shelfKit(c, y, 24, W - 24);
const put = putKit;

export function drawLayerBack(c: Ctx, n: Now) {
  const { sc, b } = n;
  c.clearRect(0, 0, W, H);
  if (!sc.layer) return;
  c.imageSmoothingEnabled = false;
  wall(c);
  if (sc.layer === "lineup") {
    for (const row of ROWS) shelf(c, row.foot);
    for (const s of lineup(sc, b)) if (s.show) put(c, s);
  } else if (sc.layer === "kin") {
    shelf(c, KIN_FOOT);
    for (const s of kinSlots(b)) if (s.show) put(c, s);
  }
}

/* ---------- the front: the names, the title, the band ---------- */
const centred = (c: Ctx, text: string, x: number, y: number, size: number, color: string, weight = 700, face = PIX) =>
  centredKit(c, text, x, y, size, color, face, weight);

export function drawLayerFront(c: Ctx, n: Now) {
  const { sc, b } = n;
  c.clearRect(0, 0, W, H);
  if (!sc.layer) return;
  c.imageSmoothingEnabled = false;
  if (sc.layer === "lineup") {
    for (const s of lineup(sc, b)) if (s.show) centred(c, s.hand.name, s.cx, s.foot + 54, 30, s.lit ? C.lime : C.cream, 600, UIF);
    if (sc.id === "open") {
      // the poster: what it is, beside the lockup, standing from frame 0
      c.font = `700 46px ${PIX}`;
      [["Free, open-source firmware", 98], ["for retro handhelds", 154]].forEach(([tx, y]) => {
        c.fillStyle = "#000"; c.fillText(unjoin(tx as string), 694, (y as number) + 4);
        c.fillStyle = C.lime; c.fillText(unjoin(tx as string), 690, y as number);
      });
    }
  }
  if (sc.layer === "kin") {
    for (const s of kinSlots(b)) if (s.show) centred(c, s.hand.name, s.cx, s.foot + 56, 34, C.cream, 600, UIF);
    if (b >= 1) centred(c, "And the clone boards", PANEL / 2, 650, 48, C.lime, 700);
    // the pills, in rows, centred
    c.font = `700 34px ${UI}`;
    const pw = CLONES.map((t) => c.measureText(t).width + 40), rows: number[][] = [[0, 1, 2], [3, 4], [5]];
    rows.forEach((row, r) => {
      const tw = row.reduce((a, i) => a + pw[i], 0) + 18 * (row.length - 1);
      let x = (PANEL - tw) / 2;
      row.forEach((i) => {
        const at = 1.2 + i * 0.3, y = 700 + r * 86;
        if (b >= at) {
          const pop = [0.6, 1.12, 1][Math.min(2, Math.floor((b - at) * 10))];
          c.save(); c.translate(x + pw[i] / 2, y + 30); c.scale(pop, pop);
          c.fillStyle = "#000"; c.fillRect(-pw[i] / 2 + 5, -25, pw[i], 60);
          c.fillStyle = "#2b303d"; c.fillRect(-pw[i] / 2, -30, pw[i], 60);
          c.fillStyle = C.lime; c.fillRect(-pw[i] / 2, -30, pw[i], 3); c.fillRect(-pw[i] / 2, 27, pw[i], 3);
          c.fillRect(-pw[i] / 2, -30, 3, 60); c.fillRect(pw[i] / 2 - 3, -30, 3, 60);
          c.font = `700 34px ${UI}`; c.textAlign = "center"; c.fillStyle = C.cream; c.fillText(CLONES[i], 0, 12); c.textAlign = "left";
          c.restore();
        }
        x += pw[i] + 18;
      });
    });
  }
  if (sc.label) drawBand(c, n);
  // a pixel dissolve from the room into the layer, over its first five frames
  const into = n.frame - T112.starts[n.i];
  if (n.i > 0 && into < 5 && !SCENES_R[n.i - 1].layer) {
    const blk = 54;
    c.fillStyle = WALL;
    for (let by = 0; by * blk < H; by++) for (let bx = 0; bx * blk < W; bx++)
      if (((bx * 7 + by * 13) % 5) / 5 >= into / 5) c.fillRect(bx * blk, by * blk, blk, blk);
  }
}
