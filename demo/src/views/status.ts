import type { Restart, Snapshot } from "../sim/walk.ts";
import { count, pointsIn, timeOfDay } from "./format.ts";

interface Message {
  title: string;
  text: string;
  attention: boolean;
}

const restarted = ({ lostSeconds, skippedHalf }: Restart): string =>
  `The last power cut cost ${count(lostSeconds, "second")} of track.${
    skippedHalf ? " The part it was busy saving was only half there, so it got skipped." : ""
  }`;

/** What matters most at this moment. */
export function message(state: Snapshot): Message {
  if (state.brokenEver > 0) {
    return {
      title: "Stored track damaged",
      text: "That is a bug in the code, because a stored part should survive a power cut.",
      attention: true,
    };
  }
  if (!state.powered) {
    return {
      title: "The power is off",
      text: "It went off halfway through saving. The walker goes on without it, so the track will have a gap until you switch the tracker back on.",
      attention: true,
    };
  }
  if (state.full) {
    return {
      title: "The memory is full",
      text: "The tracker keeps the oldest part of the walk and stores nothing new. The real memory is much larger than the one in this demo.",
      attention: true,
    };
  }
  if (state.gpsBlocked) {
    return {
      title: "No GPS signal",
      text: "Points are now stored without a position. The steps and the compass are stored with them, and a later version will use those to estimate the position.",
      attention: true,
    };
  }
  if (state.jumping) {
    return {
      title: "GPS jumped",
      text: "It says that the walker is more than 200 m away. Nobody walks that fast, so the tracker leaves these positions out.",
      attention: true,
    };
  }
  return {
    title: `Recording since ${timeOfDay(0)}`,
    text: state.lastRestart
      ? restarted(state.lastRestart)
      : `${count(pointsIn(state), "point")} stored. The last few are only in memory, until there are ten seconds of them.`,
    attention: false,
  };
}
