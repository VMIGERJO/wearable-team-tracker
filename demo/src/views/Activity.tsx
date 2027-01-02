import type { ComponentChildren } from "preact";
import type { Activity } from "../sim/types.ts";
import type { ActivityAt, Snapshot } from "../sim/walk.ts";

const WIDTH = 600;
const HEIGHT = 120;
const SECONDS = 300;
/** From the top of the chart to the bottom. */
const levels = ["running", "walking", "upright", "lying"] as const;
const names: Record<Activity, string> = {
  unknown: "Not known yet",
  lying: "Lying still",
  upright: "Standing or sitting still",
  walking: "Walking",
  running: "Running",
};
const shortNames: Record<(typeof levels)[number], string> = {
  running: "run",
  walking: "walk",
  upright: "still",
  lying: "lie",
};

/** On the two people of tests/activity_test.cpp. docs/test-report-m7.md has the same numbers. */
const results = [
  { name: "Lying still", seconds: 474, right: 445 },
  { name: "Walking", seconds: 570, right: 561 },
  { name: "Running", seconds: 407, right: 373 },
];

const yOf = (level: number): number => (HEIGHT * (level + 0.5)) / levels.length;

/** A line that jumps from one activity to the next, with a gap where it is unknown. */
function line(log: readonly ActivityAt[], which: keyof ActivityAt): string {
  let path = "";
  let isDrawing = false;
  for (const [i, at] of log.entries()) {
    const level = levels.findIndex((name) => name === at[which]);
    const x = ((SECONDS - log.length + i) * WIDTH) / SECONDS;
    if (level >= 0) path += `${isDrawing ? "L" : "M"}${x} ${yOf(level)}h${WIDTH / SECONDS}`;
    isDrawing = level >= 0;
  }
  return path;
}

function Plot({ log }: { log: readonly ActivityAt[] }): ComponentChildren {
  return (
    <svg
      className="plot"
      viewBox={`-60 -4 ${WIDTH + 62} ${HEIGHT + 32}`}
      role="img"
      aria-label="What the walker did in the last five minutes, and what the tracker made of it"
    >
      {levels.map((name, level) => (
        <g key={name}>
          <path className="grid" d={`M0 ${yOf(level)}H${WIDTH}`} />
          <text x="-6" y={yOf(level) + 4} text-anchor="end">
            {shortNames[name]}
          </text>
        </g>
      ))}
      <path className="truth" d={line(log, "real")} />
      <path className="data" d={line(log, "recognised")} />
      <text x="0" y={HEIGHT + 22}>
        5 minutes ago
      </text>
      <text x={WIDTH} y={HEIGHT + 22} text-anchor="end">
        now
      </text>
    </svg>
  );
}

/** What the wearer does, as the AI model in the tracker sees it. */
export function ActivityPanel({ state }: { state: Snapshot }): ComponentChildren {
  const { activity, activityLog } = state;
  return (
    <section className="panel stack" aria-labelledby="activity-title">
      <h2 id="activity-title">{names[activity]}</h2>
      <Plot log={activityLog} />
      <ul className="legend">
        <li className="track">What the tracker says</li>
        <li className="truth">What the walker does (simulated)</li>
      </ul>
      <p>
        A small neural network looks at the last 2.6 seconds of movement and picks one of four
        answers. It has 2,140 trained numbers, which take 8.6 kB. First the tracker has to see
        some steps, to learn which way is up on this vest. Without that it can't tell lying from
        standing.
      </p>
      <p>
        The network learned from recordings of six real people with a sensor on the chest, and
        was tested on two others:
      </p>
      <table className="scores">
        <thead>
          <tr>
            <th scope="col">What they did</th>
            <th scope="col">Seconds</th>
            <th scope="col">Recognised</th>
          </tr>
        </thead>
        <tbody>
          {results.map(({ name, seconds, right }) => (
            <tr key={name}>
              <th scope="row">{name}</th>
              <td>{seconds}</td>
              <td>{`${((100 * right) / seconds).toFixed(0)}%`}</td>
            </tr>
          ))}
        </tbody>
      </table>
      <p>
        Nearly all mistakes are in the first or last ten seconds, when someone was still getting
        down or had already stopped running. Three limits set by hand, on posture and bounce, do
        just as well on these people.
      </p>
      <p className="muted small">
        The recordings are from{" "}
        <a href="https://archive.ics.uci.edu/dataset/231/pamap2+physical+activity+monitoring">
          PAMAP2
        </a>{" "}
        by Attila Reiss (CC BY 4.0). The walker on this page is simulated, and it has not been
        tried with the sensor of a real tracker.
      </p>
    </section>
  );
}
