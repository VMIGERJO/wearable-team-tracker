import type { ComponentChildren } from "preact";
import type { Snapshot } from "../sim/walk.ts";
import { metres } from "./format.ts";

const WIDTH = 600;
const HEIGHT = 120;
const MOST = 30;

/** The error over the last ten minutes. A gap means that there was no position. */
function errorPath(errors: Snapshot["errors"]): string {
  let goesOn = false;
  return errors
    .map((error, i) => {
      if (error === undefined) {
        goesOn = false;
        return "";
      }
      const command = goesOn ? "L" : "M";
      goesOn = true;
      return `${command}${WIDTH - errors.length + i} ${(HEIGHT * (1 - Math.min(error, MOST) / MOST)).toFixed(1)}`;
    })
    .join("");
}

export function Gps({ state }: { state: Snapshot }): ComponentChildren {
  const { errors, refused, satellites } = state;
  return (
    <section className="panel stack" aria-labelledby="gps-title">
      <h2 id="gps-title">How far off GPS is</h2>
      <p className="muted small">
        The simulated receiver is a few metres off, and more under trees. The error drifts, so
        an average over a few seconds doesn't remove it. These sizes are estimates. A real
        receiver on a vest still has to be measured.
      </p>
      <dl className="numbers">
        <div>
          <dt>Error now (simulated)</dt>
          <dd>{metres(errors.at(-1))}</dd>
        </div>
        <div>
          <dt>Satellites</dt>
          <dd>{satellites}</dd>
        </div>
        <div>
          <dt>Positions refused</dt>
          <dd>{refused}</dd>
        </div>
      </dl>
      <svg
        className="plot"
        viewBox={`-40 -12 ${WIDTH + 42} ${HEIGHT + 40}`}
        role="img"
        aria-label="Error of the position over the last ten minutes, in metres"
      >
        {[0, 10, 20, 30].map((n) => (
          <g key={n}>
            <path className="grid" d={`M0 ${HEIGHT * (1 - n / MOST)}H${WIDTH}`} />
            <text x="-6" y={HEIGHT * (1 - n / MOST) + 4} text-anchor="end">
              {n}
            </text>
          </g>
        ))}
        <path className="data" d={errorPath(errors)} />
        <text x="0" y={HEIGHT + 22}>
          10 minutes ago, error in m
        </text>
        <text x={WIDTH} y={HEIGHT + 22} text-anchor="end">
          now
        </text>
      </svg>
      <p>
        The tracker refuses a position when nobody could have got there on foot: more than 8 m
        for each second since the last good one, plus a margin of 25 m. A jump that lasts long
        enough is believed after a while, and a slow drift is not noticed at all. While it
        refuses positions, the tracker estimates its own from steps and compass.
      </p>
    </section>
  );
}
