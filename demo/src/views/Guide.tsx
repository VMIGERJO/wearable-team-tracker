import type { ComponentChildren } from "preact";
import { walking } from "../shared/format.ts";
import { metres } from "./format.ts";
import { TrackerScreen } from "./TrackerScreen.tsx";
import type { WalkControl } from "./use-walk.ts";

const ROUTE_LIMIT = "36 m";
const BACK_LIMIT = "21 m";

/** What the tracker tells its wearer. */
export function Guide({ control }: { control: WalkControl }): ComponentChildren {
  const { guidance, mode } = control.state;
  return (
    <section className="panel stack" aria-labelledby="guide-title">
      <h2 id="guide-title">What the tracker tells the wearer</h2>
      <TrackerScreen control={control} />
      <p>
        These are the dots of the screen, drawn by the code of the tracker. A short press goes
        to the next page, such as the list of teammates. Holding the button does what the page
        offers. On the page that leads back to the start, the walker then turns around. After a
        press the clock runs slower, so that there is time to read.
      </p>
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
    </section>
  );
}
