import type { Snapshot } from "../sim/walk.ts";
import { START_OF_WALK } from "../sim/types.ts";

/** The time of day in UTC, such as "09:14". */
export const timeOfDay = (seconds: number): string =>
  new Date((START_OF_WALK + seconds) * 1000).toISOString().slice(11, 16);

export const count = (n: number, one: string, many = `${one}s`): string =>
  `${n.toLocaleString("en")} ${n === 1 ? one : many}`;

export const metres = (n: number | undefined): string =>
  n === undefined ? "unknown" : `${n.toFixed(1)} m`;

export const pointsIn = ({ parts }: Snapshot): number =>
  parts.reduce((sum, part) => sum + part.points.length, 0);

/** The turn codes of the routes app. */
const turns: Record<number, string> = {
  2: "slight right",
  3: "right",
  4: "sharp right",
  5: "turn around",
  6: "sharp left",
  7: "left",
  8: "slight left",
};
export const turnName = (code: number): string => turns[code] ?? "finish";
