import type { ComponentChildren } from "preact";
import { showPicture } from "./show-picture.ts";
import { message } from "./status.ts";
import type { WalkControl } from "./use-walk.ts";
import type { Part } from "./views.ts";

/** Sits in a `beside` with the chart or map that it changes. */
export function Try({ control }: { control: WalkControl }): ComponentChildren {
  const { state, act, running, setRunning, startOver } = control;
  const { powered, gpsBlocked, jumping, standing } = state;
  const things: { part: Part; on: boolean; label: string; text: string; run: () => void }[] = [
    {
      part: "track",
      on: !powered,
      label: powered ? "Cut the power" : "Power back on",
      text: "The track on the map gets a gap. What was stored has to come back.",
      run: () => act((walk) => (powered ? walk.cutPower() : walk.switchOn())),
    },
    {
      part: "gps",
      on: gpsBlocked,
      label: gpsBlocked ? "Bring GPS back" : "Block GPS",
      text: "The track stops, but steps and compass go on.",
      run: () => act((walk) => walk.setGpsBlocked(!gpsBlocked)),
    },
    {
      part: "tracker",
      on: jumping,
      label: "Make GPS jump",
      text: "Crosses far from the path are positions that the tracker refuses.",
      run: () => act((walk) => walk.jumpGps()),
    },
    {
      part: "motion",
      on: standing,
      label: standing ? "Walk on" : "Stand still",
      text: "The step count stops. GPS keeps drifting around the spot.",
      run: () => act((walk) => walk.setStanding(!standing)),
    },
  ];
  return (
    <section className="panel try" aria-labelledby="try-title">
      <div className="try-head">
        <h2 id="try-title">Try something</h2>
        <div className="row">
          <button type="button" className="plain" onClick={() => setRunning(!running)}>
            {running ? "Pause" : "Continue"}
          </button>
          <button type="button" className="plain" onClick={startOver}>
            Start over
          </button>
        </div>
      </div>
      {/* The strip above has room for the title only on a phone. */}
      <p className="status-text small">{message(state).text}</p>
      <ul>
        {things.map(({ part, on, label, text, run }, place) => (
          <li key={part} style={{ "--place": place }}>
            <button
              type="button"
              className={on ? "is-on" : "quiet"}
              onClick={(event) => {
                run();
                showPicture(event.currentTarget);
              }}
            >
              {label}
            </button>
            <span className="muted small">
              <b>{label}: </b>
              {text}
            </span>
          </li>
        ))}
      </ul>
    </section>
  );
}
