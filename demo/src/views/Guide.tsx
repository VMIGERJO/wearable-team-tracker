import type { ComponentChildren } from "preact";
import type { Snapshot } from "../sim/walk.ts";
import { walking } from "../shared/format.ts";
import { metres, turnName } from "./format.ts";

const ROUTE_LIMIT = "36 m";
const BACK_LIMIT = "21 m";

function heading({ guidance, mode, powered }: Snapshot): string {
  if (!powered) return "No power";
  if (!guidance) return "No position";
  if (guidance.isOff) return "Off the route";
  if (guidance.isFinished) return "Arrived";
  if (mode !== "route") return `Back, ${walking(guidance.toEnd)}`;
  const turn = turnName(guidance.next);
  return `${turn.charAt(0).toUpperCase()}${turn.slice(1)} in ${walking(guidance.toNext)}`;
}

/** What the tracker tells its wearer. */
export function Guide({ state }: { state: Snapshot }): ComponentChildren {
  const { guidance, mode } = state;
  return (
    <section className="panel stack" aria-labelledby="guide-title">
      <h2 id="guide-title">What the tracker tells the wearer</h2>
      <div className="guide">
        <svg viewBox="-50 -50 100 100" role="img" aria-label="Arrow">
          <circle r="46" />
          {guidance && (
            <path d="M0 -34L22 24L0 12L-22 24z" transform={`rotate(${guidance.arrow})`} />
          )}
        </svg>
        <strong>{heading(state)}</strong>
      </div>
      <dl className="numbers">
        <div>
          <dt>{mode === "route" ? "To the finish" : "To the place"}</dt>
          <dd>{guidance ? walking(guidance.toEnd) : "unknown"}</dd>
        </div>
        {mode !== "straight" && (
          <div>
            <dt>{mode === "route" ? "From the route" : "From the track"}</dt>
            <dd>{metres(guidance?.off)}</dd>
          </div>
        )}
      </dl>
      <p>
        The arrow is seen from the walker: up means straight on. It points to a spot 20 m ahead
        on the route, or to the closest part of it when the walker is off. One bad position is
        not a wrong turn, so the warning waits for three in a row that are more than{" "}
        {ROUTE_LIMIT} away. It stays until the walker is within {BACK_LIMIT}.
      </p>
      <p>
        The route is a file made by my routes app, in the format that it sends to a watch. For
        the way back, the tracker reads its own track from the memory chip and turns it around.
        Where the track came past the same place twice, it leaves out the loop in between.
      </p>
      <p>
        Without GPS the arrow goes on from the estimated position. The warning then also waits
        until the walker is outside the circle, so a wrong turn is noticed later. The way back
        over an estimated part of the track is as far off as the estimate was.
      </p>
      <p className="muted small">
        There is no code for a real screen yet. This panel shows the numbers that the screen
        will get.
      </p>
    </section>
  );
}
