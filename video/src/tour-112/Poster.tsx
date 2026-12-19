/**
 * The README's poster for the 1.1.2 tour: the tour's own frame 0 (the
 * lockup, what ZyperOS is, and the nine handhelds on their shelves, each on its
 * own home), with a play button and "Watch the tour" at the top right, so the
 * picture reads as a video to press.
 */
import React from "react";
import { AbsoluteFill } from "remotion";
import { C } from "../r112/pixel";
import { Tour112, Tour112Props } from "./Tour112";
import { UI } from "./world";

export const TourPoster112: React.FC<Tour112Props> = (props) => (
  <AbsoluteFill>
    <Tour112 {...props} />
    <div style={{ position: "absolute", left: 1404, top: 50, display: "flex", alignItems: "center", gap: 26 }}>
      <div style={{ width: 112, height: 112, borderRadius: 56, background: C.lime, display: "flex", alignItems: "center",
        justifyContent: "center", boxShadow: "6px 6px 0 #000" }}>
        <div style={{ width: 0, height: 0, borderTop: "26px solid transparent", borderBottom: "26px solid transparent",
          borderLeft: `40px solid ${C.ink}`, marginLeft: 10 }} />
      </div>
      <div style={{ fontFamily: UI, fontWeight: 700, fontSize: 48, lineHeight: 1.05, color: C.cream, textShadow: "4px 4px 0 #000" }}>
        Watch<br />the tour
      </div>
    </div>
  </AbsoluteFill>
);
