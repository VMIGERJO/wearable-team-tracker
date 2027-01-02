import type { ComponentChildren } from "preact";
import type { Snapshot } from "../sim/walk.ts";
import { walking } from "../shared/format.ts";
import { metres } from "./format.ts";

const WIDTH = 600;
const HEIGHT = 120;
const LEAST = 50;

type Estimates = Snapshot["estimates"];

/** Pieces of the last ten minutes in which the position was estimated. */
function stretches(estimates: Estimates): { from: number; to: number }[] {
  const out: { from: number; to: number }[] = [];
  for (const [i, estimate] of estimates.entries()) {
    const last = out.at(-1);
    if (!estimate) continue;
    if (last?.to === i - 1) last.to = i;
    else out.push({ from: i, to: i });
  }
  return out;
}

function Plot({ estimates }: { estimates: Estimates }): ComponentChildren {
  const largest = Math.max(LEAST, ...estimates.map((one) => one?.radius ?? 0));
  const most = Math.ceil(largest / 50) * 50;
  const at = (i: number, value: number): string =>
    `${WIDTH - estimates.length + i} ${(HEIGHT * (1 - Math.min(value, most) / most)).toFixed(1)}`;
  const pieces = stretches(estimates).map(({ from, to }) => {
    const seconds = Array.from({ length: to - from + 1 }, (_, i) => from + i);
    const along = (value: "error" | "radius"): string =>
      seconds.map((i) => at(i, estimates[i]?.[value] ?? 0)).join("L");
    return {
      circle: `M${at(from, 0)}L${along("radius")}L${at(to, 0)}z`,
      error: `M${along("error")}`,
    };
  });
  return (
    <svg
      className="plot"
      viewBox={`-40 -12 ${WIDTH + 42} ${HEIGHT + 40}`}
      role="img"
      aria-label="Radius of the circle and real error of the estimate over the last ten minutes, in metres"
    >
      <path className="circle" d={pieces.map(({ circle }) => circle).join("")} />
      {[0, most / 2, most].map((n) => (
        <g key={n}>
          <path className="grid" d={`M0 ${HEIGHT * (1 - n / most)}H${WIDTH}`} />
          <text x="-6" y={HEIGHT * (1 - n / most) + 4} text-anchor="end">
            {n}
          </text>
        </g>
      ))}
      <path className="data" d={pieces.map(({ error }) => error).join("")} />
      <text x="0" y={HEIGHT + 22}>
        10 minutes ago, in m
      </text>
      <text x={WIDTH} y={HEIGHT + 22} text-anchor="end">
        now
      </text>
    </svg>
  );
}

/** How the position goes on when GPS is gone, and how good it is. */
export function WithoutGps({ state }: { state: Snapshot }): ComponentChildren {
  const { estimates, radius, stepLength } = state;
  const last = estimates.at(-1);
  return (
    <section className="panel stack" aria-labelledby="without-title">
      <h2 id="without-title">Position without GPS</h2>
      <p>
        While GPS works, the tracker learns how far this walker gets with a step and how far the
        compass is off in each direction. When GPS is gone, it adds up the steps in the
        direction that the compass gives. Small errors add up too, so the circle grows with
        every step until GPS is back.
      </p>
      <dl className="numbers">
        <div>
          <dt>Radius of the circle</dt>
          <dd>{radius === undefined ? "GPS works" : walking(radius)}</dd>
        </div>
        <div>
          <dt>Error of the estimate (simulated)</dt>
          <dd>{last ? metres(last.error) : "none now"}</dd>
        </div>
        <div>
          <dt>Length of a step, learned</dt>
          <dd>{stepLength === undefined ? "unknown" : `${stepLength.toFixed(2)} m`}</dd>
        </div>
      </dl>
      {estimates.some(Boolean) ? (
        <>
          <Plot estimates={estimates} />
          <ul className="legend">
            <li className="track">Real error</li>
            <li className="doubt">Radius of the circle</li>
          </ul>
        </>
      ) : (
        <p className="muted small">Block GPS, and a chart of the error appears here.</p>
      )}
      <p>
        In 1,000 other simulated walks, each with another walker, 98% stayed inside the circle
        for the whole first kilometre. After that kilometre 91% of the estimates were at most
        100 m off. Those walkers had 5 to 30 minutes of GPS before. After only one minute of GPS
        the tracker has learned little, and the circle is much larger.
      </p>
      <p className="muted small">
        The errors of the simulated compass and the differences between walkers are estimates. A
        real compass next to a belt buckle or a radio may do worse, which only a walk with the
        real device can tell.
      </p>
    </section>
  );
}
