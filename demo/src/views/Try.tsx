import type { ComponentChildren } from "preact";
import type { Snapshot, Walk } from "../sim/walk.ts";
import { showPicture } from "./show-picture.ts";
import { message } from "./status.ts";
import type { WalkControl } from "./use-walk.ts";

export type ThingName =
  | "power"
  | "gps"
  | "jump"
  | "stand"
  | "wrong-turn"
  | "back"
  | "save"
  | "straight"
  | "cable"
  | "copy"
  | "erase";

interface Thing {
  label: string;
  /** What to watch for. */
  text: string;
  on?: boolean;
  disabled?: boolean;
  run: (walk: Walk) => void;
}

const isGoingBack = ({ mode }: Snapshot): boolean => mode === "back" || mode === "straight";
/** The newest saved place, or the start of the walk. */
const targetOf = ({ saved }: Snapshot): number => saved.length;

const things: Record<ThingName, (state: Snapshot) => Thing> = {
  power: ({ powered }) => ({
    label: powered ? "Cut the power" : "Power back on",
    text: "The track on the map gets a gap. What was stored has to come back.",
    on: !powered,
    run: (walk) => (powered ? walk.cutPower() : walk.switchOn()),
  }),
  gps: ({ gpsBlocked }) => ({
    label: gpsBlocked ? "Bring GPS back" : "Block GPS",
    text: "The track stops, and so does the arrow. Steps and compass go on.",
    on: gpsBlocked,
    run: (walk) => walk.setGpsBlocked(!gpsBlocked),
  }),
  jump: ({ jumping }) => ({
    label: "Make GPS jump",
    text: "Crosses far from the path are positions that the tracker refuses.",
    on: jumping,
    run: (walk) => walk.jumpGps(),
  }),
  stand: ({ standing }) => ({
    label: standing ? "Walk on" : "Stand still",
    text: "The step count stops. GPS keeps drifting around the spot.",
    on: standing,
    run: (walk) => walk.setStanding(!standing),
  }),
  "wrong-turn": ({ walker, guidance, mode }) => ({
    label: "Take a wrong turn",
    text: "The walker leaves the path, until the tracker warns and points back.",
    on: walker === "astray" || guidance?.isOff === true,
    disabled: !guidance || mode === "straight" || walker === "arrived",
    run: (walk) => walk.takeWrongTurn(),
  }),
  back: (state) => ({
    label: isGoingBack(state) ? "Follow the route" : "Guide me back",
    text: isGoingBack(state)
      ? "The arrow leads to the closest part of the route again."
      : `Along the recorded track to ${targetOf(state) > 0 ? "the saved place" : "the start"}.`,
    on: isGoingBack(state),
    disabled: !state.powered,
    run: (walk) =>
      isGoingBack(state) ? walk.followRoute() : walk.goBack(targetOf(state), false),
  }),
  save: ({ here, full }) => ({
    label: "Save this place",
    text: "A flag on the map. The ways back lead to the last one, also after a power cut.",
    disabled: !here || full,
    run: (walk) => walk.savePlace(),
  }),
  straight: (state) => ({
    label: "Straight back",
    text: "The shortest line, which takes no notice of the pond.",
    on: state.mode === "straight",
    disabled: !state.powered,
    run: (walk) => walk.goBack(targetOf(state), true),
  }),
  cable: ({ usb: { connected, copying }, powered }) => ({
    label: connected ? "Pull the cable" : "Plug in the cable",
    text: copying
      ? "The copy stops, and goes on at the same place later."
      : "A new walk starts a minute after the cable is out.",
    on: connected,
    disabled: !powered,
    run: (walk) => (connected ? walk.pullCable() : walk.plugIn()),
  }),
  copy: ({ usb: { connected, copying } }) => ({
    label: "End the walk and copy it",
    text: "From the tracker to the routes app. Pull the cable halfway.",
    on: connected && copying,
    disabled: !connected || copying,
    run: (walk) => walk.copyWalks(),
  }),
  erase: ({ usb: { canErase } }) => ({
    label: "Erase the tracker",
    text: "Only when every walk is copied. The line on the map goes too.",
    disabled: !canErase,
    run: (walk) => walk.eraseWalks(),
  }),
};

/** At most four. Sits in a `beside` with the chart or map that they change. */
export function Try({
  control,
  things: names,
}: {
  control: WalkControl;
  things: readonly ThingName[];
}): ComponentChildren {
  const { state, act, running, setRunning, startOver } = control;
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
      <ul style={{ "--count": names.length }}>
        {names.map((name, place) => {
          const { label, text, on = false, disabled = false, run } = things[name](state);
          return (
            <li key={name} style={{ "--place": place }}>
              <button
                type="button"
                className={on ? "is-on" : "quiet"}
                disabled={disabled}
                onClick={(event) => {
                  act(run);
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
          );
        })}
      </ul>
    </section>
  );
}
