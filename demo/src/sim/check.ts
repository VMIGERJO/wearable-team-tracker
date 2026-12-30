import { SECONDS_PER_POINT, type TrackPart } from "./types.ts";

/** What a device found in its flash after a power cut, compared with what was there before. */
export interface RestartCheck {
  /** Parts that were stored before the cut and are now gone or different. Must be 0. */
  broken: number;
  /** Seconds between the last stored point and the cut. TT-14 allows ten. */
  lostSeconds: number;
}

const same = (a: TrackPart, b: TrackPart | undefined): boolean =>
  JSON.stringify(a) === JSON.stringify(b);

/** `cutAt` is the moment of the cut, on both clocks of the device. */
export function checkRestart(
  before: readonly TrackPart[],
  after: readonly TrackPart[],
  cutAt: { unix: number; uptime: number },
): RestartCheck {
  const broken = before.filter((part, i) => !same(part, after[i])).length;
  const last = after.at(-1);
  if (!last) return { broken, lostSeconds: cutAt.uptime };
  const end = last.time + (last.points.length - 1) * SECONDS_PER_POINT;
  const sinceEnd = (last.clockWasSet ? cutAt.unix : cutAt.uptime) - end;
  // Nothing before the power came on can be lost by this cut.
  return { broken, lostSeconds: Math.min(sinceEnd, cutAt.uptime) };
}
