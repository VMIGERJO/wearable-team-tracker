import type { Restart, Snapshot } from "../sim/walk.ts";
import { count, pointsIn, timeOfDay, turnName, walking } from "./format.ts";

interface Message {
  title: string;
  text: string;
  attention: boolean;
}

const restarted = ({ lostSeconds, skippedHalf }: Restart): string =>
  `The last power cut cost ${count(lostSeconds, "second")} of track.${
    skippedHalf ? " The part it was busy saving was only half there, so it got skipped." : ""
  }`;

/** Between two walks. */
function exchanging({ usb: { connected, copying, canErase } }: Snapshot): Message {
  if (!connected) {
    return {
      title: "The cable is out",
      text: `${copying ? "The copy goes on when it is back. " : ""}The tracker waits a minute and then starts to record a new walk.`,
      attention: copying,
    };
  }
  if (!copying && !canErase) {
    return {
      title: "The tracker is empty",
      text: "It records nothing until the cable is out. The walk is still in the routes app.",
      attention: false,
    };
  }
  return {
    title: copying ? "Copying the walk" : "The walk is copied",
    text: canErase
      ? "The tracker can be erased now. It records nothing until the cable is out."
      : "The tracker records nothing until the cable is out.",
    attention: false,
  };
}

/** What goes wrong with the hardware, or was made to go wrong. */
function trouble(state: Snapshot): Message | undefined {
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
      text: `It went off halfway through saving. ${
        state.walker === "path"
          ? "The walker goes on without it, so the track will have a gap"
          : "The walker has no arrow to follow, and waits"
      } until you switch the tracker back on.`,
      attention: true,
    };
  }
  if (!state.recording) return exchanging(state);
  if (state.full) {
    return {
      title: "The memory is full",
      text: "The tracker keeps the oldest part of the walk and stores nothing new. Copying the walk to the routes app and erasing it makes room. The real memory is much larger than the one in this demo.",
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
  return undefined;
}

/** From the warning, or from the button, until the walker is on the path again. */
export const isComingBack = ({ walker, mode, guidance, powered }: Snapshot): boolean =>
  powered && walker === "guided" && mode === "route" && guidance !== undefined;

/** Where the tracker leads the walker, when that is not simply along the path. */
function guiding(state: Snapshot): Message | undefined {
  const { guidance, line, mode, walker } = state;
  if (guidance && isComingBack(state)) {
    return {
      title: `${guidance.isOff ? "Off" : "Back to"} the route, ${walking(guidance.off)}`,
      text: "The tracker warns after three positions in a row more than 36 m away. The walker now follows its arrow to the closest part, and the clock runs slower for a moment.",
      attention: guidance.isOff,
    };
  }
  if (walker === "astray") {
    return {
      title: "A wrong turn",
      text: "The walker hasn't noticed. The tracker warns at the third position in a row that is more than 36 m from the route.",
      attention: false,
    };
  }
  if (walker === "arrived") {
    return {
      title: "Arrived",
      text: "The tracker says so within 15 m, because GPS is not more exact than that. The walker waits here.",
      attention: false,
    };
  }
  if (!guidance || mode === "route" || line.length === 0) return undefined;
  return {
    title: `Going back, ${walking(guidance.toEnd)} to go`,
    text:
      mode === "straight"
        ? "Straight to the place, whatever is in between. A real wearer has to walk around water and fences."
        : "The walker sees no map and follows only the arrow. It leads along the recorded track, without the loops in it.",
    attention: false,
  };
}

/** What matters most at this moment. */
export function message(state: Snapshot): Message {
  return trouble(state) ?? guiding(state) ?? following(state);
}

function following(state: Snapshot): Message {
  const { guidance, lastRestart } = state;
  if (!guidance) {
    return {
      title: `Recording since ${timeOfDay(0)}`,
      text: "The tracker is waiting for its first position.",
      attention: false,
    };
  }
  return {
    title: guidance.isFinished
      ? "At the finish"
      : `Next: ${turnName(guidance.next)}, ${walking(guidance.toNext)}`,
    text: lastRestart
      ? restarted(lastRestart)
      : `${count(pointsIn(state), "point")} stored. The last few are only in memory, until there are ten seconds of them.`,
    attention: false,
  };
}
