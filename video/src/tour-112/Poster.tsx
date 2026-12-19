/**
 * The README's poster for the 1.1.2 tour, made to read as a video to press:
 * the tour's own frame 0 (the lockup, what ZyperOS is, and the nine
 * handhelds on their shelves, each on its own home) a little dimmed, a big
 * play button in the middle with "Watch the tour" under it, and the tour's
 * length in a badge at the bottom right, as video sites show it.
 */
import React from "react";
import { AbsoluteFill } from "remotion";
import { FPS } from "../timeline";
import { C } from "../r112/pixel";
import { T112 } from "./timeline";
import { Tour112, Tour112Props } from "./Tour112";
import { UI } from "./world";

const BUTTON = 300;
const length = (frames: number) => {
  const s = Math.round(frames / FPS);
  return `${Math.floor(s / 60)}:${String(s % 60).padStart(2, "0")}`;
};

export const TourPoster112: React.FC<Tour112Props> = (props) => (
  <AbsoluteFill>
    <Tour112 {...props} />
    <AbsoluteFill style={{ background: "rgba(17, 19, 16, 0.45)" }} />
    <AbsoluteFill style={{ alignItems: "center", justifyContent: "center", flexDirection: "column", gap: 40 }}>
      <div style={{ width: BUTTON, height: BUTTON, borderRadius: BUTTON / 2, background: C.lime, display: "flex",
        alignItems: "center", justifyContent: "center", border: `10px solid ${C.ink}`, boxShadow: "14px 14px 0 #000" }}>
        <div style={{ width: 0, height: 0, borderTop: "62px solid transparent", borderBottom: "62px solid transparent",
          borderLeft: `100px solid ${C.ink}`, marginLeft: 26 }} />
      </div>
      <div style={{ fontFamily: UI, fontWeight: 700, fontSize: 64, color: C.cream, textShadow: "5px 5px 0 #000",
        padding: "10px 34px", borderRadius: 18, background: "rgba(17, 19, 16, 0.72)" }}>
        Watch the tour
      </div>
    </AbsoluteFill>
    <div style={{ position: "absolute", right: 40, bottom: 36, fontFamily: UI, fontWeight: 700, fontSize: 52,
      color: "#fff", background: "rgba(0, 0, 0, 0.82)", borderRadius: 14, padding: "6px 20px" }}>
      {length(T112.total)}
    </div>
  </AbsoluteFill>
);
