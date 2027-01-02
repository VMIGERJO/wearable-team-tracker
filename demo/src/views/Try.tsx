import { TryPanel } from "@vmigerjo/ui-kit/demo";
import type { ComponentChildren } from "preact";
import { needsHelp } from "../shared/teammate.ts";
import type { Doing, Snapshot, Walk } from "../sim/walk.ts";
import { message } from "./status.ts";
import type { WalkControl } from "./use-walk.ts";

export type ThingName =
  | "power"
  | "gps"
  | "jump"
  | "sos"
  | "mate-sos"
  | "radio"
  | "repeat"
  | "weak"
  | "share"
  | "run"
  | "lie"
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

/** A second press lets the walker walk again. */
const doing = (state: Snapshot, what: Doing, label: string, text: string): Thing => {
  const on = state.doing === what;
  return {
    label: on ? "Walk on" : label,
    text,
    on,
    run: (walk) => walk.setDoing(on ? "walking" : what),
  };
};

const things: Record<ThingName, (state: Snapshot) => Thing> = {
  power: ({ powered }) => ({
    label: powered ? "Cut the power" : "Power back on",
    text: "The track on the map gets a gap. What was stored has to come back.",
    on: !powered,
    run: (walk) => (powered ? walk.cutPower() : walk.switchOn()),
  }),
  gps: ({ gpsBlocked }) => ({
    label: gpsBlocked ? "Bring GPS back" : "Block GPS",
    text: gpsBlocked
      ? "The estimate gives way to the real position, and the circle goes."
      : "The tracker goes on with steps and compass, and draws a circle that grows.",
    on: gpsBlocked,
    run: (walk) => walk.setGpsBlocked(!gpsBlocked),
  }),
  jump: ({ jumping }) => ({
    label: "Make GPS jump",
    text: "Crosses far from the path are positions that the tracker refuses. It estimates its own.",
    on: jumping,
    run: (walk) => walk.jumpGps(),
  }),
  sos: ({ team, powered }) => ({
    label: needsHelp(team) ? "End the call for help" : "Call for help",
    text: "Holds the SOS button for 3 seconds. A teammate's tracker has to confirm.",
    on: needsHelp(team),
    disabled: !powered,
    run: (walk) => walk.holdSos(),
  }),
  "mate-sos": ({ mateCalls }) => ({
    label: mateCalls ? "End Bram's call" : "Let Bram call for help",
    text: "Bram's tracker sends the call at its next turn, usually within ten seconds.",
    on: mateCalls,
    run: (walk) => walk.setMateCalls(!mateCalls),
  }),
  radio: ({ radioBlocked }) => ({
    label: radioBlocked ? "Bring the radio back" : "Block the radio",
    text: "The others stay where they were last heard, and their positions get older.",
    on: radioBlocked,
    run: (walk) => walk.setRadioBlocked(!radioBlocked),
  }),
  weak: ({ weakSignals }) => ({
    label: weakSignals ? "Bring the signals back" : "Weaken all signals",
    text: weakSignals
      ? "After half an hour without losses the team tries the usual setting again."
      : "As with hills in between. The team changes to a setting that reaches further.",
    on: weakSignals,
    run: (walk) => walk.setWeakSignals(!weakSignals),
  }),
  share: ({ team: { sharing }, powered }) => ({
    label: "Send the route to everyone",
    text: "One piece every ten seconds, with spare pieces for the ones that get lost.",
    on: sharing.active,
    disabled: sharing.active || !powered,
    run: (walk) => walk.shareRoute(),
  }),
  repeat: ({ repeating, radioBlocked, powered }) => ({
    label: "Repeat an old message",
    text: "Someone recorded a message of Anna. The count of refused messages goes up.",
    on: repeating,
    disabled: repeating || radioBlocked || !powered,
    run: (walk) => walk.repeatMessage(),
  }),
  run: (state) =>
    doing(state, "running", "Run", "The bounces get higher, and the steps faster."),
  lie: (state) =>
    doing(state, "lying", "Lie down", "Gravity now comes from the side of the tracker."),
  stand: (state) =>
    doing(state, "upright", "Stand still", "The step count stops. GPS keeps drifting."),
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
  save: ({ here, radius, full }) => ({
    label: "Save this place",
    text:
      radius === undefined
        ? "A flag on the map. The ways back lead to the last one, also after a power cut."
        : "Only with GPS, because an estimate is not exact enough to come back to.",
    disabled: !here || radius !== undefined || full,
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
    <TryPanel
      things={names.map((name) => {
        const { run, ...thing } = things[name](state);
        return { id: name, ...thing, run: () => act(run) };
      })}
      status={message(state).text}
      running={running}
      setRunning={setRunning}
      startOver={startOver}
    />
  );
}
