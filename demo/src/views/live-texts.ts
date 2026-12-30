import type { Snapshot } from "../sim/walk.ts";
import { count, pointsIn, timeOfDay, wind } from "./format.ts";

function gps({ powered, satellites, jumping }: Snapshot): string {
  if (!powered) return "no power";
  if (satellites === 0) return "no signal";
  return jumping ? "jump refused" : count(satellites, "satellite");
}

function steps({ powered, steps: { counted }, heading, standing }: Snapshot): string {
  if (!powered) return "no power";
  if (standing) return "standing still";
  const way = heading === undefined ? "" : `, ${wind(heading)}`;
  return `${count(counted, "step")}${way}`;
}

/** The texts in the drawing that change, by their data-live name. */
export const liveTexts = (state: Snapshot): Record<string, string> => ({
  gps: gps(state),
  steps: steps(state),
  clock: state.powered ? timeOfDay(state.seconds) : "",
  stored: count(pointsIn(state), "point"),
});
