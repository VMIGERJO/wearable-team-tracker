import type { Snapshot } from "../sim/walk.ts";
import { walking, wind } from "../shared/format.ts";
import { needsHelp } from "../shared/teammate.ts";
import { count, pointsIn, timeOfDay, turnName } from "./format.ts";

function gps({ powered, satellites, radius, jumping }: Snapshot): string {
  if (!powered) return "no power";
  if (jumping) return "jump refused";
  if (radius !== undefined) return `gone, within ${walking(radius)}`;
  if (satellites === 0) return "no signal";
  return count(satellites, "satellite");
}

function steps({ powered, steps: { counted }, heading, activity }: Snapshot): string {
  if (!powered) return "no power";
  if (activity === "lying") return "lying still";
  if (activity === "upright") return "standing still";
  const way = heading === undefined ? "" : `, ${wind(heading)}`;
  return activity === "unknown" ? `${count(counted, "step")}${way}` : `${activity}${way}`;
}

/** Short, because it stands below the tracker on a phone as well. */
function guide({ powered, guidance, mode }: Snapshot): string {
  if (!powered) return "no power";
  if (mode === "none") return "no route";
  if (!guidance) return "waits for GPS";
  if (guidance.isOff) return "off the route!";
  if (guidance.isFinished) return mode === "route" ? "finish" : "arrived";
  return mode === "route"
    ? `${turnName(guidance.next) === "finish" ? "finish" : "turn"} in ${walking(guidance.toNext)}`
    : `back: ${walking(guidance.toEnd)}`;
}

function team({ powered, radioBlocked, team: { mates, sos } }: Snapshot): string {
  if (!powered) return "no power";
  const caller = mates.find(needsHelp);
  if (caller) return `${caller.name} needs help`;
  if (sos === "calling") return "SOS is going out";
  if (sos === "confirmed") return "SOS confirmed";
  if (radioBlocked) return "radio blocked";
  return `${mates.filter(({ wasHeard }) => wasHeard).length} of ${mates.length} heard`;
}

/** The texts in the drawing that change, by their data-live name. */
export const liveTexts = (state: Snapshot): Record<string, string> => ({
  gps: gps(state),
  steps: steps(state),
  clock: state.powered ? timeOfDay(state.seconds) : "",
  guide: guide(state),
  team: team(state),
  stored: count(pointsIn(state), "point"),
});
