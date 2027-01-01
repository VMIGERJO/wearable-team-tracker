import type { Restart, Snapshot } from "../sim/walk.ts";
import { ago, walking, wind } from "../shared/format.ts";
import { needsHelp } from "../shared/teammate.ts";
import { settings } from "../sim/team.ts";
import { count, pointsIn, timeOfDay, turnName } from "./format.ts";

const windNames: Record<string, string> = {
  N: "north",
  NE: "northeast",
  E: "east",
  SE: "southeast",
  S: "south",
  SW: "southwest",
  W: "west",
  NW: "northwest",
};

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

/** Someone asks for help: a teammate, or the wearer. */
function calling({ team, radioBlocked }: Snapshot): Message | undefined {
  const caller = team.mates.find(needsHelp);
  if (caller) {
    const { name, distance, direction, age } = caller;
    return {
      title: `${name} calls for help`,
      text: `${
        distance === undefined
          ? "The distance is unknown."
          : `${walking(distance)} to the ${windNames[wind(direction)]}, ${ago(age)}.`
      } The tracker has confirmed the call by itself, so ${name} knows that it arrived.`,
      attention: true,
    };
  }
  if (team.sos === "calling") {
    return {
      title: "Calling for help",
      text: radioBlocked
        ? "Nothing gets out, so nobody can confirm. The tracker keeps trying, also after a power cut."
        : "The last position goes out every time it is this tracker's turn, until a teammate's tracker confirms.",
      attention: true,
    };
  }
  if (team.sos === "confirmed") {
    return {
      title: "The call has arrived",
      text: `The tracker of ${team.confirmedBy ?? "a teammate"} confirmed it. Everyone in the team sees the call until the button is held again.`,
      attention: false,
    };
  }
  return undefined;
}

/** Much gets lost between the trackers. */
function weak({ weakSignals, team }: Snapshot): Message | undefined {
  if (!weakSignals) return undefined;
  const { setting, nextSetting } = team;
  const next = settings[nextSetting]?.name.toLowerCase();
  if (setting !== nextSetting) {
    return {
      title: `Changing to the ${next} setting`,
      text: "A tracker missed too many messages and proposed this. The others repeat it, and everyone changes at the same moment, within four minutes.",
      attention: true,
    };
  }
  if (setting === 0) {
    return {
      title: "Weak signals",
      text: "Many messages get lost. A tracker proposes another radio setting when it misses four of the last ten messages of one teammate.",
      attention: true,
    };
  }
  return {
    title: `The team uses the ${next} setting`,
    text: "Open dots on the map are positions whose own message got lost. Each message also has the two positions before it.",
    attention: false,
  };
}

/** A route goes to the others by radio. */
function sharing({ team, matesWithRoute }: Snapshot): Message | undefined {
  const { active, sent, count: all, needed } = team.sharing;
  if (!active) return undefined;
  return {
    title: `Sending the route, piece ${Math.min(sent + 1, all)} of ${all}`,
    text: `${matesWithRoute} of ${team.mates.length} teammates have all of it. Any ${needed} pieces are enough, so a lost one doesn't have to be sent again.`,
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
  const call = calling(state);
  if (call) return call;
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
  if (state.radioBlocked) {
    return {
      title: "No radio",
      text: "The tracker keeps the last positions it heard, and their age goes up. It goes on sending, because it can't know that nobody hears it.",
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

function repeated({ repeating }: Snapshot): Message | undefined {
  if (!repeating) return undefined;
  return {
    title: "An old message came again",
    text: "Someone recorded a message of Anna and sent it again. The seal is right, but the number was used before, so the tracker refuses it.",
    attention: false,
  };
}

/** What matters most at this moment. */
export function message(state: Snapshot): Message {
  return (
    trouble(state) ??
    repeated(state) ??
    sharing(state) ??
    weak(state) ??
    guiding(state) ??
    following(state)
  );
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
