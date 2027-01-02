import type { ComponentChildren } from "preact";
import { type Acceleration, SAMPLES_PER_SECOND } from "../sim/types.ts";
import type { Snapshot } from "../sim/walk.ts";
import { wind } from "../shared/format.ts";

const SHOWN = 4 * SAMPLES_PER_SECOND;
const STEP = 3;
const WIDTH = SHOWN * STEP;
const HEIGHT = 120;
const LOW = 500;
const HIGH = 1500;

const strength = ([x, y, z]: Acceleration): number => Math.hypot(x, y, z);
const yOf = (value: number): number =>
  HEIGHT * (1 - (Math.min(Math.max(value, LOW), HIGH) - LOW) / (HIGH - LOW));

/** The signed angle from one direction to another, in degrees. */
const turn = (from: number, to: number): number => ((to - from + 540) % 360) - 180;

export function Motion({ state }: { state: Snapshot }): ComponentChildren {
  const { samples, steps, heading, real } = state;
  const path = samples
    .map((sample, i) => {
      const x = WIDTH - (samples.length - i) * STEP;
      return `${i === 0 ? "M" : "L"}${x} ${yOf(strength(sample)).toFixed(1)}`;
    })
    .join("");
  return (
    <section className="panel stack" aria-labelledby="motion-title">
      <h2 id="motion-title">Counting steps</h2>
      <p className="muted small">
        The motion sensor measures acceleration 50 times a second. The body goes up and down
        with every step, and each wave in the line is one step. The simulated walker moves more
        regularly than a person does.
      </p>
      <svg
        className="plot"
        viewBox={`-40 -12 ${WIDTH + 42} ${HEIGHT + 40}`}
        role="img"
        aria-label="Acceleration over the last four seconds"
      >
        {[500, 1000, 1500].map((n) => (
          <g key={n}>
            <path className="grid" d={`M0 ${yOf(n)}H${WIDTH}`} />
            <text x="-6" y={yOf(n) + 4} text-anchor="end">
              {n / 1000}
            </text>
          </g>
        ))}
        <path className="data" d={path} />
        <text x="0" y={HEIGHT + 22}>
          4 seconds, in g (1 is standing still)
        </text>
      </svg>
      <dl className="numbers">
        <div>
          <dt>Steps counted since power-on</dt>
          <dd>{steps.counted.toLocaleString("en")}</dd>
        </div>
        <div>
          <dt>Steps really taken (simulated)</dt>
          <dd>{steps.real.toLocaleString("en")}</dd>
        </div>
        <div>
          <dt>Compass</dt>
          <dd>{heading === undefined ? "off" : `${Math.round(heading)}° ${wind(heading)}`}</dd>
        </div>
        <div>
          <dt>Compass error now (simulated)</dt>
          <dd>
            {heading === undefined
              ? "unknown"
              : `${Math.abs(turn(real.direction, heading)).toFixed(0)}°`}
          </dd>
        </div>
      </dl>
      <p>
        The compass is off by some degrees: it points to magnetic north, and metal nearby pulls
        at it. The tracker knows how far magnetic north is from true north at this place and
        date, from the World Magnetic Model, and the arrow on its screen takes that into
        account.
      </p>
    </section>
  );
}
