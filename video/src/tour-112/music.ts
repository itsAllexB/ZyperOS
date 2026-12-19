/**
 * The 1.1.2 tour's music: the r/SBCGaming video's (src/r112/music.ts), the
 * launch videos' long cut of "Interstellar Fleet 1" by Zane Little Music
 * (https://opengameart.org/content/interstellar-fleet-1), credited as CC BY
 * 4.0 asks. 130 BPM, 76.5 bars, about 2:21; its sections are in
 * ../kit/songs.ts.
 */
import { BEAT, SONGS } from "../kit/songs";

export const TRACK_T112 = SONGS.interstellarFleet1Long;

/** 13.85 frames at 130 BPM */
export const BEAT_T112 = BEAT(TRACK_T112);
