import type { ComponentChildren } from "preact";
import type { Snapshot } from "../sim/walk.ts";
import { count, pointsIn } from "./format.ts";

const COLUMNS = 64;
const CELL = 10;

const placeOf = (slot: number): [x: number, y: number] => [
  (slot % COLUMNS) * CELL,
  Math.floor(slot / COLUMNS) * CELL,
];

/** One path for all squares of a kind, because a thousand elements would be slow. */
const squares = (slots: readonly number[]): string =>
  slots
    .map((slot) => {
      const [x, y] = placeOf(slot);
      return `M${x + 1} ${y + 1}h8v8h-8z`;
    })
    .join("");

/** A half-written slot is a cross and one without position has a dash, so not only colour tells. */
const crosses = (slots: readonly number[]): string =>
  slots
    .map((slot) => {
      const [x, y] = placeOf(slot);
      return `M${x + 2} ${y + 2}l6 6M${x + 8} ${y + 2}l-6 6`;
    })
    .join("");
const dashes = (slots: readonly number[]): string =>
  slots
    .map((slot) => {
      const [x, y] = placeOf(slot);
      return `M${x + 2.5} ${y + 5}h5`;
    })
    .join("");

export function Memory({ state }: { state: Snapshot }): ComponentChildren {
  const { parts, saved, torn, capacity, used } = state;
  const free = Array.from({ length: capacity - used }, (_, i) => used + i);
  const whole = [...parts, ...saved].map(({ slot }) => slot);
  const without = parts
    .filter((part) => part.points.every((point) => point === undefined))
    .map((part) => part.slot);
  return (
    <section className="panel memory stack" aria-labelledby="memory-title">
      <h2 id="memory-title">Memory chip</h2>
      <p className="muted small">
        Each square holds ten seconds of the walk, and new ones are always added at the end. A
        checksum in each square also covers the one before it, so a half-written square gets
        noticed after a power cut. The first square is the start of the walk, and a saved place
        takes a square too.
      </p>
      <svg
        viewBox={`0 0 ${COLUMNS * CELL} ${Math.ceil(capacity / COLUMNS) * CELL}`}
        role="img"
        aria-label="Map of the memory"
      >
        <path className="free" d={squares(free)} />
        <path className="record" d={squares([0, ...whole])} />
        <path className="unmeasured" d={dashes(without)} />
        <path className="torn" d={crosses(torn)} />
      </svg>
      <ul className="legend">
        <li className="record">{count(pointsIn(state), "point")} stored</li>
        <li className="unmeasured">{without.length} without a position</li>
        <li className="torn">{torn.length} half-written, skipped</li>
        <li className="free">{free.length.toLocaleString("en")} free</li>
      </ul>
    </section>
  );
}

const fields: [bytes: string, text: string][] = [
  ["0 to 3", "A marker, the version, which points have a position, and how many points"],
  ["4 to 7", "The time of the first point"],
  ["8 to 15", "The first position"],
  ["16 to 27", "The other four positions, as the difference with the first"],
  ["28 to 31", "Steps, compass direction and the number of the walk"],
  ["32 to 63", "The checksum (SHA-256)"],
];

export function Layout(): ComponentChildren {
  return (
    <section className="panel stack">
      <p>
        Five points take 64 bytes, so twelve hours take 277 kB. The tests record a walk of
        twelve hours and read every point back.
      </p>
      <table>
        <thead>
          <tr>
            <th scope="col">Bytes</th>
            <th scope="col">Contents</th>
          </tr>
        </thead>
        <tbody>
          {fields.map(([bytes, text]) => (
            <tr key={bytes}>
              <td className="bytes">{bytes}</td>
              <td>{text}</td>
            </tr>
          ))}
        </tbody>
      </table>
      <p>
        The log itself comes from{" "}
        <a href="https://github.com/VMIGERJO/device-kit">device-kit</a>, code that this project
        shares with the <a href="https://coldchain.jordivanmigerode.be/">cold chain logger</a>.
      </p>
    </section>
  );
}
